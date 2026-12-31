// Web2Native — backend de iOS y iPadOS (UIKit).
#import "apple_common.h"
#import "uikit_backend.h"
#import "apple_surface.h"
#import "apple_fx.h"
#import "apple_sys.h"
#include <set>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIGestureRecognizerSubclass.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#include <map>
#include <unordered_map>
using namespace w2n; using namespace w2n::apple;
class IosBackend;

@interface W2NShadowView : UIView { @public ViewStyle style; CGFloat margin; } @end
/** UIScrollView no se desplaza si el dedo empieza en un botón. En un navegador sí. */
@interface W2NScroll : UIScrollView @end
@implementation W2NScroll
- (BOOL)touchesShouldCancelInContentView:(UIView*)v { return [v isKindOfClass:UIButton.class] || [super touchesShouldCancelInContentView:v]; }
@end
/** <textarea> con line-height: el cursor ocupa su renglón. UIKit lo sube según NSBaselineOffset. */
@interface W2NArea : UITextView @property(nonatomic) CGFloat line; @end
@implementation W2NArea
- (CGRect)caretRectForPosition:(UITextPosition*)p {
    CGRect r = [super caretRectForPosition:p]; if (self.line <= 0) return r; NSLayoutManager* m = self.layoutManager; NSUInteger n = self.textStorage.length, c = (NSUInteger)std::max<NSInteger>(0, [self offsetFromPosition:self.beginningOfDocument toPosition:p]);
    CGRect f = !n || (c >= n && [self.textStorage.string hasSuffix:@"\n"]) ? m.extraLineFragmentRect : [m lineFragmentRectForGlyphAtIndex:[m glyphIndexForCharacterAtIndex:std::min(c, n - 1)] effectiveRange:NULL];
    r.origin.y = f.origin.y + self.textContainerInset.top; r.size.height = self.line; return r;
}
@end
@interface W2NBox : UIView <UITextFieldDelegate, UITextViewDelegate, UITableViewDataSource, UITableViewDelegate, UIScrollViewDelegate> {
@public
    IosBackend* be; ViewId vid; ViewKind kind; ViewStyle style; ControlState ctl; TableData table; TextContent text; w2n::Rect frameIn; float inset[4]; bool plain, quiet, rootScroll; ObjectFit fit;
}
@property(nonatomic, strong) UIView* inner; @property(nonatomic, strong) UIView* clip; @property(nonatomic, strong) W2NShadowView* shadowView; @property(nonatomic, copy) NSArray<UIView*>* kids; @property(nonatomic, strong) UIImage* image; @property(nonatomic, strong) UIView* content; @property(nonatomic, strong) NSTextStorage* storage; @property(nonatomic, strong) W2NEdits* edits; @property(nonatomic, strong) UILabel* hint;
- (void)place; - (void)rehost; - (void)buildControl;
@end
// Cada dedo o lápiz. page: la página maneja el gesto. gone: lo maneja el sistema (desplazamiento).
struct Finger { W2NBox* __weak box; CGPoint start; int id = 1, kind = 1, touch = 0, clicks = 1, serial = 0; bool moved = false, page = false, gone = false; };
@interface W2NTouches : UIGestureRecognizer <UIGestureRecognizerDelegate> { @public IosBackend* be; std::map<void*, Finger> fingers; int serial; } @end
@interface W2NProxy : NSObject <UIDocumentPickerDelegate, UIColorPickerViewControllerDelegate> { @public IosBackend* be; uint32_t token; std::string saveName; }  // CADisplayLink y NSTimer retienen a su destino: este objeto evita el ciclo
- (void)tick:(CADisplayLink*)l; - (void)woken; - (void)keyboard:(NSNotification*)n; - (void)hover:(UIHoverGestureRecognizer*)g; - (void)active:(NSNotification*)n;
@end

