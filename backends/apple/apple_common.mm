// Web2Native — implementación compartida de macOS e iOS.
#import "apple_common.h"
#ifndef W2N_GNUSTEP
#import <CoreText/CoreText.h>
#endif
#include <algorithm>
#if W2N_MAC && !defined(W2N_GNUSTEP)
#define NSEvenOddWindingRule NSWindingRuleEvenOdd
#define NSRoundLineCapStyle NSLineCapStyleRound
#define NSButtLineCapStyle NSLineCapStyleButt
#define NSCompositeSourceOver NSCompositingOperationSourceOver
#endif

#if W2N_MAC
// Celda invisible que reserva el espacio de un control dentro del texto.
@interface W2NSpacerCell : NSTextAttachmentCell { @public NSSize size; CGFloat descent; }
@end
@implementation W2NSpacerCell
- (NSSize)cellSize { return size; }
- (NSPoint)cellBaselineOffset { return NSMakePoint(0, -descent); }
- (NSRect)cellFrameForTextContainer:(NSTextContainer*)tc proposedLineFragment:(NSRect)lf glyphPosition:(NSPoint)p characterIndex:(NSUInteger)i { return NSMakeRect(0, -descent, size.width, size.height); }
- (void)drawWithFrame:(NSRect)f inView:(NSView*)v {}
- (void)drawWithFrame:(NSRect)f inView:(NSView*)v characterIndex:(NSUInteger)i {}
- (void)drawWithFrame:(NSRect)f inView:(NSView*)v characterIndex:(NSUInteger)i layoutManager:(NSLayoutManager*)lm {}
@end
#endif

#ifdef W2N_GNUSTEP  // colores de macOS que GNUstep no define
@implementation NSColor (W2N)
+ (NSColor*)controlAccentColor { return [NSColor colorWithCalibratedRed:0 green:.48 blue:1 alpha:1]; }
+ (NSColor*)linkColor { return [NSColor colorWithCalibratedRed:0 green:.41 blue:.85 alpha:1]; }
+ (NSColor*)placeholderTextColor { return [NSColor colorWithCalibratedWhite:.55 alpha:1]; }
+ (NSColor*)secondarySystemFillColor { return [NSColor colorWithCalibratedWhite:0 alpha:.08]; }
+ (NSColor*)separatorColor { return [NSColor colorWithCalibratedWhite:0 alpha:.2]; }
@end
@implementation NSColorSpace (W2N)
+ (NSColorSpace*)sRGBColorSpace { return [NSColorSpace genericRGBColorSpace]; }
@end
#endif

namespace w2n::apple {
NSString* const kRunAttr = @"W2NRun";
NSString* str(const std::string& s) { NSString* r = [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding]; return r ? r : @""; }
std::string str(NSString* s) { if (!s) return ""; const char* c = [s UTF8String]; return c ? std::string(c) : ""; }
bool isIdentity(const float m[6]) { return m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1 && m[4] == 0 && m[5] == 0; }
bool rotateScale(const float m[6], double& sx, double& sy, double& deg) {
    sx = std::hypot(m[0], m[1]); sy = std::hypot(m[2], m[3]); deg = std::atan2(m[1], m[0]) * 180 / M_PI; if (std::fabs(deg) < 1e-3) deg = 0;
    return m[0] * m[3] - m[1] * m[2] > 0 && std::fabs(m[0] * m[2] + m[1] * m[3]) < 1e-3 * sx * sy;
}
bool isTranslation(const float m[6]) { return m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1; }

// ================================================================ colores
W2NColor* systemColor(SysColor c) {
#if W2N_MAC
    switch (c) {
        case SysColor::SecondaryText: return [NSColor secondaryLabelColor]; case SysColor::Canvas: return [NSColor windowBackgroundColor]; case SysColor::Separator: return [NSColor separatorColor]; case SysColor::Placeholder: return [NSColor placeholderTextColor];
        case SysColor::Link: return [NSColor linkColor]; case SysColor::Accent: return [NSColor controlAccentColor]; case SysColor::Field: return [NSColor textBackgroundColor]; case SysColor::FieldText: return [NSColor controlTextColor]; case SysColor::ButtonFace: return [NSColor controlColor]; case SysColor::ButtonText: return [NSColor controlTextColor];
        case SysColor::Selection: return [NSColor selectedTextBackgroundColor]; case SysColor::Fill: return [NSColor secondarySystemFillColor]; case SysColor::Error: return [NSColor systemRedColor]; default: return [NSColor labelColor];
    }
#else
    switch (c) {
        case SysColor::SecondaryText: return UIColor.secondaryLabelColor; case SysColor::Canvas: return UIColor.systemBackgroundColor; case SysColor::Separator: return UIColor.separatorColor; case SysColor::Placeholder: return UIColor.placeholderTextColor; case SysColor::Link: return UIColor.linkColor; case SysColor::Accent: return UIColor.tintColor;
        case SysColor::Field: return UIColor.secondarySystemBackgroundColor; case SysColor::ButtonFace: case SysColor::Fill: return UIColor.secondarySystemFillColor; case SysColor::Selection: return [UIColor.tintColor colorWithAlphaComponent:.25]; case SysColor::Error: return UIColor.systemRedColor; default: return UIColor.labelColor;
    }
#endif
}
W2NColor* color(const Color& c) {
    if (c.kind == Color::System) return systemColor(c.sys);
#if W2N_MAC
    return [NSColor colorWithSRGBRed:c.r / 255. green:c.g / 255. blue:c.b / 255. alpha:c.a / 255.];
#else
    return [UIColor colorWithRed:c.r / 255. green:c.g / 255. blue:c.b / 255. alpha:c.a / 255.];
#endif
}
Color resolveColor(W2NColor* c) {
    CGFloat r = 0, g = 0, b = 0, a = 1;
#if W2N_MAC
    NSColor* k = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]]; if (!k) return Color::rgba(0, 0, 0); [k getRed:&r green:&g blue:&b alpha:&a];
#else
    [[c resolvedColorWithTraitCollection:UITraitCollection.currentTraitCollection] getRed:&r green:&g blue:&b alpha:&a];
#endif
    auto u = [](CGFloat v) { return (int)lround(std::clamp((double)v, 0., 1.) * 255); }; return Color::rgba(u(r), u(g), u(b), u(a));
}

