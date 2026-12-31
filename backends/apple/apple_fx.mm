// Web2Native — filter, backdrop-filter y mix-blend-mode en macOS e iOS.
#include "apple_fx.h"
#include "../../core/effects.h"
#import <CoreImage/CoreImage.h>
#import <objc/runtime.h>
namespace w2n::apple {
static const char* kBlend[] = {"", "multiply", "screen", "overlay", "darken", "lighten", "colorDodge", "colorBurn", "hardLight", "softLight", "difference", "exclusion", "hue", "saturation", "color", "luminosity", "plusL"};
}
using namespace w2n; using namespace w2n::apple;
#if W2N_MAC
@interface W2NDrop : CIFilter { @public Shadow s; } @property (strong) CIImage* inputImage; @end
@implementation W2NDrop
- (CIImage*)outputImage { CIImage* i = self.inputImage; if (!i) return nil; Color c = resolveColor(color(s.color)); CIImage* d = [i imageByApplyingFilter:@"CIColorMatrix" withInputParameters:@{@"inputRVector": [CIVector vectorWithX:0 Y:0 Z:0 W:0], @"inputGVector": [CIVector vectorWithX:0 Y:0 Z:0 W:0], @"inputBVector": [CIVector vectorWithX:0 Y:0 Z:0 W:0], @"inputAVector": [CIVector vectorWithX:0 Y:0 Z:0 W:c.a / 255.], @"inputBiasVector": [CIVector vectorWithX:c.r / 255. Y:c.g / 255. Z:c.b / 255. W:0]}]; d = [d imageByApplyingTransform:CGAffineTransformMake(1, 0, 0, 1, s.x, -s.y)]; if (s.blur > 0) d = [d imageByApplyingFilter:@"CIGaussianBlur" withInputParameters:@{kCIInputRadiusKey: @(s.blur)}]; return [i imageByCompositingOverImage:d]; }  // Core Image mide hacia arriba
@end
namespace w2n::apple {
static NSArray* chain(const std::vector<Filter>& f) {
    NSMutableArray* l = [NSMutableArray array]; for (auto& s : filterStages(f)) {
        if (s.color) { auto row = [&](int i) { const float* m = s.m + i * 5; return [CIVector vectorWithX:m[0] Y:m[1] Z:m[2] W:m[3]]; }; CIFilter* k = [CIFilter filterWithName:@"CIColorMatrix"]; [k setValue:row(0) forKey:@"inputRVector"]; [k setValue:row(1) forKey:@"inputGVector"]; [k setValue:row(2) forKey:@"inputBVector"]; [k setValue:row(3) forKey:@"inputAVector"]; [k setValue:[CIVector vectorWithX:s.m[4] Y:s.m[9] Z:s.m[14] W:s.m[19]] forKey:@"inputBiasVector"]; [l addObject:k]; CIFilter* c = [CIFilter filterWithName:@"CIColorClamp"]; [l addObject:c]; }
        else if (s.blur > 0) { CIFilter* k = [CIFilter filterWithName:@"CIGaussianBlur"]; [k setValue:@(s.blur) forKey:kCIInputRadiusKey]; [l addObject:k]; } else { W2NDrop* d = [W2NDrop new]; d->s = s.drop; [l addObject:d]; } } return l;
}
void applyEffects(NSView* v, const ViewStyle& s) {
    bool on = !s.filter.empty() || !s.backdrop.empty() || s.blend != MixBlend::Normal; if (!on && !v.layerUsesCoreImageFilters) return; v.wantsLayer = YES; v.layerUsesCoreImageFilters = on; v.contentFilters = on ? chain(s.filter) : @[]; v.backgroundFilters = on ? chain(s.backdrop) : @[]; if (!s.backdrop.empty()) { v.layer.cornerRadius = s.radius[0]; v.layer.masksToBounds = s.shadow.empty(); }
    NSString* n = nil; if (s.blend != MixBlend::Normal) { std::string b = kBlend[(int)s.blend]; b[0] = (char)toupper(b[0]); n = s.blend == MixBlend::PlusLighter ? @"CIAdditionCompositing" : [NSString stringWithFormat:@"CI%sBlendMode", b.c_str()]; } v.compositingFilter = n ? [CIFilter filterWithName:n] : nil;
}
}  // namespace w2n::apple
#else
namespace w2n::apple {
static char kFx, kBack;
bool hasEffects(const ViewStyle& s) { return !s.filter.empty() || !s.backdrop.empty(); }
void applyBlend(UIView* v, const ViewStyle& s) { v.layer.compositingFilter = s.blend == MixBlend::Normal ? nil : s.blend == MixBlend::PlusLighter ? @"plusL" : [NSString stringWithFormat:@"%sBlendMode", kBlend[(int)s.blend]]; v.layer.allowsGroupOpacity = YES; }
static CALayer* sub(UIView* v, char* key, bool make) { CALayer* l = objc_getAssociatedObject(v, key); if (!l && make) { l = [CALayer layer]; objc_setAssociatedObject(v, key, l, OBJC_ASSOCIATION_RETAIN_NONATOMIC); } return l; }
void clearEffects(UIView* v) { for (char* k : {&kFx, &kBack}) if (CALayer* l = sub(v, k, false)) { [l removeFromSuperlayer]; objc_setAssociatedObject(v, k, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC); if (k == &kFx) v.layer.mask = nil; } }
static CGImageRef shot(CGSize z, float pad, float k, const std::vector<FilterStage>& st, void (^draw)(CGContextRef)) {
    int w = std::max(1, (int)std::ceil((z.width + 2 * pad) * k)), h = std::max(1, (int)std::ceil((z.height + 2 * pad) * k)); std::vector<uint8_t> px((size_t)w * h * 4); CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGContextRef c = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big); CGColorSpaceRelease(cs); if (!c) return nullptr; CGContextTranslateCTM(c, 0, h); CGContextScaleCTM(c, k, -k); CGContextTranslateCTM(c, pad, pad); draw(c); CGContextFlush(c); applyStages(px.data(), w, h, st, k); CGImageRef i = CGBitmapContextCreateImage(c); CGContextRelease(c); return i;
}
void refreshEffects(UIView* v, UIView* page, const ViewStyle& s) {
    CGSize z = v.bounds.size; if (z.width < 1 || z.height < 1 || !v.superview) return; CGFloat sc = v.traitCollection.displayScale > 0 ? v.traitCollection.displayScale : 2; auto resolve = [](std::vector<Filter> f) { for (auto& x : f) x.s.color = resolveColor(color(x.s.color)); return filterStages(f); }; [CATransaction begin]; [CATransaction setDisableActions:YES];
    if (!s.backdrop.empty()) {  // lo que hay detrás: la página sin esta vista ni lo que va encima
        auto st = resolve(s.backdrop); float sig = 0; for (auto& x : st) sig = std::max(sig, x.blur); float pad = std::min(96.f, sig * 3), k = (float)(sc / (sig > 6 ? 4 : sig > 2 ? 2 : 1)); CALayer* b = sub(v, &kBack, true); std::vector<CALayer*> off; for (UIView* x = v; x && x != page; x = x.superview) { bool after = x == v; for (UIView* q in x.superview.subviews) { if (q == x) after = true; if (after && (q != x || x == v) && !q.layer.hidden) off.push_back(q.layer); } } for (auto* l : off) l.hidden = YES; CGPoint o = [v convertPoint:CGPointZero toView:page]; CGImageRef i = shot(z, pad, k, st, ^(CGContextRef c) { CGContextTranslateCTM(c, -o.x, -o.y); [page.layer renderInContext:c]; }); for (auto* l : off) l.hidden = NO;
        b.frame = CGRectMake(0, 0, z.width, z.height); b.masksToBounds = YES; b.cornerRadius = s.radius[0]; CALayer* in = b.sublayers.firstObject; if (!in) { in = [CALayer layer]; [b addSublayer:in]; } in.frame = CGRectMake(-pad, -pad, z.width + 2 * pad, z.height + 2 * pad); in.contents = (__bridge id)i; if (i) CGImageRelease(i); b.zPosition = -1; if (b.superlayer != v.layer) [v.layer insertSublayer:b atIndex:0];
    }
    if (!s.filter.empty()) { auto st = resolve(s.filter); float pad = effectPad(st); CALayer *m = v.layer.mask, *f = sub(v, &kFx, true); v.layer.mask = nil; CGImageRef i = shot(z, pad, (float)sc, st, ^(CGContextRef c) { [v.layer renderInContext:c]; }); if (!m || m.sublayers.count) { m = [CALayer layer]; m.frame = CGRectZero; } v.layer.mask = m; f.bounds = CGRectMake(0, 0, z.width + 2 * pad, z.height + 2 * pad); f.position = v.layer.position; f.affineTransform = v.layer.affineTransform; f.zPosition = v.layer.zPosition; f.contents = (__bridge id)i; f.opacity = v.layer.opacity; f.hidden = v.hidden; if (i) CGImageRelease(i); CALayer* p = v.layer.superlayer; NSArray* l = p.sublayers; NSUInteger at = [l indexOfObjectIdenticalTo:v.layer]; if (f.superlayer != p || at + 1 >= l.count || l[at + 1] != f) [p insertSublayer:f above:v.layer]; }
    [CATransaction commit];
}
}  // namespace w2n::apple
#endif