class IosBackend : public Backend {
public:
    W2NHostView* __weak host; UIView* page = nil; UIView* fixedHost = nil; W2NProxy* proxy; CADisplayLink* link; std::unordered_map<ViewId, W2NBox*> views; std::unique_ptr<Engine> engine; std::string appId; bool framePending = false;
    W2NBox* at(ViewId i) { return views.at(i); }
    UIViewController* controller() { for (UIResponder* r = host; r; r = r.nextResponder) if ([r isKindOfClass:UIViewController.class]) { UIViewController* c = (UIViewController*)r; while (c.presentedViewController) c = c.presentedViewController; return c; } return nil; }
    Env environment() override {
        Env e = platformEnv(Platform::IOS); W2NHostView* h = host; UIEdgeInsets s = h.safeAreaInsets; e.width = std::max(1., h.bounds.size.width - s.left - s.right); e.height = std::max(1., h.bounds.size.height - s.top - s.bottom); e.scale = h.traitCollection.displayScale; e.dark = h.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark; e.reducedMotion = UIAccessibilityIsReduceMotionEnabled();
        e.systemFontSize = [UIFont preferredFontForTextStyle:UIFontTextStyleBody].pointSize; return e;  // respeta el tamaño de texto elegido por la persona
    }
    void createView(ViewId i, ViewKind k) override {
        W2NBox* v = [[W2NBox alloc] initWithFrame:CGRectZero]; v->be = this; v->vid = i; v->kind = k; v.backgroundColor = UIColor.clearColor; v.opaque = NO; v.contentMode = UIViewContentModeRedraw; views[i] = v;
        if (k == ViewKind::Scroll) { UIScrollView* s = [W2NScroll new]; s.delegate = v; s.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever; s.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive; v.content = [UIView new]; [s addSubview:v.content]; v.inner = s; [v addSubview:s]; }
        else if (k == ViewKind::Text || k == ViewKind::Editor) { NSTextStorage* ts = [NSTextStorage new]; NSLayoutManager* lm = newLayoutManager(); NSTextContainer* tc = [[NSTextContainer alloc] initWithSize:CGSizeMake(10, 1e7)]; tc.lineFragmentPadding = 0; [lm addTextContainer:tc]; [ts addLayoutManager:lm]; v.storage = ts; UITextView* t = [[UITextView alloc] initWithFrame:CGRectZero textContainer:tc]; t.editable = NO; t.scrollEnabled = NO; t.backgroundColor = UIColor.clearColor; t.textContainerInset = UIEdgeInsetsZero; t.dataDetectorTypes = UIDataDetectorTypeNone; t.textDragInteraction.enabled = NO; v.inner = t; [v addSubview:t]; t.delegate = v;
            if (k == ViewKind::Editor) { t.editable = YES; t.allowsEditingTextAttributes = YES; W2NEdits* d = [W2NEdits new]; d->view = t; IosBackend* me = this; ViewId id = i; d->send = [me, id](const W2NEdit& e) { if (me->engine && me->views.count(id)) me->engine->onEdit(id, e.start, e.removed, e.text); }; ts.delegate = d; v.edits = d; } }
        else if (k == ViewKind::Video) { v->plain = true; v.inner = [UIView new]; [v addSubview:v.inner]; }
        else if (k == ViewKind::Canvas) { v->plain = true; UIView* c = [UIView new]; c.userInteractionEnabled = NO; c.layer.contentsGravity = kCAGravityResize; v.inner = c; [v addSubview:c]; }
    }
    std::shared_ptr<Surface2D> createSurface(int w, int h) override { return makeSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return decodeSurface(b); } bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) override { return apple::decodeAudio(p, n, o); }
    std::unique_ptr<GlContext> createGl() override { return makeGl([this](ViewId i) -> CALayer* { auto it = views.find(i); if (it == views.end() || it->second->kind != ViewKind::Canvas) return nil; return it->second.inner.layer; }); }
    SysTable sys; bool system(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r) override {
        if (!sys.host.media) { sys.host.media = [this](uint32_t v) -> ::id { auto it = views.find(v); return it != views.end() && it->second->kind == ViewKind::Video ? it->second.inner : nil; }; sys.host.parent = [this]() -> ::id { return controller(); }; } return sys.run(id, op, json, std::move(data), r);
    }
    std::shared_ptr<Surface2D> mediaFrame(uint32_t id) override { return sys.frame(id); }
    void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { CGImageRef g = s ? surfaceImage(*s) : nullptr; [CATransaction begin]; [CATransaction setDisableActions:YES]; at(i).inner.layer.contents = (__bridge id)g; [CATransaction commit]; if (g) CGImageRelease(g); }
    std::function<void(std::string, bool)> colorCb; static std::string hexOf(UIColor* c) { Color k = resolveColor(c); char b[8]; snprintf(b, sizeof b, "#%02x%02x%02x", k.r, k.g, k.b); return b; }
    void pickColor(ViewId near, const std::string& hex, std::function<void(std::string, bool)> cb) override {
        unsigned v = (unsigned)strtoul(hex.c_str() + (hex[0] == '#'), nullptr, 16); UIColorPickerViewController* p = [UIColorPickerViewController new]; p.supportsAlpha = NO; p.selectedColor = [UIColor colorWithRed:(v >> 16 & 255) / 255. green:(v >> 8 & 255) / 255. blue:(v & 255) / 255. alpha:1]; p.delegate = proxy; colorCb = std::move(cb); auto it = views.find(near); if (it != views.end() && UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad) { p.modalPresentationStyle = UIModalPresentationPopover; p.popoverPresentationController.sourceView = it->second; p.popoverPresentationController.sourceRect = it->second.bounds; } [controller() presentViewController:p animated:YES completion:nil];
    }
    void destroyView(ViewId i) override { auto it = views.find(i); if (it == views.end()) return; W2NBox* v = it->second; v->be = nullptr; if (fx.erase(i)) clearEffects(v); [v removeFromSuperview]; views.erase(it); }
    void setChildren(ViewId i, const std::vector<ViewId>& k) override {
        NSMutableArray* a = [NSMutableArray array]; for (auto c : k) [a addObject:at(c)]; if (i) { W2NBox* v = at(i); v.kids = a; [v rehost]; return; }
        for (UIView* s in page.subviews) if (![a containsObject:s]) [s removeFromSuperview]; for (UIView* s in fixedHost.subviews) if (![a containsObject:s]) [s removeFromSuperview]; bool first = true; for (W2NBox* s in a) { s->rootScroll = first; [first ? page : fixedHost addSubview:s]; if (first) { ((UIScrollView*)s.inner).contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentAlways; [s place]; } first = false; }
    }
    void setFrame(ViewId i, w2n::Rect f, const float in[4]) override { W2NBox* v = at(i); v->frameIn = f; std::copy(in, in + 4, v->inset); [v place]; }
    void setStyle(ViewId i, const ViewStyle& s) override {
        W2NBox* v = at(i); bool clip = v->style.clip != s.clip; v->style = s; v->fit = s.fit; v.alpha = s.opacity; v.hidden = !s.visible; if (v->kind == ViewKind::Canvas) v.inner.layer.magnificationFilter = s.pixelated ? kCAFilterNearest : kCAFilterLinear; if (s.clipPoly.size() >= 6) { CAShapeLayer* m = [CAShapeLayer layer]; UIBezierPath* p = [UIBezierPath bezierPath]; [p moveToPoint:CGPointMake(s.clipPoly[0], s.clipPoly[1])]; for (size_t k = 2; k + 1 < s.clipPoly.size(); k += 2) [p addLineToPoint:CGPointMake(s.clipPoly[k], s.clipPoly[k + 1])]; [p closePath]; m.path = p.CGPath; v.layer.mask = m; } else if (v.layer.mask) v.layer.mask = nil; if (clip) [v rehost]; bool sh = false; for (auto& h : s.shadow) sh |= !h.inset; if (sh && !v.shadowView) { v.shadowView = [W2NShadowView new]; v.shadowView.backgroundColor = UIColor.clearColor; v.shadowView.userInteractionEnabled = NO; v.shadowView.contentMode = UIViewContentModeRedraw; [v insertSubview:v.shadowView atIndex:0]; } else if (!sh && v.shadowView) { [v.shadowView removeFromSuperview]; v.shadowView = nil; }
        if (v->kind == ViewKind::Scroll) { UIScrollView* q = (UIScrollView*)v.inner; q.scrollEnabled = v->rootScroll || s.scrollX || s.scrollY; q.alwaysBounceVertical = v->rootScroll; } if (!s.label.empty()) { UIView* t = v.inner && v->kind != ViewKind::Scroll ? v.inner : v; t.accessibilityLabel = str(s.label); if (s.role == "img") { v.isAccessibilityElement = YES; v.accessibilityTraits = UIAccessibilityTraitImage; } } if (s.role == "heading") for (UIView* k in v.kids) if ([k isKindOfClass:W2NBox.class] && ((W2NBox*)k)->kind == ViewKind::Text) ((W2NBox*)k).inner.accessibilityTraits |= UIAccessibilityTraitHeader;
        applyBlend(v, s); if (hasEffects(s)) fx.insert(i); else if (fx.erase(i)) clearEffects(v);
        [v place]; [v setNeedsDisplay]; [v.shadowView setNeedsDisplay];
    }
    std::set<ViewId> fx; bool fxWait = false; void didFlush() override { if (fx.empty() || fxWait) return; fxWait = true; W2NProxy* p = proxy; dispatch_async(dispatch_get_main_queue(), ^{ if (p->be) p->be->refreshFx(); }); }  // después de que UIKit coloque las vistas
    void refreshFx() { fxWait = false; [host layoutIfNeeded]; for (ViewId i : fx) if (views.count(i)) refreshEffects(at(i), page, at(i)->style); }
    void setText(ViewId i, const TextContent& t) override { W2NBox* v = at(i); v->text = t; UITextView* tv = (UITextView*)v.inner; if (v.edits) { v->quiet = true; float top = t.paras.empty() ? 0 : t.paras[0].before; tv.textContainerInset = UIEdgeInsetsMake(top, 0, 0, 0); [v.edits put:t]; if (!t.hint.empty() && !t.runs.empty()) { if (!v.hint) { v.hint = [UILabel new]; v.hint.numberOfLines = 0; [tv addSubview:v.hint]; } TextContent h = t; h.runs.resize(1); h.runs[0].text = h.hint; h.runs[0].color = h.hintColor; v.hint.attributedText = attributed(h); CGSize z = [v.hint sizeThatFits:CGSizeMake(std::max(1.f, v->frameIn.w), 1e5)]; v.hint.frame = CGRectMake(0, top, z.width, z.height); } v.hint.hidden = tv.textStorage.length > 0 || t.hint.empty(); v->quiet = false; [v place]; return; }
        tv.selectable = t.selectable; tv.tintColor = t.selBack.transparent() ? nil : [color(t.selBack) colorWithAlphaComponent:1]; tv.linkTextAttributes = @{}; tv.textContainer.maximumNumberOfLines = t.ellipsis && !t.wrap ? 1 : 0; tv.textContainer.lineBreakMode = t.ellipsis && !t.wrap ? NSLineBreakByTruncatingTail : NSLineBreakByWordWrapping; [tv.textStorage setAttributedString:attributed(t)]; [v place]; }
    void setControl(ViewId i, const ControlState& c) override { W2NBox* v = at(i); v->ctl = c; [v buildControl]; [v place]; }
    void setImage(ViewId i, const std::string&, const Blob& b) override { W2NBox* v = at(i); v.image = image(b); [v setNeedsDisplay]; }
    void setTable(ViewId i, const TableData& t) override { W2NBox* v = at(i); v->table = t; [v buildControl]; [v place]; }
    void setContentSize(ViewId i, float w, float h) override { W2NBox* v = at(i); UIScrollView* s = (UIScrollView*)v.inner; s.contentSize = CGSizeMake(w, h); v.content.frame = CGRectMake(0, 0, w, h); }
    void scrollTo(ViewId i, float x, float y, bool anim) override { UIScrollView* s = (UIScrollView*)at(i).inner; UIEdgeInsets a = s.adjustedContentInset; CGFloat mx = std::max(0., s.contentSize.width + a.right - s.bounds.size.width), my = std::max(-a.top, s.contentSize.height + a.bottom - s.bounds.size.height); [s setContentOffset:CGPointMake(std::clamp((CGFloat)x - a.left, -a.left, std::max(-a.left, mx)), std::clamp((CGFloat)y - a.top, -a.top, my)) animated:anim]; }
    void focus(ViewId i, bool on) override { W2NBox* v = at(i); if (!v.inner) return; v->quiet = true; if (on) [v.inner becomeFirstResponder]; else [v.inner resignFirstResponder]; v->quiet = false; }
    void setSelection(ViewId i, int a, int b) override { W2NBox* v = at(i); v->quiet = true; if ([v.inner isKindOfClass:UITextView.class]) w2nSelect(v.inner, a, b); else if ([v.inner isKindOfClass:UITextField.class]) { UITextField* f = (UITextField*)v.inner; NSInteger n = f.text.length; UITextPosition* p = [f positionFromPosition:f.beginningOfDocument offset:std::min<NSInteger>(n, a)]; UITextPosition* q = [f positionFromPosition:f.beginningOfDocument offset:std::min<NSInteger>(n, b)]; if (p && q) f.selectedTextRange = [f textRangeFromPosition:p toPosition:q]; } v->quiet = false; }

    TextMetrics measureText(const TextContent& t, float w) override { return measure(t, w); }
    int hitText(ViewId i, float x, float y) override { UITextView* t = (UITextView*)at(i).inner; return runAt(t.layoutManager, t.textContainer, t.textStorage, CGPointMake(x, y)); }
    static UIView* makeControl(const ControlState& c, W2NBox* target); static void configure(UIView* k, const ControlState& c, W2NBox* target);
    ControlSize measureControl(const ControlState& c) override {
        UIFont* f = font(c.family, c.fontSize, c.weight, c.italic); CGFloat lh = ceil(f.lineHeight);
        switch (c.kind) {
            case ViewKind::TextArea: { CGFloat p = c.native ? 8 : 0; return {(float)(c.cols * c.fontSize * .55 + 2 * p), (float)(lh * c.rows + 2 * p), (float)(f.ascender + p)}; } case ViewKind::Progress: return c.indeterminate ? ControlSize{20, 20, 16} : ControlSize{160, 4, 4}; case ViewKind::Slider: return {150, 31, 21}; case ViewKind::Switch: { CGSize s = [UISwitch new].intrinsicContentSize; return {(float)s.width, (float)s.height, (float)(s.height * .7)}; } case ViewKind::Checkbox: case ViewKind::Radio: { float z = ceil(c.fontSize * 1.5); return {z, z, z * .72f}; }
            case ViewKind::TextField: { float h = c.native ? std::max(34., lh + 14) : lh; return {(float)(c.cols * c.fontSize * .55 + (c.native ? 14 : 0)), h, (float)((h - lh) / 2 + f.ascender)}; } default: { UIView* k = makeControl(c, nil); configure(k, c, nil); CGSize s = [k systemLayoutSizeFittingSize:UILayoutFittingCompressedSize]; return {(float)ceil(s.width), (float)ceil(s.height), (float)((s.height - lh) / 2 + f.ascender)}; } }
    }
    ControlSize measureTable(const TableData& t, float w) override { return {std::isfinite(w) ? w : 300, (float)(t.rows.size() * 44 + (t.header.empty() ? 0 : 34)), 0}; }
    bool imageSize(const std::string&, const Blob& b, float& w, float& h) override { UIImage* i = image(b); w = i.size.width * i.scale; h = i.size.height * i.scale; return w > 0 && h > 0; }
    Color resolve(SysColor c) override { __block Color r; [host.traitCollection performAsCurrentTraitCollection:^{ r = resolveColor(systemColor(c)); }]; return r; }
    void registerFont(const FontFaceInfo& f, const Blob& b) override { apple::registerFont(f, [NSData dataWithBytes:b.data length:b.size]); }
    void requestFrame() override { framePending = true; if (!link) { link = [CADisplayLink displayLinkWithTarget:proxy selector:@selector(tick:)]; [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes]; } link.paused = NO; }
    void setTimer(uint32_t id, double ms) override { W2NProxy* p = proxy; NSTimer* t = [NSTimer timerWithTimeInterval:std::max(0., ms / 1000) repeats:NO block:^(NSTimer*) { if (p->be) p->be->engine->onTimer(id); }]; [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes]; }
    void wake() override { [proxy performSelectorOnMainThread:@selector(woken) withObject:nil waitUntilDone:NO]; }

    void setTitle(const std::string& t) override { UIViewController* c = controller(); c.title = str(t); host.window.windowScene.title = str(t); }
    void windowCommand(const std::string& c, float, float) override { if (c == "close") { UIViewController* v = controller(); if (v.presentingViewController) [v dismissViewControllerAnimated:YES completion:nil]; } }
    void setMenu(const std::vector<MenuItem>& m) override { if (!m.empty()) log("warn", "w2n.menu no tiene efecto en iOS"); }
    int alert(const std::string& kind, const std::string& msg, std::string& input) override {
        UIViewController* c = controller(); if (!c) return 0; __block int r = -1; __block NSString* out = nil; UIAlertController* a = [UIAlertController alertControllerWithTitle:nil message:str(msg) preferredStyle:UIAlertControllerStyleAlert]; if (kind == "prompt") { NSString* d = str(input); [a addTextFieldWithConfigurationHandler:^(UITextField* f) { f.text = d; }]; }
        if (kind != "alert") [a addAction:[UIAlertAction actionWithTitle:@"Cancelar" style:UIAlertActionStyleCancel handler:^(UIAlertAction*) { r = 0; }]]; UIAlertController* __weak wa = a; [a addAction:[UIAlertAction actionWithTitle:@"Aceptar" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) { out = wa.textFields.firstObject.text; r = 1; }]]; [c presentViewController:a animated:YES completion:nil];
        while (r < 0) [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.05]]; if (r && out) input = str(out); return r;  // alert() es síncrono en la web
    }
    void fileDialog(const DialogRequest& r) override {  // iOS no da una ruta de guardado libre: para guardar se elige la carpeta
        NSMutableArray<UTType*>* t = [NSMutableArray array]; if (r.kind != DialogRequest::Open) [t addObject:UTTypeFolder]; else { for (auto& e : r.extensions) if (UTType* u = [UTType typeWithFilenameExtension:str(e)]) [t addObject:u]; if (!t.count) [t addObject:UTTypeItem]; } UIDocumentPickerViewController* p = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:t]; p.allowsMultipleSelection = r.multiple; p.delegate = proxy; proxy->token = r.token; proxy->saveName = r.kind == DialogRequest::Save ? (r.name.empty() ? "archivo" : r.name) : ""; [controller() presentViewController:p animated:YES completion:nil];
    }
    void notify(const std::string& t, const std::string& b) override { NSString *ti = str(t), *bo = str(b); UNUserNotificationCenter* c = UNUserNotificationCenter.currentNotificationCenter; [c requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound completionHandler:^(BOOL ok, NSError*) { if (!ok) return; UNMutableNotificationContent* n = [UNMutableNotificationContent new]; n.title = ti; n.body = bo; [c addNotificationRequest:[UNNotificationRequest requestWithIdentifier:NSUUID.UUID.UUIDString content:n trigger:nil] withCompletionHandler:nil]; }]; }
    std::string clipboardGet() override { return str(UIPasteboard.generalPasteboard.string); } void clipboardSet(const std::string& s) override { UIPasteboard.generalPasteboard.string = str(s); }
    void openUrl(const std::string& u) override { NSURL* l = [NSURL URLWithString:str(u)]; if (l) [UIApplication.sharedApplication openURL:l options:@{} completionHandler:nil]; }
    void openWindow(const std::string& p, const std::string&, float, float) override { W2NViewController* v = [W2NViewController new]; v.page = str(p); [controller() presentViewController:v animated:YES completion:nil]; }
    std::string dataDir() override { return apple::dataDir(appId); }
    void log(const std::string& l, const std::string& m) override { NSLog(@"[w2n %@] %@", str(l), str(m)); }
};