// ================================================================ fuentes
static std::map<std::string, std::vector<std::pair<FontFaceInfo, std::string>>>& faces() { static std::map<std::string, std::vector<std::pair<FontFaceInfo, std::string>>> f; return f; }
void registerFont(const FontFaceInfo& f, NSData* data) {
#ifndef W2N_GNUSTEP
    CTFontDescriptorRef d = CTFontManagerCreateFontDescriptorFromData((__bridge CFDataRef)data); if (!d) return; NSString* ps = (NSString*)CFBridgingRelease(CTFontDescriptorCopyAttribute(d, kCTFontNameAttribute));
    CGDataProviderRef p = CGDataProviderCreateWithCFData((__bridge CFDataRef)data); CGFontRef g = CGFontCreateWithDataProvider(p); CGDataProviderRelease(p); CFErrorRef e = nullptr; if (g) { CTFontManagerRegisterGraphicsFont(g, &e); CGFontRelease(g); if (e) CFRelease(e); } CFRelease(d); if (ps) faces()[lower(f.family)].push_back({f, str(ps)});
#endif
}
static CGFloat appleWeight(int w) {
#ifdef W2N_GNUSTEP
    return w;
#elif W2N_MAC
    return w < 150 ? NSFontWeightUltraLight : w < 250 ? NSFontWeightThin : w < 350 ? NSFontWeightLight : w < 450 ? NSFontWeightRegular : w < 550 ? NSFontWeightMedium : w < 650 ? NSFontWeightSemibold : w < 750 ? NSFontWeightBold : w < 850 ? NSFontWeightHeavy : NSFontWeightBlack;
#else
    return w < 150 ? UIFontWeightUltraLight : w < 250 ? UIFontWeightThin : w < 350 ? UIFontWeightLight : w < 450 ? UIFontWeightRegular : w < 550 ? UIFontWeightMedium : w < 650 ? UIFontWeightSemibold : w < 750 ? UIFontWeightBold : w < 850 ? UIFontWeightHeavy : UIFontWeightBlack;
#endif
}
#if W2N_MAC
// usesSingleLineMode dibuja las fuentes que no son del sistema con la línea base a 13 pt, sea cual sea su tamaño: solo sirve para los campos nativos.
void oneLine(NSTextField* t, bool native) { [[t cell] setUsesSingleLineMode:native]; [[t cell] setWraps:NO]; [[t cell] setScrollable:YES]; if (!native) [[t cell] setLineBreakMode:NSLineBreakByClipping]; }
#endif
#if W2N_MAC && !defined(W2N_GNUSTEP)
// La altura de la celda no dice dónde está el texto: se coloca por su línea base. NSTextField deja además 2 pt a cada lado.
CGRect fieldFrame(NSTextField* t, CGRect c) {
    CGFloat h = ceil([[t cell] cellSize].height), A = round(t.font.ascender), D = round(-t.font.descender); CGRect r = CGRectInset(c, -2, 0); r.size.height = std::max((CGFloat)1, h);
    if (!NSEqualSizes([t frame].size, r.size)) [t setFrameSize:r.size];
    r.origin.y = round(c.origin.y + (c.size.height - A - D) / 2 + A - t.firstBaselineOffsetFromTop); return r;
}
#endif
W2NFont* font(const std::vector<std::string>& fam, float size, int weight, bool italic) {
    static NSMutableDictionary* cache = W2N_KEEP([NSMutableDictionary dictionary]); std::string key; for (auto& f : fam) key += f + ","; key += std::to_string(size) + "/" + std::to_string(weight) + (italic ? "i" : ""); NSString* k = str(key); if (W2NFont* f = [cache objectForKey:k]) return f;
    W2NFont* r = nil; bool synthItalic = italic, needBold = weight >= 600;
    for (auto& n0 : fam) {
        std::string n = lower(n0); bool sys = n == "system-ui" || n == "-apple-system" || n == "blinkmacsystemfont" || n == "sans-serif" || n == "ui-sans-serif", mono = n == "ui-monospace" || n == "monospace", serif = n == "serif" || n == "ui-serif", round = n == "ui-rounded";
        if (sys || mono || serif || round) {
#ifdef W2N_GNUSTEP
            r = mono ? [NSFont userFixedPitchFontOfSize:size] : weight >= 600 ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size]; needBold = false;
#else
            r = mono ? [W2NFont monospacedSystemFontOfSize:size weight:appleWeight(weight)] : [W2NFont systemFontOfSize:size weight:appleWeight(weight)]; needBold = false;
#if W2N_MAC
            if (serif || round) { NSFontDescriptor* d = [r.fontDescriptor fontDescriptorWithDesign:serif ? NSFontDescriptorSystemDesignSerif : NSFontDescriptorSystemDesignRounded]; if (d) r = [NSFont fontWithDescriptor:d size:size]; }
#else
            if (serif || round) { UIFontDescriptor* d = [r.fontDescriptor fontDescriptorWithDesign:serif ? UIFontDescriptorSystemDesignSerif : UIFontDescriptorSystemDesignRounded]; if (d) r = [UIFont fontWithDescriptor:d size:size]; }
#endif
#endif
            break;
        }
        auto it = faces().find(n); if (it != faces().end()) { const std::pair<FontFaceInfo, std::string>* best = nullptr; int bd = 1 << 30; for (auto& f : it->second) { int d = std::abs(f.first.weight - weight) + (f.first.italic != italic ? 1000 : 0); if (d < bd) { bd = d; best = &f; } } r = [W2NFont fontWithName:str(best->second) size:size]; if (best->first.italic) synthItalic = false; if (best->first.weight >= 600) needBold = false; if (r) break; }
        r = [W2NFont fontWithName:str(n0) size:size]; if (r) break;
    }
    if (!r) { r = [W2NFont systemFontOfSize:size]; }
#if W2N_MAC
    if (needBold || synthItalic) { NSFontTraitMask m = (needBold ? NSBoldFontMask : 0) | (synthItalic ? NSItalicFontMask : 0); NSFont* c = [[NSFontManager sharedFontManager] convertFont:r toHaveTrait:m]; if (c) r = c; }