// ================================================================ controles
static NSString* symbol(const ControlState& c) { return c.kind == ViewKind::Radio ? (c.checked ? @"circle.inset.filled" : @"circle") : (c.checked ? @"checkmark.square.fill" : @"square"); }
UIView* IosBackend::makeControl(const ControlState& c, W2NBox* t) {
    switch (c.kind) {
        case ViewKind::TextField: { UITextField* f = [UITextField new]; f.delegate = t; if (t) [f addTarget:t action:@selector(edited:) forControlEvents:UIControlEventEditingChanged]; return f; }
        case ViewKind::Slider: { UISlider* s = [UISlider new]; if (t) { [s addTarget:t action:@selector(slid:) forControlEvents:UIControlEventValueChanged]; [s addTarget:t action:@selector(slideEnd:) forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside]; } return s; }
        case ViewKind::Switch: { UISwitch* s = [UISwitch new]; if (t) [s addTarget:t action:@selector(switched:) forControlEvents:UIControlEventValueChanged]; return s; }
        default: { UIButton* b = [UIButton buttonWithType:c.native ? UIButtonTypeSystem : UIButtonTypeCustom]; if (t) { [b addTarget:t action:@selector(tapped:) forControlEvents:UIControlEventTouchUpInside]; } return b; }
    }
}
void IosBackend::configure(UIView* k, const ControlState& c, W2NBox* t) {
    if (c.themed()) k.overrideUserInterfaceStyle = c.dark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
    UIFont* f = font(c.family, c.fontSize, c.weight, c.italic); k.tintColor = c.tint == Color::system(SysColor::Accent) ? nil : color(c.tint); if ([k isKindOfClass:UIControl.class]) ((UIControl*)k).enabled = c.enabled;
    switch (c.kind) {
        case ViewKind::Button: { UIButton* b = (UIButton*)k; if (!c.native) break; UIButtonConfiguration* g = c.primary ? UIButtonConfiguration.filledButtonConfiguration : UIButtonConfiguration.grayButtonConfiguration; g.attributedTitle = [[NSAttributedString alloc] initWithString:str(c.text) attributes:@{NSFontAttributeName: f}]; g.titleLineBreakMode = NSLineBreakByTruncatingTail; b.configuration = g; break; }
        case ViewKind::Checkbox: case ViewKind::Radio: { UIButton* b = (UIButton*)k; UIImageSymbolConfiguration* s = [UIImageSymbolConfiguration configurationWithPointSize:c.fontSize * 1.2]; [b setImage:[UIImage systemImageNamed:symbol(c) withConfiguration:s] forState:UIControlStateNormal]; b.accessibilityTraits = c.checked ? UIAccessibilityTraitButton | UIAccessibilityTraitSelected : UIAccessibilityTraitButton; break; }
        case ViewKind::Switch: ((UISwitch*)k).on = c.checked; if (!(c.tint == Color::system(SysColor::Accent))) ((UISwitch*)k).onTintColor = color(c.tint); break;
        case ViewKind::Slider: { UISlider* s = (UISlider*)k; s.minimumValue = c.min; s.maximumValue = c.max; s.value = c.value; break; }
        case ViewKind::Select: { UIButton* b = (UIButton*)k; UIButtonConfiguration* g = c.native ? UIButtonConfiguration.grayButtonConfiguration : UIButtonConfiguration.plainButtonConfiguration; g.indicator = UIButtonConfigurationIndicatorPopup; if (!c.native) { g.contentInsets = NSDirectionalEdgeInsetsZero; g.baseForegroundColor = color(c.color); g.titleTextAttributesTransformer = ^NSDictionary*(NSDictionary* a) { NSMutableDictionary* m = [a mutableCopy]; m[NSFontAttributeName] = f; return m; }; } b.configuration = g; NSMutableArray* a = [NSMutableArray array]; W2NBox* __weak w = t; for (int i = 0; i < (int)c.options.size(); i++) { UIAction* x = [UIAction actionWithTitle:str(c.options[i]) image:nil identifier:nil handler:^(UIAction*) { W2NBox* q = w; if (q && q->be) q->be->engine->onAction(q->vid, Action::Select, "", i); }]; x.state = i == c.selected ? UIMenuElementStateOn : UIMenuElementStateOff; if (c.optionDisabled[i]) x.attributes = UIMenuElementAttributesDisabled; [a addObject:x]; } b.menu = [UIMenu menuWithChildren:a]; b.showsMenuAsPrimaryAction = YES; b.changesSelectionAsPrimaryAction = YES; break; }
        case ViewKind::TextField: { UITextField* x = (UITextField*)k; x.font = f; x.textColor = color(c.color); if (![x.text isEqualToString:str(c.text)]) x.text = str(c.text); x.borderStyle = c.native ? UITextBorderStyleRoundedRect : UITextBorderStyleNone; x.attributedPlaceholder = [[NSAttributedString alloc] initWithString:str(c.placeholder) attributes:@{NSForegroundColorAttributeName: color(c.placeholderColor)}]; x.secureTextEntry = c.type == "password"; x.keyboardType = c.type == "email" ? UIKeyboardTypeEmailAddress : c.type == "number" ? UIKeyboardTypeDecimalPad : c.type == "tel" ? UIKeyboardTypePhonePad : c.type == "url" ? UIKeyboardTypeURL : UIKeyboardTypeDefault; x.autocapitalizationType = c.type == "text" || c.type == "search" ? UITextAutocapitalizationTypeSentences : UITextAutocapitalizationTypeNone; x.textAlignment = c.align == TextAlign::Center ? NSTextAlignmentCenter : c.align == TextAlign::Right || c.align == TextAlign::End ? NSTextAlignmentRight : NSTextAlignmentNatural; x.returnKeyType = c.type == "search" ? UIReturnKeySearch : UIReturnKeyDone; break; }
        default: break;
    }
}

// ================================================================ vistas
@implementation W2NShadowView
- (void)drawRect:(CGRect)r { drawShadows(style, CGRectInset(self.bounds, margin, margin)); }
@end
@implementation W2NBox
- (UIView*)hostView { return kind == ViewKind::Scroll ? self.content : self.clip ?: self; }
- (void)rehost {
    bool need = style.clip && kind == ViewKind::Container; if (need && !self.clip) { self.clip = [UIView new]; self.clip.clipsToBounds = YES; [self addSubview:self.clip]; } else if (!need && self.clip) { [self.clip removeFromSuperview]; self.clip = nil; } UIView* h = [self hostView]; for (UIView* s in [h.subviews copy]) if (s != self.inner && s != self.clip && s != self.shadowView && ![self.kids containsObject:s] && [s isKindOfClass:W2NBox.class]) [s removeFromSuperview];
    for (UIView* s in self.kids) { [h addSubview:s]; if (kind == ViewKind::Button) s.userInteractionEnabled = NO; } [self place];
}
- (void)place {
    const w2n::Rect& f = frameIn; CGFloat w = f.w, h = f.h; const float* b = style.borderWidth; if (rootScroll) { self.frame = self.superview.bounds; self.inner.frame = self.bounds; return; }
    CGFloat bw = w > 0 ? w : 1, bh = h > 0 ? h : 1, dx = (bw - w) / 2, dy = (bh - h) / 2;  // VoiceOver ignora una vista sin tamaño, con todos sus hijos
    self.transform = CGAffineTransformIdentity; self.frame = CGRectMake(f.x, f.y, bw, bh); if (!isIdentity(style.transform)) { const float* m = style.transform; self.transform = CGAffineTransformMake(m[0], m[1], m[2], m[3], m[4] + m[0] * dx + m[2] * dy - dx, m[5] + m[1] * dx + m[3] * dy - dy); }  // UIView transforma alrededor del centro
    CGRect pad = CGRectMake(b[3], b[0], std::max((CGFloat)0, w - b[1] - b[3]), std::max((CGFloat)0, h - b[0] - b[2])); if (self.clip) { CGFloat rad = 0; CACornerMask cm = 0; static const CACornerMask q[] = {kCALayerMinXMinYCorner, kCALayerMaxXMinYCorner, kCALayerMaxXMaxYCorner, kCALayerMinXMaxYCorner}; for (int i = 0; i < 4; i++) if (style.radius[i] > 0) { rad = std::max(rad, (CGFloat)(style.radius[i] - b[0])); cm |= q[i]; } self.clip.layer.cornerRadius = std::max((CGFloat)0, rad); self.clip.layer.maskedCorners = cm; self.clip.frame = pad; self.clip.bounds = CGRectMake(b[3], b[0], pad.size.width, pad.size.height); }
    if (self.shadowView) { CGFloat m = 0; for (auto& s : style.shadow) m = std::max(m, (CGFloat)(s.blur + std::fabs(s.spread) + std::max(std::fabs(s.x), std::fabs(s.y)) + 6)); self.shadowView->margin = m; self.shadowView->style = style; self.shadowView.frame = CGRectMake(-m, -m, w + 2 * m, h + 2 * m); }
    if (!self.inner) return; if (kind == ViewKind::Scroll) { self.inner.frame = pad; self.content.bounds = CGRectMake(b[3], b[0], self.content.bounds.size.width, self.content.bounds.size.height); }
    else if (kind == ViewKind::Text || kind == ViewKind::Editor) { UITextView* t = (UITextView*)self.inner; bool free = !text.wrap && !text.ellipsis && (text.align == TextAlign::Start || text.align == TextAlign::Left); CGFloat tw = free ? 1e6 : std::max((CGFloat)1, w) + slack(text); t.textContainer.widthTracksTextView = NO; t.textContainer.heightTracksTextView = NO; t.textContainer.size = CGSizeMake(tw, 1e7); t.frame = CGRectMake(0, 0, free ? std::max(w, (CGFloat)ceil([t.layoutManager usedRectForTextContainer:t.textContainer].size.width) + 2) : w + slack(text), h); }
    else self.inner.frame = plain && kind != ViewKind::Button ? CGRectMake(inset[3], inset[0], std::max((CGFloat)0, w - inset[1] - inset[3]), std::max((CGFloat)0, h - inset[0] - inset[2])) : CGRectMake(0, 0, w, h);
}
- (void)drawRect:(CGRect)r { CGRect b = self.bounds; if (frameIn.w <= 0) b.size.width = 0; if (frameIn.h <= 0) b.size.height = 0;  /* la raíz es más alta que frameIn: cubre también las zonas de la barra de estado y de inicio */ drawBox(style, b); if (self.image) drawImage(self.image, CGRectMake(inset[3], inset[0], b.size.width - inset[1] - inset[3], b.size.height - inset[0] - inset[2]), fit, style.pixelated); }
- (BOOL)pointInside:(CGPoint)p withEvent:(UIEvent*)e { if ([super pointInside:p withEvent:e]) return YES; if (style.clip) return NO; for (UIView* k in self.kids) if (!k.hidden && k.userInteractionEnabled && [k pointInside:[self convertPoint:p toView:k] withEvent:e]) return YES; return NO; }  // overflow visible también recibe toques
- (UIView*)hitTest:(CGPoint)p withEvent:(UIEvent*)e { UIView* h = [super hitTest:p withEvent:e]; if (style.hitTest) return h;
    // pointer-events: none. UITextView devuelve subvistas propias, no «inner»: se sube hasta esta caja y solo pasa el toque de una caja hija.
    for (UIView* k = h; k && k != self; k = k.superview) if ([k isKindOfClass:W2NBox.class]) return h; return nil; }