#else
    if (needBold || synthItalic) { UIFontDescriptorSymbolicTraits t = r.fontDescriptor.symbolicTraits | (needBold ? UIFontDescriptorTraitBold : 0) | (synthItalic ? UIFontDescriptorTraitItalic : 0); UIFontDescriptor* d = [r.fontDescriptor fontDescriptorWithSymbolicTraits:t]; if (d) r = [UIFont fontWithDescriptor:d size:size]; }
#endif
    [cache setObject:r forKey:k]; return r;
}
W2NImage* image(const Blob& b) { if (!b.data) return nil; return [[W2NImage alloc] initWithData:[NSData dataWithBytes:b.data length:b.size]]; }

// ================================================================ texto
static CGFloat naturalLine(W2NFont* f) {
#if W2N_MAC
    static NSLayoutManager* lm = W2N_KEEP([[NSLayoutManager alloc] init]); return [lm defaultLineHeightForFont:f];
#else
    return f.lineHeight;
#endif
}
struct LineBox { CGFloat asc = 0, desc = 0; };
#ifndef W2N_GNUSTEP
static NSString* const kLineAttr = @"w2nLine";  // line-height en px; 0 = normal
/** Caja de línea de CSS: cada rango reparte su interlineado por igual arriba y abajo, y un adjunto la agranda si no cabe. Chromium usa ascendentes y descendentes enteros. */
static LineBox lineBox(NSLayoutManager* lm, NSRange glyphs) {
    __block LineBox o; __block bool any = false; NSRange c = [lm characterRangeForGlyphRange:glyphs actualGlyphRange:NULL]; NSTextStorage* ts = lm.textStorage; c = NSIntersectionRange(c, NSMakeRange(0, ts.length));
    [ts enumerateAttributesInRange:c options:NSAttributedStringEnumerationLongestEffectiveRangeNotRequired usingBlock:^(NSDictionary* a, NSRange r, BOOL* stop) {
        W2NFont* f = a[NSFontAttributeName]; if (!f) return; CGFloat A = round(f.ascender), D = round(-f.descender), lh = [a[kLineAttr] doubleValue]; if (lh <= 0) lh = std::max(A + D, (CGFloat)round(naturalLine(f)));
        CGFloat rise = [a[NSBaselineOffsetAttributeName] doubleValue], up = A + floor((lh - A - D) / 2), down = lh - up; up += rise; down -= rise; o.asc = any ? std::max(o.asc, up) : up; o.desc = any ? std::max(o.desc, down) : down; any = true;
        NSTextAttachment* t = a[NSAttachmentAttributeName]; if (!t) return;
#if W2N_MAC
        W2NSpacerCell* s = (W2NSpacerCell*)t.attachmentCell; o.asc = std::max(o.asc, s->size.height - s->descent); o.desc = std::max(o.desc, s->descent);
#else
        o.asc = std::max(o.asc, t.bounds.size.height + t.bounds.origin.y); o.desc = std::max(o.desc, -t.bounds.origin.y);
#endif
    }];
    return o;
}
}  // namespace w2n::apple
@interface W2NLines : NSObject <NSLayoutManagerDelegate> @end
@implementation W2NLines
- (BOOL)layoutManager:(NSLayoutManager*)lm shouldSetLineFragmentRect:(inout CGRect*)rect lineFragmentUsedRect:(inout CGRect*)used baselineOffset:(inout CGFloat*)base inTextContainer:(NSTextContainer*)tc forGlyphRange:(NSRange)g { auto b = w2n::apple::lineBox(lm, g); rect->size.height = used->size.height = std::max((CGFloat)0, b.asc + b.desc); used->origin.y = rect->origin.y; *base = b.asc; return YES; }
@end
/** UIKit aplica el alto de línea del delegado pero no su línea base: el texto quedaría arriba en su línea. Aquí se dibuja cada línea donde corresponde. En AppKit la diferencia es 0. */
@interface W2NLayoutManager : NSLayoutManager - (CGFloat)shift:(NSRange)line; @end
@implementation W2NLayoutManager
- (CGFloat)shift:(NSRange)line {
    NSTextStorage* ts = self.textStorage; for (NSUInteger g = line.location; g < NSMaxRange(line); g++) {
        NSUInteger c = [self characterIndexForGlyphAtIndex:g]; if (c >= ts.length || ([self propertyForGlyphAtIndex:g] & (NSGlyphPropertyNull | NSGlyphPropertyControlCharacter))) continue; NSDictionary* a = [ts attributesAtIndex:c effectiveRange:NULL]; if (a[NSAttachmentAttributeName]) continue;
        CGFloat d = w2n::apple::lineBox(self, line).asc - ([self locationForGlyphAtIndex:g].y + [a[NSBaselineOffsetAttributeName] doubleValue]); return fabs(d) < .01 ? 0 : d;
    }
    return 0;
}
- (void)drawGlyphsForGlyphRange:(NSRange)g atPoint:(CGPoint)o {
    for (NSUInteger i = g.location; i < NSMaxRange(g);) { NSRange r; [self lineFragmentRectForGlyphAtIndex:i effectiveRange:&r]; if (!r.length) break; NSRange k = NSIntersectionRange(r, g); if (!k.length) break; [super drawGlyphsForGlyphRange:k atPoint:CGPointMake(o.x, o.y + [self shift:r])]; i = NSMaxRange(r); }
}
@end
namespace w2n::apple {
float lineShift(NSLayoutManager* lm, NSUInteger c) {
    NSUInteger n = lm.textStorage.length; if (!n || ![lm isKindOfClass:W2NLayoutManager.class]) return 0; NSRange line; [lm lineFragmentRectForGlyphAtIndex:[lm glyphIndexForCharacterAtIndex:std::min(c, n - 1)] effectiveRange:&line]; return line.length ? (float)[(W2NLayoutManager*)lm shift:line] : 0;
}
void cssLines(NSLayoutManager* lm) { static W2NLines* d = [W2NLines new]; lm.delegate = d; }
NSLayoutManager* makeLayoutManager() { NSLayoutManager* m = [[W2NLayoutManager alloc] init]; cssLines(m); return m; }
#else
float lineShift(NSLayoutManager*, NSUInteger) { return 0; }
void cssLines(NSLayoutManager*) {}
NSLayoutManager* makeLayoutManager() { return [[NSLayoutManager alloc] init]; }
#endif
NSString* const kShadowsAttr = @"w2n.shadows";
NSAttributedString* attributed(const TextContent& t) {
    NSMutableAttributedString* out = [[NSMutableAttributedString alloc] init]; NSMutableParagraphStyle* ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = t.align == TextAlign::Center ? NSTextAlignmentCenter : t.align == TextAlign::Right || t.align == TextAlign::End ? NSTextAlignmentRight : t.align == TextAlign::Justify ? NSTextAlignmentJustified : NSTextAlignmentLeft;
#ifdef W2N_GNUSTEP
    if (t.lineHeight > 0) { ps.minimumLineHeight = t.lineHeight; ps.maximumLineHeight = t.lineHeight; }
#endif
    ps.firstLineHeadIndent = t.indent;
    ps.lineBreakMode = NSLineBreakByWordWrapping;  // Cocoa ya parte las palabras que no caben solas en una línea; NSLineBreakByCharWrapping las parte siempre
    int i = 0;
    for (auto& r : t.runs) {
        W2NFont* f = font(r.family, r.size, r.weight, r.italic); NSMutableDictionary* a = [NSMutableDictionary dictionary]; [a setObject:f forKey:NSFontAttributeName]; [a setObject:color(r.color) forKey:NSForegroundColorAttributeName]; [a setObject:ps forKey:NSParagraphStyleAttributeName]; [a setObject:[NSNumber numberWithInt:i++] forKey:kRunAttr];
        if (!r.background.transparent()) [a setObject:color(r.background) forKey:NSBackgroundColorAttributeName]; if (r.deco & DecoUnderline) [a setObject:[NSNumber numberWithInt:NSUnderlineStyleSingle] forKey:NSUnderlineStyleAttributeName]; if (r.deco & DecoLineThrough) [a setObject:[NSNumber numberWithInt:NSUnderlineStyleSingle] forKey:NSStrikethroughStyleAttributeName]; if (r.letterSpacing) [a setObject:[NSNumber numberWithDouble:r.letterSpacing] forKey:NSKernAttributeName];
        if (!r.shadow.empty()) { auto& h = r.shadow[0]; NSShadow* k = [[NSShadow alloc] init]; [k setShadowOffset:CGSizeMake(h.x, W2N_MAC ? -h.y : h.y)]; [k setShadowBlurRadius:h.blur]; [k setShadowColor:color(h.color)]; [a setObject:k forKey:NSShadowAttributeName]; if (r.shadow.size() > 1) { NSMutableArray* l = [NSMutableArray array]; for (size_t q = 1; q < r.shadow.size(); q++) { auto& e = r.shadow[q]; NSShadow* z = [[NSShadow alloc] init]; [z setShadowOffset:CGSizeMake(e.x, e.y)]; [z setShadowBlurRadius:e.blur]; [z setShadowColor:color(e.color)]; [l addObject:z]; } [a setObject:l forKey:kShadowsAttr]; } }
        CGFloat rise = r.rise;
#ifdef W2N_GNUSTEP
        if (t.lineHeight > 0 && t.paras.empty() && r.attachment < 0) rise += (t.lineHeight - naturalLine(f)) / 2;
#else
        [a setObject:[NSNumber numberWithDouble:t.lineHeight] forKey:kLineAttr];
#endif
        if (rise != 0 && r.attachment < 0) [a setObject:[NSNumber numberWithDouble:rise] forKey:NSBaselineOffsetAttributeName];
        if (r.attachment >= 0) {
            auto& at = t.attachments[r.attachment]; NSTextAttachment* ta = [[NSTextAttachment alloc] init];
#if W2N_MAC
            W2NSpacerCell* c = [[W2NSpacerCell alloc] init]; c->size = NSMakeSize(at.w, at.h); c->descent = at.h - at.baseline; [ta setAttachmentCell:c];
#else
            ta.image = [[UIImage alloc] init]; ta.bounds = CGRectMake(0, -(at.h - at.baseline), at.w, at.h);
#endif
            [a setObject:ta forKey:NSAttachmentAttributeName]; [out appendAttributedString:[[NSAttributedString alloc] initWithString:@"\uFFFC" attributes:a]]; continue;
        }
        [out appendAttributedString:[[NSAttributedString alloc] initWithString:str(r.text) attributes:a]];
    }
    NSUInteger at = 0, n = [out length]; NSString* all = [out string]; for (auto& p : t.paras) {  // editor: cada párrafo tiene su propio estilo
        NSUInteger e = at; while (e < n && [all characterAtIndex:e] != '\n') e++; if (e < n) e++; if (e == at) break; NSRange r = NSMakeRange(at, e - at); NSMutableParagraphStyle* q = [[NSMutableParagraphStyle alloc] init]; q.alignment = p.align == TextAlign::Center ? NSTextAlignmentCenter : p.align == TextAlign::Right || p.align == TextAlign::End ? NSTextAlignmentRight : p.align == TextAlign::Justify ? NSTextAlignmentJustified : NSTextAlignmentLeft; q.lineBreakMode = ps.lineBreakMode; q.firstLineHeadIndent = p.first; q.headIndent = p.left; q.paragraphSpacingBefore = at ? p.before : 0;  /* TextKit ignora la separación de la primera línea: es un margen de la vista */ if (p.line > 0) { q.minimumLineHeight = p.line; q.maximumLineHeight = p.line; }
        [out addAttribute:NSParagraphStyleAttributeName value:q range:r]; if (p.line > 0) for (NSUInteger i = at; i < e;) { NSRange k; W2NFont* f = [out attribute:NSFontAttributeName atIndex:i effectiveRange:&k]; NSUInteger z = std::min(e, NSMaxRange(k)); [out addAttribute:NSBaselineOffsetAttributeName value:[NSNumber numberWithDouble:(p.line - naturalLine(f)) / 2] range:NSMakeRange(i, z - i)]; i = z; } at = e;
    }
    return out;
}
static TextLayout& shared() {
    static TextLayout l = [] { TextLayout k; k.storage = W2N_KEEP([[NSTextStorage alloc] init]); k.manager = W2N_KEEP(makeLayoutManager()); k.container = W2N_KEEP([[NSTextContainer alloc] W2N_INIT_SIZE:CGSizeMake(100, 1e7)]); [k.container setLineFragmentPadding:0]; [k.manager addTextContainer:k.container]; [k.storage addLayoutManager:k.manager]; return k; }(); return l;
}
float slack(const TextContent& t) { float s = 0; for (auto& r : t.runs) s = std::max(s, r.letterSpacing); return s; }
// Línea base respecto al fragmento de línea. AppKit y UIKit suman el desplazamiento de los adjuntos y de vertical-align a la posición del glifo, así que no sirve para esto.
static CGFloat baseOf(NSLayoutManager* lm, NSUInteger g) {
#ifdef W2N_GNUSTEP
    return [lm locationForGlyphAtIndex:g].y;
#else
    NSRange r; [lm lineFragmentRectForGlyphAtIndex:g effectiveRange:&r]; return lineBox(lm, r).asc;
#endif
}
TextMetrics measure(const TextContent& t, float maxW) {
    TextMetrics m; NSAttributedString* s = attributed(t); m.attachments.resize(t.attachments.size()); if (![s length]) return m;
    if (maxW == 0 && t.wrap) {  // min-content: la palabra más ancha
        NSString* p = [s string]; NSUInteger n = [p length], a = 0; NSCharacterSet* ws = [NSCharacterSet whitespaceAndNewlineCharacterSet]; for (NSUInteger i = 0; i <= n; i++) { unichar c = i < n ? [p characterAtIndex:i] : ' '; bool brk = i == n || [ws characterIsMember:c] || c == 0xFFFC || (c >= 0x2E80 && c <= 0x9FFF); if (!brk) continue; if (i > a) m.w = std::max(m.w, (float)ceil([[s attributedSubstringFromRange:NSMakeRange(a, i - a)] size].width)); if (i < n && c >= 0x2E80 && c <= 0x9FFF) m.w = std::max(m.w, (float)ceil([[s attributedSubstringFromRange:NSMakeRange(i, 1)] size].width)); a = i + 1; } for (auto& k : t.attachments) m.w = std::max(m.w, k.w); return m;
    }
    TextLayout& l = shared(); bool inf = maxW < 0 || (!t.wrap && !t.ellipsis); [l.container W2N_SET_SIZE:CGSizeMake(inf ? 1e6 : maxW + slack(t), 1e7)];
#ifndef W2N_GNUSTEP
    l.container.maximumNumberOfLines = t.ellipsis && !t.wrap ? 1 : 0; l.container.lineBreakMode = t.ellipsis && !t.wrap ? NSLineBreakByTruncatingTail : NSLineBreakByWordWrapping;
#endif
    [l.storage setAttributedString:s]; [l.manager glyphRangeForTextContainer:l.container]; NSUInteger g = 0, n = [l.manager numberOfGlyphs]; bool first = true; CGFloat bottom = 0, wd = 0;
    while (g < n) { NSRange r; CGRect fr = [l.manager lineFragmentRectForGlyphAtIndex:g effectiveRange:&r]; if (!r.length) break; CGRect us = [l.manager lineFragmentUsedRectForGlyphAtIndex:g effectiveRange:NULL]; float bl = fr.origin.y + baseOf(l.manager, g); if (first) m.firstBaseline = bl; first = false; m.lastBaseline = bl; bottom = std::max(bottom, (CGFloat)(fr.origin.y + fr.size.height)); wd = std::max(wd, us.size.width); g = r.location + r.length; }
    NSUInteger pos = 0; for (auto& r : t.runs) { if (r.attachment < 0) { pos += [str(r.text) length]; continue; } NSUInteger gi = [l.manager glyphRangeForCharacterRange:NSMakeRange(pos, 1) actualCharacterRange:NULL].location; if (gi < n) { CGRect fr = [l.manager lineFragmentRectForGlyphAtIndex:gi effectiveRange:NULL]; CGPoint p = [l.manager locationForGlyphAtIndex:gi]; auto& a = t.attachments[r.attachment]; CGFloat x = fr.origin.x + p.x; if (inf && t.align != TextAlign::Start && t.align != TextAlign::Left) x -= fr.origin.x + [l.manager lineFragmentUsedRectForGlyphAtIndex:gi effectiveRange:NULL].origin.x; m.attachments[r.attachment] = {(float)x, (float)(fr.origin.y + baseOf(l.manager, gi) - a.baseline), a.w, a.h}; bottom = std::max(bottom, (CGFloat)(m.attachments[r.attachment].y + a.h)); } pos++; }
    if ([l.manager extraLineFragmentRect].size.height > 0) bottom = std::max(bottom, (CGFloat)(CGRectGetMaxY([l.manager extraLineFragmentRect]))); if (!t.paras.empty()) { float k = t.paras[0].before; bottom += k; m.firstBaseline += k; m.lastBaseline += k; for (auto& a : m.attachments) a.y += k; } m.w = ceil(wd); m.h = ceil(bottom * 2) / 2; return m;
}
int runAt(NSLayoutManager* lm, NSTextContainer* tc, NSTextStorage* ts, CGPoint p) {
    if (![lm numberOfGlyphs]) return -1; NSUInteger g = [lm glyphIndexForPoint:p inTextContainer:tc]; CGRect r = [lm boundingRectForGlyphRange:NSMakeRange(g, 1) inTextContainer:tc]; if (!CGRectContainsPoint(CGRectInset(r, -1, -1), p)) return -1; NSUInteger c = [lm characterIndexForGlyphAtIndex:g]; if (c >= [ts length]) return -1; NSNumber* n = [ts attribute:kRunAttr atIndex:c effectiveRange:NULL]; return n ? [n intValue] : -1;
}

}  // namespace w2n::apple
// NSShadow admite una sombra por tramo. Las demás se pintan antes que el texto, de atrás hacia delante: los glifos se dibujan fuera de la vista y solo cae su sombra.
#ifdef W2N_GNUSTEP
@interface W2NShadowLayout : NSLayoutManager @end
#else
@interface W2NShadowLayout : W2NLayoutManager @end
#endif
@implementation W2NShadowLayout
- (void)drawGlyphsForGlyphRange:(NSRange)g atPoint:(CGPoint)o {
#ifndef W2N_GNUSTEP
    NSTextStorage* ts = self.textStorage; NSRange cr = [self characterRangeForGlyphRange:g actualGlyphRange:NULL]; __block NSUInteger most = 0; [ts enumerateAttribute:w2n::apple::kShadowsAttr inRange:cr options:0 usingBlock:^(id v, NSRange r, BOOL* s) { most = MAX(most, [v count]); }];
#if W2N_MAC
    CGContextRef c = NSGraphicsContext.currentContext.CGContext;
#else
    CGContextRef c = UIGraphicsGetCurrentContext();
#endif
    CGAffineTransform m = CGContextGetCTM(c); CGFloat sx = hypot(m.a, m.b), up = m.d < 0 ? -1 : 1; for (NSUInteger i = most; i-- > 0;) [ts enumerateAttribute:w2n::apple::kShadowsAttr inRange:cr options:0 usingBlock:^(id v, NSRange r, BOOL* s) { if (i >= [v count]) return; NSShadow* h = v[i]; const CGFloat far = 20000; CGContextSaveGState(c); CGContextSetShadowWithColor(c, CGSizeMake((h.shadowOffset.width + far) * sx, h.shadowOffset.height * sx * up), h.shadowBlurRadius * sx, [(id)h.shadowColor CGColor]); [super drawGlyphsForGlyphRange:[self glyphRangeForCharacterRange:r actualCharacterRange:NULL] atPoint:CGPointMake(o.x - far, o.y)]; CGContextRestoreGState(c); }];
#endif
    [super drawGlyphsForGlyphRange:g atPoint:o];
}
@end
namespace w2n::apple {
NSLayoutManager* newLayoutManager() { NSLayoutManager* m = [[W2NShadowLayout alloc] init]; cssLines(m); return m; }

// ================================================================ dibujo
#if W2N_MAC
static void line(W2NPath* p, CGPoint a) { [p lineToPoint:a]; } static void curve(W2NPath* p, CGPoint e, CGPoint a, CGPoint b) { [p curveToPoint:e controlPoint1:a controlPoint2:b]; }
static void push() { [NSGraphicsContext saveGraphicsState]; } static void pop() { [NSGraphicsContext restoreGraphicsState]; } static void evenOdd(W2NPath* p) { [p setWindingRule:NSEvenOddWindingRule]; } static void append(W2NPath* p, W2NPath* q) { [p appendBezierPath:q]; }
#else
static void line(W2NPath* p, CGPoint a) { [p addLineToPoint:a]; } static void curve(W2NPath* p, CGPoint e, CGPoint a, CGPoint b) { [p addCurveToPoint:e controlPoint1:a controlPoint2:b]; }
static void push() { CGContextSaveGState(UIGraphicsGetCurrentContext()); } static void pop() { CGContextRestoreGState(UIGraphicsGetCurrentContext()); } static void evenOdd(W2NPath* p) { p.usesEvenOddFillRule = YES; } static void append(W2NPath* p, W2NPath* q) { [p appendPath:q]; }
#endif
W2NPath* roundedPath(CGRect r, const float q[4]) {
    W2NPath* p = [W2NPath bezierPath]; CGFloat x = r.origin.x, y = r.origin.y, w = r.size.width, h = r.size.height, k = .5522847498; CGFloat a = std::max(0.f, q[0]), b = std::max(0.f, q[1]), c = std::max(0.f, q[2]), d = std::max(0.f, q[3]); [p moveToPoint:CGPointMake(x + a, y)]; line(p, CGPointMake(x + w - b, y)); if (b) curve(p, CGPointMake(x + w, y + b), CGPointMake(x + w - b + b * k, y), CGPointMake(x + w, y + b - b * k)); line(p, CGPointMake(x + w, y + h - c)); if (c) curve(p, CGPointMake(x + w - c, y + h), CGPointMake(x + w, y + h - c + c * k), CGPointMake(x + w - c + c * k, y + h)); line(p, CGPointMake(x + d, y + h)); if (d) curve(p, CGPointMake(x, y + h - d), CGPointMake(x + d - d * k, y + h), CGPointMake(x, y + h - d + d * k)); line(p, CGPointMake(x, y + a)); if (a) curve(p, CGPointMake(x + a, y), CGPointMake(x, y + a - a * k), CGPointMake(x + a - a * k, y)); [p closePath]; return p;
}
static void drawGradient(const Gradient& g, CGRect r) {
    NSMutableArray* cs = [NSMutableArray array]; std::vector<CGFloat> ps; for (auto& s : g.stops) { ps.push_back(std::clamp(s.pos, 0.f, 1.f));
#if W2N_MAC
        [cs addObject:[color(s.color) colorUsingColorSpace:[NSColorSpace sRGBColorSpace]]];
#else
        [cs addObject:(id)[color(s.color) resolvedColorWithTraitCollection:UITraitCollection.currentTraitCollection].CGColor];
#endif
    }
    CGFloat w = r.size.width, h = r.size.height, an = g.angle * M_PI / 180, sx = sin(an), sy = -cos(an), len = fabs(w * sx) + fabs(h * sy), cx = CGRectGetMidX(r), cy = CGRectGetMidY(r); CGPoint a = CGPointMake(cx - sx * len / 2, cy - sy * len / 2), b = CGPointMake(cx + sx * len / 2, cy + sy * len / 2); CGFloat rad = hypot(w / 2, h / 2);
#if W2N_MAC
    NSGradient* q = [[NSGradient alloc] initWithColors:cs atLocations:ps.data() colorSpace:[NSColorSpace sRGBColorSpace]]; NSGradientDrawingOptions o = NSGradientDrawsBeforeStartingLocation | NSGradientDrawsAfterEndingLocation; if (g.radial) [q drawFromCenter:CGPointMake(cx, cy) radius:0 toCenter:CGPointMake(cx, cy) radius:rad options:o]; else [q drawFromPoint:a toPoint:b options:o];
#else
    CGColorSpaceRef sp = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGGradientRef q = CGGradientCreateWithColors(sp, (__bridge CFArrayRef)cs, ps.data()); CGContextRef c = UIGraphicsGetCurrentContext(); CGGradientDrawingOptions o = kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation; if (g.radial) CGContextDrawRadialGradient(c, q, CGPointMake(cx, cy), 0, CGPointMake(cx, cy), rad, o); else CGContextDrawLinearGradient(c, q, a, b, o); CGGradientRelease(q); CGColorSpaceRelease(sp);
#endif
}
static void setShadow(W2NColor* c, CGFloat x, CGFloat y, CGFloat blur) {
#if W2N_MAC
    NSShadow* s = [[NSShadow alloc] init]; [s setShadowColor:c]; [s setShadowOffset:NSMakeSize(x, -y)]; [s setShadowBlurRadius:blur]; [s set];  // el desplazamiento de NSShadow usa el eje y hacia arriba
#else
    CGContextSetShadowWithColor(UIGraphicsGetCurrentContext(), CGSizeMake(x, y), blur, c.CGColor);
#endif
}
void drawBox(const ViewStyle& s, CGRect r) {
    float rd[4]; std::copy(s.radius, s.radius + 4, rd); W2NPath* outer = roundedPath(r, rd); if (!s.background.transparent()) { [color(s.background) setFill]; [outer fill]; } if (!s.gradient.empty()) { push(); [outer addClip]; for (auto g = s.gradient.rbegin(); g != s.gradient.rend(); ++g) drawGradient(*g, r); pop(); }
    const float* b = s.borderWidth; CGRect in = CGRectMake(r.origin.x + b[3], r.origin.y + b[0], std::max((CGFloat)0, r.size.width - b[1] - b[3]), std::max((CGFloat)0, r.size.height - b[0] - b[2])); float ri[4] = {rd[0] - std::max(b[0], b[3]), rd[1] - std::max(b[0], b[1]), rd[2] - std::max(b[2], b[1]), rd[3] - std::max(b[2], b[3])};
    for (auto& h : s.shadow) if (h.inset) { push(); W2NPath* ip = roundedPath(in, ri); [ip addClip]; CGFloat sp = h.spread; CGRect hr = CGRectInset(in, sp, sp); W2NPath* ring = [W2NPath bezierPathWithRect:CGRectInset(r, -200, -200)]; append(ring, roundedPath(hr, ri)); evenOdd(ring); setShadow(color(h.color), h.x, h.y, h.blur); [color(h.color) setFill]; [ring fill]; pop(); }
    if (!(b[0] || b[1] || b[2] || b[3])) return; bool same = true; for (int i = 1; i < 4; i++) same &= b[i] == b[0] && s.borderColor[i] == s.borderColor[0] && s.borderStyle[i] == s.borderStyle[0];
    if (same && s.borderStyle[0] == BorderStyle::Solid) { W2NPath* p = roundedPath(r, rd); append(p, roundedPath(in, ri)); evenOdd(p); [color(s.borderColor[0]) setFill]; [p fill]; return; }
    for (int i = 0; i < 4; i++) {  // cada lado se recorta con su trapecio
        if (!b[i] || s.borderColor[i].transparent()) continue; CGFloat x0 = r.origin.x, y0 = r.origin.y, x1 = CGRectGetMaxX(r), y1 = CGRectGetMaxY(r), a0 = in.origin.x, c0 = in.origin.y, a1 = CGRectGetMaxX(in), c1 = CGRectGetMaxY(in); CGPoint q[4]; if (i == 0) { q[0] = {x0, y0}; q[1] = {x1, y0}; q[2] = {a1, c0}; q[3] = {a0, c0}; } else if (i == 1) { q[0] = {x1, y0}; q[1] = {x1, y1}; q[2] = {a1, c1}; q[3] = {a1, c0}; } else if (i == 2) { q[0] = {x1, y1}; q[1] = {x0, y1}; q[2] = {a0, c1}; q[3] = {a1, c1}; } else { q[0] = {x0, y1}; q[1] = {x0, y0}; q[2] = {a0, c0}; q[3] = {a0, c1}; }
        push(); W2NPath* tr = [W2NPath bezierPath]; [tr moveToPoint:q[0]]; for (int k = 1; k < 4; k++) line(tr, q[k]); [tr closePath]; [tr addClip];
        if (s.borderStyle[i] == BorderStyle::Dashed || s.borderStyle[i] == BorderStyle::Dotted) { float m[4]; for (int k = 0; k < 4; k++) m[k] = rd[k] - b[i] / 2; W2NPath* p = roundedPath(CGRectInset(r, b[i] / 2, b[i] / 2), m); [p setLineWidth:b[i]]; bool dot = s.borderStyle[i] == BorderStyle::Dotted; CGFloat d[2] = {dot ? 0.01 : b[i] * 3., dot ? b[i] * 2. : b[i] * 3.};
#if W2N_MAC
            [p setLineCapStyle:dot ? NSRoundLineCapStyle : NSButtLineCapStyle];
#else
            p.lineCapStyle = dot ? kCGLineCapRound : kCGLineCapButt;
#endif
            [p setLineDash:d count:2 phase:0]; [color(s.borderColor[i]) setStroke]; [p stroke]; }
        else { W2NPath* p = roundedPath(r, rd); append(p, roundedPath(in, ri)); evenOdd(p); [color(s.borderColor[i]) setFill]; [p fill]; if (s.borderStyle[i] == BorderStyle::Double) {} }
        pop();
    }
}
void drawShadows(const ViewStyle& s, CGRect box) {
    for (auto h = s.shadow.rbegin(); h != s.shadow.rend(); ++h) { if (h->inset) continue; push(); CGFloat m = h->blur + std::fabs(h->spread) + std::max(std::fabs(h->x), std::fabs(h->y)) + 4; W2NPath* clip = [W2NPath bezierPathWithRect:CGRectInset(box, -m, -m)]; append(clip, roundedPath(box, s.radius)); evenOdd(clip); [clip addClip];
        float r[4]; for (int i = 0; i < 4; i++) r[i] = s.radius[i] > 0 ? s.radius[i] + h->spread : 0; W2NPath* p = roundedPath(CGRectInset(box, -h->spread, -h->spread), r); Color op = h->color; if (op.kind == Color::RGB) op.a = 255;
        if (h->blur <= 0) { push(); W2NPath* q = roundedPath(CGRectOffset(CGRectInset(box, -h->spread, -h->spread), h->x, h->y), r); [color(h->color) setFill]; [q fill]; pop(); } else { setShadow(color(h->color), h->x, h->y, h->blur); [color(op) setFill]; [p fill]; } pop(); }  // solo se ve la parte exterior a la caja
}
void drawImage(W2NImage* img, CGRect r, ObjectFit fit, bool pixelated) {
    if (!img) return; CGSize s = [img size]; if (s.width <= 0 || s.height <= 0) return; CGFloat kx = r.size.width / s.width, ky = r.size.height / s.height, k = fit == ObjectFit::Cover ? std::max(kx, ky) : fit == ObjectFit::None ? 1 : fit == ObjectFit::ScaleDown ? std::min((CGFloat)1, std::min(kx, ky)) : std::min(kx, ky); CGFloat w = fit == ObjectFit::Fill ? r.size.width : s.width * k, h = fit == ObjectFit::Fill ? r.size.height : s.height * k; CGRect d = CGRectMake(CGRectGetMidX(r) - w / 2, CGRectGetMidY(r) - h / 2, w, h); push(); [[W2NPath bezierPathWithRect:r] addClip];
#if W2N_MAC
    [[NSGraphicsContext currentContext] setImageInterpolation:pixelated ? NSImageInterpolationNone : NSImageInterpolationDefault];
    [img drawInRect:d fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1 respectFlipped:YES hints:nil];
#else
    CGContextSetInterpolationQuality(UIGraphicsGetCurrentContext(), pixelated ? kCGInterpolationNone : kCGInterpolationDefault); [img drawInRect:d];
#endif
    pop();
}
CGAffineTransform transformFor(const ViewStyle& s, CGFloat w, CGFloat h) { const float* m = s.transform; CGFloat cx = w / 2, cy = h / 2; CGAffineTransform t; t.a = m[0]; t.b = m[1]; t.c = m[2]; t.d = m[3]; t.tx = cx - (m[0] * cx + m[2] * cy) + m[4]; t.ty = cy - (m[1] * cx + m[3] * cy) + m[5]; return t; }
std::string dataDir(const std::string& app) { NSArray* a = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES); NSString* p = [([a count] ? [a objectAtIndex:0] : NSTemporaryDirectory()) stringByAppendingPathComponent:str(app)]; [[NSFileManager defaultManager] createDirectoryAtPath:p withIntermediateDirectories:YES attributes:nil error:NULL]; return str(p); }
}  // namespace w2n::apple