- (void)scrollViewDidScroll:(UIScrollView*)s { if (!be || !be->engine || s != self.inner) return; char b[64]; snprintf(b, sizeof b, "%g,%g", s.contentOffset.x + s.adjustedContentInset.left, s.contentOffset.y + s.adjustedContentInset.top); be->engine->onAction(vid, Action::Scroll, b, 0); if (be) be->didFlush(); }
- (void)buildControl {
    if (kind == ViewKind::Table) { UITableView* t = (UITableView*)self.inner; if (!t) { t = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain]; t.dataSource = self; t.delegate = self; t.scrollEnabled = NO; t.rowHeight = 44; t.sectionHeaderTopPadding = 0; self.inner = t; [self addSubview:t]; } [t reloadData]; return; } plain = !ctl.native;
    if (kind == ViewKind::TextArea) { UITextView* t = (UITextView*)self.inner; if (!t) { t = [W2NArea new]; t.delegate = self; self.inner = t; [self addSubview:t]; } t.font = font(ctl.family, ctl.fontSize, ctl.weight, ctl.italic); t.textColor = color(ctl.color); t.editable = ctl.enabled && !ctl.readOnly; if (![t.text isEqualToString:str(ctl.text)]) t.text = str(ctl.text); t.backgroundColor = plain ? UIColor.clearColor : UIColor.secondarySystemBackgroundColor; t.layer.cornerRadius = plain ? 0 : 8; t.textContainerInset = plain ? UIEdgeInsetsZero : UIEdgeInsetsMake(8, 4, 8, 4); if (plain) t.textContainer.lineFragmentPadding = 0;
        ((W2NArea*)t).line = ctl.lineHeight;
        if (ctl.lineHeight > 0 && t.font) { NSMutableParagraphStyle* q = [NSMutableParagraphStyle new]; q.minimumLineHeight = q.maximumLineHeight = ctl.lineHeight; q.alignment = t.textAlignment; NSMutableDictionary* a = [NSMutableDictionary dictionaryWithObjectsAndKeys:t.font, NSFontAttributeName, q, NSParagraphStyleAttributeName, @((ctl.lineHeight - t.font.lineHeight) / 2), NSBaselineOffsetAttributeName, nil]; if (t.textColor) a[NSForegroundColorAttributeName] = t.textColor; t.typingAttributes = a; if (t.textStorage.length && !t.markedTextRange) [t.textStorage setAttributes:a range:NSMakeRange(0, t.textStorage.length)]; }
        // DIAGNÓSTICO TEMPORAL
        if (t.textStorage.length) [t.textStorage addAttribute:NSForegroundColorAttributeName value:UIColor.redColor range:NSMakeRange(0, t.textStorage.length)];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ NSLog(@"W2NDIAG frame=%@ box=%@ inset=%@ pad=%g offset=%@ css=%g,%g,%g,%g caret=%@", NSStringFromCGRect(t.frame), NSStringFromCGRect(self.frame), NSStringFromUIEdgeInsets(t.textContainerInset), t.textContainer.lineFragmentPadding, NSStringFromCGPoint(t.contentOffset), self->inset[0], self->inset[1], self->inset[2], self->inset[3], t.selectedTextRange ? NSStringFromCGRect([t caretRectForPosition:t.selectedTextRange.start]) : @"-"); });
        return; }
    if (kind == ViewKind::Progress) { bool ind = [self.inner isKindOfClass:UIActivityIndicatorView.class]; if (!self.inner || ind != ctl.indeterminate) { [self.inner removeFromSuperview]; self.inner = ctl.indeterminate ? [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium] : [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault]; [self addSubview:self.inner]; } if (ctl.indeterminate) [(UIActivityIndicatorView*)self.inner startAnimating]; else ((UIProgressView*)self.inner).progress = (ctl.value - ctl.min) / std::max(1e-6f, ctl.max - ctl.min); return; }
    if (!self.inner) { self.inner = IosBackend::makeControl(ctl, self); [self insertSubview:self.inner atIndex:0]; } IosBackend::configure(self.inner, ctl, self);
}
#define ACT(...) if (be && be->engine) be->engine->onAction(vid, __VA_ARGS__)
- (void)tapped:(id)s { if (kind == ViewKind::Button) { ACT(Action::Click, "", 0); } else if (kind == ViewKind::Checkbox || kind == ViewKind::Radio) { ACT(Action::Toggle, "", !ctl.checked); } }
- (void)switched:(UISwitch*)s { ACT(Action::Toggle, "", s.on); } - (void)slid:(UISlider*)s { double st = ctl.step > 0 ? ctl.step : 1e-9; ACT(Action::Slide, "", ctl.min + std::round((s.value - ctl.min) / st) * st); } - (void)slideEnd:(id)s { ACT(Action::Change, "", 0); }
- (void)edited:(UITextField*)f { ctl.text = str(f.text); ACT(Action::Input, ctl.text, 0); }
- (void)textFieldDidBeginEditing:(UITextField*)f { if (!quiet) { ACT(Action::Focus, "", 0); } } - (void)textFieldDidEndEditing:(UITextField*)f { if (!quiet) { ACT(Action::Change, "", 0); ACT(Action::Blur, "", 0); } } - (BOOL)textFieldShouldReturn:(UITextField*)f { if (be && be->engine->onKey("keydown", "Enter", 0)) return NO; ACT(Action::Submit, "", 0); return YES; } - (BOOL)textFieldShouldBeginEditing:(UITextField*)f { return !ctl.readOnly; }
- (void)textViewDidChangeSelection:(UITextView*)t { if (quiet || !be || !be->engine || (self.edits && !self.edits->log.empty()) || (kind == ViewKind::Text && !text.selectable)) return; NSRange r = t.selectedRange; be->engine->onSelect(vid, (int)r.location, (int)NSMaxRange(r)); }
- (void)textFieldDidChangeSelection:(UITextField*)f { if (quiet || !be || !be->engine || !f.selectedTextRange) return; be->engine->onSelect(vid, (int)[f offsetFromPosition:f.beginningOfDocument toPosition:f.selectedTextRange.start], (int)[f offsetFromPosition:f.beginningOfDocument toPosition:f.selectedTextRange.end]); }
- (void)textViewDidChange:(UITextView*)t { if (self.edits) { [self.edits flush]; return; } if (kind != ViewKind::TextArea) return; ctl.text = str(t.text); ACT(Action::Input, ctl.text, 0); } - (void)textViewDidBeginEditing:(UITextView*)t { if (!quiet) { ACT(Action::Focus, "", 0); } } - (void)textViewDidEndEditing:(UITextView*)t { if (!quiet) { if (!self.edits) { ACT(Action::Change, "", 0); } ACT(Action::Blur, "", 0); } }
// --- tabla: cada fila es una celda nativa con columnas de igual ancho
- (UIView*)rowWith:(const std::vector<std::string>&)c bold:(BOOL)b { UIStackView* s = [UIStackView new]; s.distribution = UIStackViewDistributionFillEqually; s.spacing = 12; for (auto& t : c) { UILabel* l = [UILabel new]; l.text = str(t); l.font = b ? [UIFont preferredFontForTextStyle:UIFontTextStyleHeadline] : [UIFont preferredFontForTextStyle:UIFontTextStyleBody]; [s addArrangedSubview:l]; } return s; }
- (NSInteger)tableView:(UITableView*)t numberOfRowsInSection:(NSInteger)s { return table.rows.size(); }
- (UITableViewCell*)tableView:(UITableView*)t cellForRowAtIndexPath:(NSIndexPath*)p { UITableViewCell* c = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil]; UIView* r = [self rowWith:table.rows[p.row] bold:NO]; r.frame = CGRectInset(c.contentView.bounds, 16, 0); r.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [c.contentView addSubview:r]; return c; }
- (CGFloat)tableView:(UITableView*)t heightForHeaderInSection:(NSInteger)s { return table.header.empty() ? 0 : 34; }
- (UIView*)tableView:(UITableView*)t viewForHeaderInSection:(NSInteger)s { if (table.header.empty()) return nil; UIView* v = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 100, 34)]; v.backgroundColor = UIColor.secondarySystemBackgroundColor; UIView* r = [self rowWith:table.header bold:YES]; r.frame = CGRectInset(v.bounds, 16, 0); r.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [v addSubview:r]; return v; }
- (void)tableView:(UITableView*)t didSelectRowAtIndexPath:(NSIndexPath*)p { [t deselectRowAtIndexPath:p animated:YES]; ACT(Action::TableRow, "", p.row); }
@end

// ================================================================ toques -> eventos de puntero. Solo observa: no cancela gestos ni desplazamiento.
@implementation W2NTouches
- (W2NBox*)boxAt:(CGPoint)p point:(CGPoint*)local { UIView* v = [self.view hitTest:p withEvent:nil]; for (; v; v = v.superview) if ([v isKindOfClass:W2NBox.class]) { *local = [self.view convertPoint:p toView:v]; return (W2NBox*)v; } return nil; }
- (bool)send:(const char*)t finger:(Finger&)f at:(CGPoint)p touch:(UITouch*)u event:(UIEvent*)e button:(int)button {
    if (!be || !be->engine) return false; W2NBox* v = f.box; if (v && !v->be) v = nil; CGPoint l = v ? [self.view convertPoint:p toView:v] : p; CGPoint o = be->page.frame.origin; PointerInfo i; i.id = f.id; i.kind = f.kind; i.clicks = f.clicks; UIKeyModifierFlags m = e.modifierFlags; i.mods = (m & UIKeyModifierShift ? 1 : 0) | (m & UIKeyModifierControl ? 2 : 0) | (m & UIKeyModifierAlternate ? 4 : 0) | (m & UIKeyModifierCommand ? 8 : 0); bool up = !strcmp(t, "up") || !strcmp(t, "cancel"); i.buttons = up ? 0 : button == 2 ? 2 : 1; i.pressure = up ? 0 : u && u.maximumPossibleForce > 0 ? u.force / u.maximumPossibleForce : .5f;
    bool r = be->engine->onPointer(t, v ? v->vid : 0, l.x, l.y, p.x - o.x, p.y - o.y, button, i); if (be && be->engine) be->engine->flush(); return r;
}
// La página se queda con el gesto: el desplazamiento nativo se detiene.
- (void)take:(Finger&)f { f.page = true; if (self.state == UIGestureRecognizerStatePossible) self.state = UIGestureRecognizerStateBegan; }
static bool scrolls(UIView* v, bool ver, CGFloat d) { for (; v; v = v.superview) { if ([v isKindOfClass:UISlider.class] || [v isKindOfClass:UISwitch.class]) return true; if (![v isKindOfClass:UIScrollView.class] || [v isKindOfClass:UITextView.class]) continue; UIScrollView* s = (UIScrollView*)v; if (!s.scrollEnabled) continue; UIEdgeInsets a = s.adjustedContentInset; CGFloat at = ver ? s.contentOffset.y : s.contentOffset.x, lo = ver ? -a.top : -a.left, hi = ver ? s.contentSize.height + a.bottom - s.bounds.size.height : s.contentSize.width + a.right - s.bounds.size.width; if (ver && s.alwaysBounceVertical && hi > lo + 1) return true; if (d > 0 ? at < hi - .5 : at > lo + .5) return true; } return false; }
- (void)touchesBegan:(NSSet<UITouch*>*)ts withEvent:(UIEvent*)e {
    for (UITouch* u in ts) {
        CGPoint p = [u locationInView:self.view], l; W2NBox* v = [self boxAt:p point:&l]; Finger f; f.box = v; f.start = p; f.id = 2 + serial % 64; f.serial = ++serial; f.kind = u.type == UITouchTypePencil ? 2 : u.type == UITouchTypeIndirectPointer ? 0 : 1; f.clicks = (int)std::max<NSUInteger>(1, u.tapCount); bool sec = e.buttonMask & UIEventButtonMaskSecondary; void* key = (__bridge void*)u; bool stop = [self send:"down" finger:f at:p touch:u event:e button:sec ? 2 : 0]; if (!be || !be->engine) return; f.touch = v && v->be ? be->engine->touchMode(v->vid) : 0; fingers[key] = f; if (f.kind == 0 || f.touch == 1 || stop) [self take:fingers[key]]; if (sec) [self send:"contextmenu" finger:f at:p touch:u event:e button:2];
        else if (f.kind == 1 && !(v && v.inner && [v.inner isKindOfClass:UIControl.class] && !v->plain)) { int n = f.serial; W2NTouches* __weak w = self; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ W2NTouches* s = w; if (!s) return; auto it = s->fingers.find(key); if (it == s->fingers.end() || it->second.serial != n || it->second.moved || it->second.gone) return; Finger c = it->second; if ([s send:"contextmenu" finger:c at:p touch:nil event:nil button:2]) { it = s->fingers.find(key); if (it != s->fingers.end()) it->second.clicks = 0; } }); }
    }
}
- (void)touchesMoved:(NSSet<UITouch*>*)ts withEvent:(UIEvent*)e {
    for (UITouch* u in ts) {
        auto it = fingers.find((__bridge void*)u); if (it == fingers.end() || it->second.gone) continue; Finger& f = it->second; CGPoint p = [u locationInView:self.view]; CGFloat dx = p.x - f.start.x, dy = p.y - f.start.y; bool far = hypot(dx, dy) > 10; if (!f.moved && !far && !f.page) continue; bool first = far && !f.moved; if (far) { f.moved = true; if (f.kind == 1) f.clicks = 0; }
        if ([self send:"move" finger:f at:p touch:u event:e button:0]) [self take:f]; else if (first && !f.page) { bool ver = fabs(dy) > fabs(dx), ok = f.touch == 0 || f.touch == (ver ? 2 : 3); if (ok && scrolls(f.box, ver, ver ? -dy : -dx)) { f.gone = true; [self send:"cancel" finger:f at:p touch:u event:e button:0]; } else [self take:f]; }
    }
}
- (void)finish:(NSSet<UITouch*>*)ts event:(UIEvent*)e type:(const char*)t {
    for (UITouch* u in ts) { auto it = fingers.find((__bridge void*)u); if (it == fingers.end()) continue; Finger f = it->second; fingers.erase(it); if (!f.gone) [self send:t finger:f at:[u locationInView:self.view] touch:u event:e button:0]; }
    if (fingers.empty()) self.state = self.state == UIGestureRecognizerStatePossible ? UIGestureRecognizerStateFailed : UIGestureRecognizerStateEnded;
}
- (void)touchesEnded:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self finish:t event:e type:"up"]; }
- (void)touchesCancelled:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self finish:t event:e type:"cancel"]; }
- (void)reset { [super reset]; fingers.clear(); }
// Mientras la página maneja el gesto, los reconocedores de desplazamiento no avanzan. Los controles siguen funcionando.
- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer*)g { return [g isKindOfClass:UIPanGestureRecognizer.class]; }
- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer*)g { return NO; }
- (BOOL)gestureRecognizer:(UIGestureRecognizer*)a shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer*)b { if ([b isKindOfClass:UIPanGestureRecognizer.class]) for (auto& f : fingers) if (f.second.page) return NO; return YES; }
@end
@implementation W2NProxy
- (void)tick:(CADisplayLink*)l { if (!be || !be->framePending) { l.paused = YES; return; } be->framePending = false; be->engine->onFrame(0); if (!be->framePending) l.paused = YES; }
- (void)woken { if (be) be->engine->onWake(); }
- (void)active:(NSNotification*)n { if (be && be->engine) be->engine->onVisibility([n.name isEqualToString:UIApplicationDidBecomeActiveNotification]); }
- (void)keyboard:(NSNotification*)n { if (!be) return; W2NHostView* h = be->host; CGRect k = [h convertRect:[n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil]; CGFloat o = std::max((CGFloat)0, CGRectGetMaxY(h.bounds) - k.origin.y - h.safeAreaInsets.bottom); W2NBox* r = (W2NBox*)be->page.subviews.firstObject; if ([r isKindOfClass:W2NBox.class]) { UIScrollView* s = (UIScrollView*)r.inner; s.contentInset = s.scrollIndicatorInsets = UIEdgeInsetsMake(0, 0, o, 0); } }
- (void)documentPicker:(UIDocumentPickerViewController*)c didPickDocumentsAtURLs:(NSArray<NSURL*>*)u { std::vector<std::string> v; for (NSURL* x in u) { [x startAccessingSecurityScopedResource]; v.push_back(str(x.path) + (saveName.empty() ? "" : "/" + saveName)); } if (be) be->engine->onDialog(token, v); }
- (void)colorPickerViewControllerDidSelectColor:(UIColorPickerViewController*)c { if (be && be->colorCb) be->colorCb(IosBackend::hexOf(c.selectedColor), false); }
- (void)colorPickerViewControllerDidFinish:(UIColorPickerViewController*)c { if (!be || !be->colorCb) return; auto f = std::move(be->colorCb); be->colorCb = nullptr; f(IosBackend::hexOf(c.selectedColor), true); }
- (void)hover:(UIHoverGestureRecognizer*)g { if (!be || !be->engine) return; W2NHostView* h = be->host; CGPoint p = [g locationInView:h], o = be->page.frame.origin, l = p; W2NBox* v = nil; for (UIView* k = [h hitTest:p withEvent:nil]; k; k = k.superview) if ([k isKindOfClass:W2NBox.class]) { v = (W2NBox*)k; l = [h convertPoint:p toView:k]; break; } bool out = g.state == UIGestureRecognizerStateEnded || g.state == UIGestureRecognizerStateCancelled; be->engine->onPointer(out ? "leave" : "move", v ? v->vid : 0, l.x, l.y, p.x - o.x, p.y - o.y, 0); }
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)c { if (be) be->engine->onDialog(token, {}); }
@end