// ================================================================ edición
#if W2N_MAC
#define W2N_TV(v) ((NSTextView*)(v))
#else
#define W2N_TV(v) ((UITextView*)(v))
#endif
void w2nSelect(id view, int a, int b) { NSUInteger n = [[W2N_TV(view) textStorage] length]; NSUInteger x = std::min<NSUInteger>(n, std::max(0, a)), y = std::min<NSUInteger>(n, std::max(a, b)); NSRange r = NSMakeRange(x, y - x), c = [W2N_TV(view) selectedRange]; if (c.location != r.location || c.length != r.length) [W2N_TV(view) setSelectedRange:r]; }
@implementation W2NEdits
- (void)changed:(NSTextStorage*)ts range:(NSRange)r delta:(NSInteger)d { if (quiet) return; if (log.empty()) [self performSelectorOnMainThread:@selector(flush) withObject:nil waitUntilDone:NO]; log.push_back({(int)r.location, (int)((NSInteger)r.length - d), w2n::apple::str([[ts string] substringWithRange:r])}); }
#ifdef W2N_GNUSTEP
- (void)textStorageDidProcessEditing:(NSNotification*)n { NSTextStorage* ts = [n object]; if ([ts editedMask] & NSTextStorageEditedCharacters) [self changed:ts range:[ts editedRange] delta:[ts changeInLength]]; }
#else
- (void)textStorage:(NSTextStorage*)ts didProcessEditing:(NSTextStorageEditActions)m range:(NSRange)r changeInLength:(NSInteger)d { if (m & NSTextStorageEditedCharacters) [self changed:ts range:r delta:d]; }
#endif
- (void)flush { std::vector<W2NEdit> l; l.swap(log); W2NEdits* keep = self; for (auto& e : l) if (keep->send) keep->send(e); }
- (void)put:(const w2n::TextContent&)t {
    if (!view) return; NSAttributedString* s = w2n::apple::attributed(t); NSTextStorage* ts = [W2N_TV(view) textStorage]; NSString *old = [ts string], *now = [s string], *nb = @"\u00a0"; NSUInteger n = [now length]; bool was = quiet; quiet = true;
#if W2N_MAC
    bool marked = [W2N_TV(view) hasMarkedText];
#else
    bool marked = [W2N_TV(view) markedTextRange] != nil;
#endif
    if (n == [old length] && [[old stringByReplacingOccurrencesOfString:nb withString:@" "] isEqualToString:[now stringByReplacingOccurrencesOfString:nb withString:@" "]]) {
        if (!marked && n) { NSRange sel = [W2N_TV(view) selectedRange]; [ts beginEditing]; for (NSUInteger i = 0; i < n; i++) if ([now characterAtIndex:i] != [[ts string] characterAtIndex:i]) [ts replaceCharactersInRange:NSMakeRange(i, 1) withString:[now substringWithRange:NSMakeRange(i, 1)]]; for (NSUInteger i = 0; i < n;) { NSRange r; NSDictionary* a = [s attributesAtIndex:i effectiveRange:&r]; [ts setAttributes:a range:r]; i = NSMaxRange(r); } [ts endEditing]; NSRange c = [W2N_TV(view) selectedRange]; if (c.location != sel.location || c.length != sel.length) [W2N_TV(view) setSelectedRange:sel]; }
    } else { NSRange sel = [W2N_TV(view) selectedRange]; [ts setAttributedString:s]; w2nSelect(view, (int)std::min(sel.location, n), (int)std::min(sel.location, n)); [[W2N_TV(view) undoManager] removeAllActions]; }  // los pasos de deshacer ya no corresponden al texto
    if (!n && !t.runs.empty()) { w2n::TextContent one = t; one.runs[0].text = " "; [W2N_TV(view) setTypingAttributes:[w2n::apple::attributed(one) attributesAtIndex:0 effectiveRange:NULL]]; } quiet = was;
}
@end