// ================================================================ clases públicas
@implementation W2NHostView { std::unique_ptr<IosBackend> _be; CGSize _last; }
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) _packName = @"app"; return self; }
- (instancetype)initWithCoder:(NSCoder*)c { if ((self = [super initWithCoder:c])) _packName = @"app"; return self; }
- (void)start {
    AppConfig cfg; std::string err; NSString* p = [NSBundle.mainBundle pathForResource:self.packName ofType:@"w2n"]; if (!p || !openApp(str(p), "", cfg, err)) { NSLog(@"[w2n] no se pudo abrir %@.w2n: %s", self.packName, err.c_str()); return; }
    _be = std::make_unique<IosBackend>(); IosBackend* b = _be.get(); b->host = self; b->appId = cfg.manifest.id; b->proxy = [W2NProxy new]; b->proxy->be = b; b->page = [[UIView alloc] initWithFrame:self.bounds]; [self insertSubview:b->page atIndex:0]; b->fixedHost = [UIView new]; b->fixedHost.userInteractionEnabled = YES; [self insertSubview:b->fixedHost aboveSubview:b->page];
    W2NTouches* t = [[W2NTouches alloc] initWithTarget:nil action:nil]; t->be = b; t.delegate = t; t.cancelsTouchesInView = NO; t.delaysTouchesEnded = NO; [self addGestureRecognizer:t]; [self addGestureRecognizer:[[UIHoverGestureRecognizer alloc] initWithTarget:b->proxy action:@selector(hover:)]]; for (NSNotificationName q in @[UIApplicationDidBecomeActiveNotification, UIApplicationDidEnterBackgroundNotification]) [NSNotificationCenter.defaultCenter addObserver:b->proxy selector:@selector(active:) name:q object:nil]; [NSNotificationCenter.defaultCenter addObserver:b->proxy selector:@selector(keyboard:) name:UIKeyboardWillChangeFrameNotification object:nil];
    b->engine = std::make_unique<Engine>(*b, cfg.res, cfg.manifest); [self fit]; b->engine->load(self.page.length ? str(self.page) : cfg.page); b->engine->flush(); [self registerForTraitChanges:@[UITraitUserInterfaceStyle.class, UITraitPreferredContentSizeCategory.class, UITraitDisplayScale.class] withHandler:^(id<UITraitEnvironment> v, UITraitCollection*) { [(W2NHostView*)v refresh]; }];
}
- (void)fit { UIEdgeInsets s = self.safeAreaInsets; _be->page.frame = UIEdgeInsetsInsetRect(self.bounds, UIEdgeInsetsMake(0, s.left, 0, s.right)); _be->fixedHost.frame = UIEdgeInsetsInsetRect(self.bounds, s); for (W2NBox* v in _be->page.subviews) [v place]; }
- (void)refresh { if (!_be) return; [self fit]; _be->engine->onResize(); _be->engine->flush(); for (auto& v : _be->views) [v.second setNeedsDisplay]; }
- (void)layoutSubviews { [super layoutSubviews]; if (!self.window || self.bounds.size.width <= 0) return; if (!_be) { [self start]; _last = self.bounds.size; } else if (!CGSizeEqualToSize(_last, self.bounds.size)) { _last = self.bounds.size; [self refresh]; } }
- (void)safeAreaInsetsDidChange { [super safeAreaInsetsDidChange]; [self refresh]; }
- (UIView*)hitTest:(CGPoint)p withEvent:(UIEvent*)e { UIView* h = [super hitTest:p withEvent:e]; return _be && h == _be->fixedHost ? [_be->page hitTest:[self convertPoint:p toView:_be->page] withEvent:e] : h; }
- (UIView*)viewForElementId:(NSString*)i { if (!_be) return nil; _be->engine->flush(); std::string k = str(i); ViewId v = 0; Document::each(_be->engine->doc.root, [&](Node* n) { if (!v && !n->isText && n->attrOr("id") == k) v = _be->engine->viewId(n); }); auto it = _be->views.find(v); if (it == _be->views.end()) return nil; W2NBox* b = it->second; return b.inner ?: b; }
- (BOOL)evaluateJavaScript:(NSString*)s error:(NSString**)e { std::string o; bool ok = _be && _be->engine->eval(str(s), o); if (!ok && e) *e = str(o); return ok; }
- (void)dealloc { if (_be) { _be->proxy->be = nullptr; [_be->link invalidate]; [NSNotificationCenter.defaultCenter removeObserver:_be->proxy]; for (UIGestureRecognizer* g in self.gestureRecognizers) if ([g isKindOfClass:W2NTouches.class]) ((W2NTouches*)g)->be = nullptr; _be->engine.reset(); for (auto& v : _be->views) v.second->be = nullptr; } }
@end
@implementation W2NElementView
- (UIView*)nativeView { for (UIView* v = self.superview; v; v = v.superview) if ([v isKindOfClass:W2NHostView.class]) return [(W2NHostView*)v viewForElementId:self.elementId]; return nil; }
@end
@implementation W2NViewController
- (void)viewDidLoad { [super viewDidLoad]; self.view.backgroundColor = UIColor.systemBackgroundColor; W2NHostView* h = [[W2NHostView alloc] initWithFrame:self.view.bounds]; h.page = self.page; h.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight; [self.view addSubview:h]; }
@end
@interface W2NAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow* window;
@end
@implementation W2NAppDelegate
- (BOOL)application:(UIApplication*)a didFinishLaunchingWithOptions:(NSDictionary*)o { self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds]; self.window.rootViewController = [W2NViewController new]; [self.window makeKeyAndVisible]; return YES; }
@end
int w2n::runNativeApp(AppConfig) { @autoreleasepool { return UIApplicationMain(0, nullptr, nil, NSStringFromClass(W2NAppDelegate.class)); } }  // el .w2n sale del bundle
