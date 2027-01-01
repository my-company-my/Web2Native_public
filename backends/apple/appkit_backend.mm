// Web2Native — backend de macOS (AppKit).
#import "apple_common.h"
#include <unordered_map>
#ifdef W2N_GNUSTEP
#include "../../core/headless.h"
#else
#import "apple_surface.h"
#import "apple_fx.h"
#import "apple_sys.h"
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#endif
#ifndef W2N_GNUSTEP  // nombres actuales de las constantes; GNUstep conserva los antiguos
#define NSTitledWindowMask NSWindowStyleMaskTitled
#define NSClosableWindowMask NSWindowStyleMaskClosable
#define NSMiniaturizableWindowMask NSWindowStyleMaskMiniaturizable
#define NSResizableWindowMask NSWindowStyleMaskResizable
#define NSShiftKeyMask NSEventModifierFlagShift
#define NSControlKeyMask NSEventModifierFlagControl
#define NSAlternateKeyMask NSEventModifierFlagOption
#define NSCommandKeyMask NSEventModifierFlagCommand
#define NSKeyDown NSEventTypeKeyDown
#define NSKeyUp NSEventTypeKeyUp
#define NSLeftMouseUp NSEventTypeLeftMouseUp
#define NSLeftMouseDown NSEventTypeLeftMouseDown
#define NSScrollWheel NSEventTypeScrollWheel
#define NSOnState NSControlStateValueOn
#define NSOffState NSControlStateValueOff
#define NSMomentaryPushInButton NSButtonTypeMomentaryPushIn
#define NSRadioButton NSButtonTypeRadio
#define NSSwitchButton NSButtonTypeSwitch
#define NSRoundedBezelStyle NSBezelStylePush
#define NSCenterTextAlignment NSTextAlignmentCenter
#define NSRightTextAlignment NSTextAlignmentRight
#define NSLeftTextAlignment NSTextAlignmentLeft
#define NSProgressIndicatorBarStyle NSProgressIndicatorStyleBar
#define NSStringPboardType NSPasteboardTypeString
#define NSPNGFileType NSBitmapImageFileTypePNG
#endif
using namespace w2n; using namespace w2n::apple;
class MacBackend;

@interface W2NFlipView : NSView @end                    // contenedor con el origen arriba a la izquierda
@interface W2NScrollView : NSScrollView @end             // barras que no ocupan espacio, también con ratón
@interface W2NRootView : W2NFlipView { @public MacBackend* be; NSTrackingArea* area; } @end
@interface W2NShadowView : W2NFlipView { @public ViewStyle style; CGFloat margin; } @end
@interface W2NView : W2NFlipView <NSTextFieldDelegate, NSTextViewDelegate, NSTableViewDataSource, NSTableViewDelegate> {
@public
    MacBackend* be; ViewId vid; ViewKind kind; ViewStyle style; ControlState ctl; TableData table; TextContent text; w2n::Rect frameIn; float inset[4]; bool plain, quiet, mirrored; NSImage* image; ObjectFit fit;
    NSView* inner; W2NFlipView* clip; W2NShadowView* shadowView; NSArray* kids; W2NEdits* edits; NSTextStorage* storage;  // NSTextView no retiene su NSTextStorage
}
@property(nonatomic, strong) NSView* inner;             // control, texto o scroll nativo
@property(nonatomic, strong) W2NFlipView* clip;         // recorta a los hijos con overflow distinto de visible
@property(nonatomic, strong) W2NShadowView* shadowView;
@property(nonatomic, strong) NSArray* kids;
- (void)place; - (void)rehost; - (void)buildControl;
@end
/** Envuelve a una vista con reflejo o sesgo. AppKit reescribe layer.transform de sus vistas, pero no layer.sublayerTransform. */
@interface W2NStage : W2NFlipView @end
static NSView* outer(NSView* v) { NSView* s = [v superview]; return [s isKindOfClass:[W2NStage class]] ? s : v; }  // vista que ocupa el lugar de v entre sus hermanas
static NSPoint toLocal(NSView* v, NSPoint window);        // punto de la ventana en las coordenadas de v, con reflejos y sesgos
@interface W2NCanvas : NSView { @public std::shared_ptr<Surface2D> surface; bool pixelated; } @end  // lienzo 2D, SVG, fondos o WebGL
@interface W2NTextView : NSTextView { @public W2N_WEAK W2NView* owner; } @end
@interface W2NButton : NSButton @end                    // botón con aspecto propio: informa :active
@interface W2NField : NSTextField @end
@interface W2NSecureField : NSSecureTextField @end
@interface W2NSearch : NSSearchField @end
@interface W2NEditor : NSTextView { @public W2N_WEAK W2NView* owner; } @end
@interface W2NWindow : NSWindow { @public MacBackend* be; } @end
@interface W2NController : NSObject <NSWindowDelegate> { @public MacBackend* be; }
- (void)timer:(NSTimer*)t; - (void)tick:(id)s; - (void)woken:(id)s; - (void)menu:(NSMenuItem*)i; - (void)die:(id)s; - (void)picked:(NSColorPanel*)p; - (void)pickEnd:(NSNotification*)n;
@end

static NSMutableArray* gControllers; static AppConfig gApp;
static void openWindow(const std::string& page, const std::string& title, float w, float h);

// ================================================================ backend
class MacBackend : public Backend {
public:
    W2NWindow* window; W2NRootView* root; W2NController* ctl; std::unordered_map<ViewId, W2NView*> views; std::unique_ptr<Engine> engine; bool framePending = false; id link; std::string appId; std::vector<MenuItem> menuItems;
    W2NView* at(ViewId i) { return views.at(i); }
    Env environment() override {
        Env e = platformEnv(Platform::MacOS); NSSize s = [[window contentView] bounds].size; e.width = s.width; e.height = s.height; e.systemFontSize = [NSFont systemFontSize];
#ifndef W2N_GNUSTEP
        e.scale = window.backingScaleFactor; e.dark = [[window.effectiveAppearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqualToString:NSAppearanceNameDarkAqua]; e.reducedMotion = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
#endif
        return e;
    }
    void createView(ViewId i, ViewKind k) override {
        W2NView* v = [[W2NView alloc] initWithFrame:NSZeroRect]; v->be = this; v->vid = i; v->kind = k; views[i] = v; if (k == ViewKind::TextArea || k == ViewKind::TextField) [[NSNotificationCenter defaultCenter] addObserver:v selector:@selector(selected:) name:NSTextViewDidChangeSelectionNotification object:nil];
        if (k == ViewKind::Scroll) {
            NSScrollView* s = [[W2NScrollView alloc] initWithFrame:NSZeroRect]; [s setDrawsBackground:NO]; [s setBorderType:NSNoBorder]; [s setAutohidesScrollers:YES]; [s setDocumentView:[[W2NFlipView alloc] initWithFrame:NSZeroRect]]; v.inner = s; [v addSubview:s]; [[s contentView] setPostsBoundsChangedNotifications:YES]; [[NSNotificationCenter defaultCenter] addObserver:v selector:@selector(scrolled:) name:NSViewBoundsDidChangeNotification object:[s contentView]];
#ifndef W2N_GNUSTEP
            s.scrollerStyle = NSScrollerStyleOverlay; s.automaticallyAdjustsContentInsets = NO;
#endif
        } else if (k == ViewKind::Text || k == ViewKind::Editor) {
            NSTextStorage* ts = W2N_KEEP([[NSTextStorage alloc] init]); NSLayoutManager* lm = newLayoutManager(); NSTextContainer* tc = [[NSTextContainer alloc] initWithContainerSize:NSMakeSize(10, 1e7)]; [tc setLineFragmentPadding:0]; [lm addTextContainer:tc]; [ts addLayoutManager:lm]; v->storage = ts; W2NTextView* t = [[W2NTextView alloc] initWithFrame:NSZeroRect textContainer:tc]; t->owner = v; [t setEditable:NO]; [t setDrawsBackground:NO]; [t setTextContainerInset:NSZeroSize]; [t setVerticallyResizable:NO]; [t setHorizontallyResizable:NO]; [tc setWidthTracksTextView:NO]; [tc setHeightTracksTextView:NO]; v.inner = t; [v addSubview:t]; [[NSNotificationCenter defaultCenter] addObserver:v selector:@selector(selected:) name:NSTextViewDidChangeSelectionNotification object:t];
            if (k == ViewKind::Editor) { [t setEditable:YES]; [t setRichText:YES]; [t setImportsGraphics:NO]; [t setAllowsUndo:YES]; [t setDelegate:v]; W2NEdits* d = W2N_KEEP([[W2NEdits alloc] init]); d->view = t; MacBackend* me = this; ViewId id = i; d->send = [me, id](const W2NEdit& e) { if (me->engine && me->views.count(id)) me->engine->onEdit(id, e.start, e.removed, e.text); }; [ts setDelegate:d]; v->edits = d; }
        } else if (k == ViewKind::Video) { v->plain = true; v.inner = [[W2NFlipView alloc] initWithFrame:NSZeroRect]; [v addSubview:v.inner]; } else if (k == ViewKind::Canvas) { v->plain = true; v.inner = [[W2NCanvas alloc] initWithFrame:NSZeroRect]; [v addSubview:v.inner]; }
    }
#ifdef W2N_GNUSTEP
    std::shared_ptr<Surface2D> createSurface(int w, int h) override { return cairoSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return cairoDecode(b); } std::unique_ptr<GlContext> createGl() override { return eglContext(); }
#else
    std::shared_ptr<Surface2D> createSurface(int w, int h) override { return makeSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return decodeSurface(b); } bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) override { return apple::decodeAudio(p, n, o); }
    std::unique_ptr<GlContext> createGl() override { return makeGl([this](ViewId i) -> CALayer* { auto it = views.find(i); if (it == views.end() || it->second->kind != ViewKind::Canvas) return nil; return it->second.inner.layer; }); }
#endif
#ifndef W2N_GNUSTEP
    SysTable sys; bool system(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r) override {
        if (!sys.host.media) { sys.host.media = [this](uint32_t v) -> ::id { auto it = views.find(v); return it != views.end() && it->second->kind == ViewKind::Video ? it->second.inner : nil; }; sys.host.parent = [this]() -> ::id { return window; }; } return sys.run(id, op, json, std::move(data), r);
    }
    std::shared_ptr<Surface2D> mediaFrame(uint32_t id) override { return sys.frame(id); }
#endif
    void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { W2NCanvas* c = (W2NCanvas*)at(i).inner; c->surface = s;
#ifndef W2N_GNUSTEP
        CGImageRef g = s ? surfaceImage(*s) : nullptr; [CATransaction begin]; [CATransaction setDisableActions:YES]; c.layer.contents = (__bridge id)g; [CATransaction commit]; if (g) CGImageRelease(g);
#else
        [c setNeedsDisplay:YES];
#endif
    }
    std::function<void(std::string, bool)> colorCb;
    void pickColor(ViewId, const std::string& hex, std::function<void(std::string, bool)> cb) override {
        NSColorPanel* p = [NSColorPanel sharedColorPanel]; if (colorCb) { colorCb = nullptr; } unsigned v = (unsigned)strtoul(hex.c_str() + (hex[0] == '#'), nullptr, 16); [p setTarget:nil]; [p setShowsAlpha:NO]; [p setColor:[NSColor colorWithCalibratedRed:(v >> 16 & 255) / 255. green:(v >> 8 & 255) / 255. blue:(v & 255) / 255. alpha:1]]; colorCb = std::move(cb); [p setTarget:ctl]; [p setAction:@selector(picked:)]; [[NSNotificationCenter defaultCenter] removeObserver:ctl name:NSWindowWillCloseNotification object:p]; [[NSNotificationCenter defaultCenter] addObserver:ctl selector:@selector(pickEnd:) name:NSWindowWillCloseNotification object:p]; [p makeKeyAndOrderFront:nil];
    }
    static std::string hexOf(NSColor* c) { Color k = resolveColor(c); char b[8]; snprintf(b, sizeof b, "#%02x%02x%02x", k.r, k.g, k.b); return b; }
    void destroyView(ViewId i) override { auto it = views.find(i); if (it == views.end()) return; W2NView* v = it->second; [[NSNotificationCenter defaultCenter] removeObserver:v]; v->be = nullptr; [outer(v) removeFromSuperview]; views.erase(it); }
    void setChildren(ViewId i, const std::vector<ViewId>& k) override { NSMutableArray* a = [NSMutableArray array]; for (auto c : k) [a addObject:at(c)]; if (!i) { NSMutableArray* o = [NSMutableArray array]; for (NSView* s in a) [o addObject:outer(s)]; a = o; for (NSView* s in [[root subviews] copy]) if (![a containsObject:s]) [s removeFromSuperview]; for (NSView* s in a) [root addSubview:s]; return; } W2NView* v = at(i); v.kids = a; [v rehost]; }
    void setFrame(ViewId i, w2n::Rect f, const float in[4]) override { W2NView* v = at(i); v->frameIn = f; std::copy(in, in + 4, v->inset); [v place]; }
    void setStyle(ViewId i, const ViewStyle& s) override {
        W2NView* v = at(i); bool clip = v->style.clip != s.clip; v->style = s; v->fit = s.fit; if (v->kind == ViewKind::Canvas) { ((W2NCanvas*)v.inner)->pixelated = s.pixelated; [v.inner setNeedsDisplay:YES]; } [v setAlphaValue:s.opacity]; [v setHidden:!s.visible]; if (clip) [v rehost]; bool sh = false; for (auto& h : s.shadow) sh |= !h.inset;
        if (sh && !v.shadowView) { v.shadowView = [[W2NShadowView alloc] initWithFrame:NSZeroRect]; [v addSubview:v.shadowView positioned:NSWindowBelow relativeTo:nil]; } else if (!sh && v.shadowView) { [v.shadowView removeFromSuperview]; v.shadowView = nil; }
        if (v->kind == ViewKind::Scroll) { NSScrollView* q = (NSScrollView*)v.inner; [q setHasVerticalScroller:s.scrollY]; [q setHasHorizontalScroller:s.scrollX];
#ifndef W2N_GNUSTEP
            q.scrollerStyle = NSScrollerStyleOverlay;
#endif
        }
#ifndef W2N_GNUSTEP
        if (v->kind == ViewKind::Canvas) v.inner.layer.magnificationFilter = s.pixelated ? kCAFilterNearest : kCAFilterLinear;
        if (s.clipPoly.size() >= 6) { v.wantsLayer = YES; CAShapeLayer* m = [CAShapeLayer layer]; CGMutablePathRef p = CGPathCreateMutable(); CGPathMoveToPoint(p, nullptr, s.clipPoly[0], s.clipPoly[1]); for (size_t k = 2; k + 1 < s.clipPoly.size(); k += 2) CGPathAddLineToPoint(p, nullptr, s.clipPoly[k], s.clipPoly[k + 1]); CGPathCloseSubpath(p); m.path = p; CGPathRelease(p); v.layer.mask = m; } else if (v.layer.mask) v.layer.mask = nil;
        if (!s.label.empty()) v.accessibilityLabel = str(s.label); if (s.role == "heading") { v.accessibilityElement = NO; } if (v.inner && v->kind != ViewKind::Scroll && !s.label.empty()) v.inner.accessibilityLabel = str(s.label);
#endif
#ifndef W2N_GNUSTEP
        applyEffects(v, s);
#endif
        [v place]; [v setNeedsDisplay:YES]; [v.shadowView setNeedsDisplay:YES];
    }
    void setText(ViewId i, const TextContent& t) override { W2NView* v = at(i); v->text = t; W2NTextView* tv = (W2NTextView*)v.inner; v->quiet = true; if (v->edits) { [tv setTextContainerInset:NSMakeSize(0, t.paras.empty() ? 0 : t.paras[0].before)]; [v->edits put:t]; } else { [tv setSelectable:t.selectable]; [[tv textStorage] setAttributedString:attributed(t)]; } v->quiet = false;
#ifndef W2N_GNUSTEP
        NSMutableDictionary* sel = [NSMutableDictionary dictionaryWithObject:t.selBack.transparent() ? NSColor.selectedTextBackgroundColor : color(t.selBack) forKey:NSBackgroundColorAttributeName]; if (!t.selText.transparent()) sel[NSForegroundColorAttributeName] = color(t.selText); tv.selectedTextAttributes = sel;
        tv.linkTextAttributes = @{}; tv.textContainer.maximumNumberOfLines = t.ellipsis && !t.wrap ? 1 : 0; tv.textContainer.lineBreakMode = t.ellipsis && !t.wrap ? NSLineBreakByTruncatingTail : NSLineBreakByWordWrapping;
#endif
        [v place]; [tv setNeedsDisplay:YES]; }
    void setControl(ViewId i, const ControlState& c) override { W2NView* v = at(i); v->ctl = c; [v buildControl]; [v place]; }
    void setImage(ViewId i, const std::string&, const Blob& b) override { W2NView* v = at(i); v->image = W2N_KEEP(image(b)); [v setNeedsDisplay:YES]; }
    void setTable(ViewId i, const TableData& t) override { W2NView* v = at(i); v->table = t; [v buildControl]; [v place]; }
    void setContentSize(ViewId i, float w, float h) override { NSView* d = [(NSScrollView*)at(i).inner documentView]; [d setFrameSize:NSMakeSize(w, h)]; }
    void scrollTo(ViewId i, float x, float y, bool anim) override { NSScrollView* s = (NSScrollView*)at(i).inner; NSSize d = [[s documentView] frame].size, c = [s contentSize]; NSPoint p = NSMakePoint(std::max(0., std::min((double)x, (double)(d.width - c.width))), std::max(0., std::min((double)y, (double)(d.height - c.height))));
#ifndef W2N_GNUSTEP
        if (anim) { [NSAnimationContext runAnimationGroup:^(NSAnimationContext* k) { k.duration = .3; [s.contentView.animator setBoundsOrigin:p]; } completionHandler:^{ [s reflectScrolledClipView:s.contentView]; }]; return; }
#endif
        [[s contentView] scrollToPoint:p]; [s reflectScrolledClipView:[s contentView]]; }
    void focus(ViewId i, bool on) override { W2NView* v = at(i); NSView* t = v.inner ? v.inner : v; if (v->kind == ViewKind::TextArea) t = [(NSScrollView*)v.inner documentView]; v->quiet = true; if (on) [window makeFirstResponder:t]; else [window makeFirstResponder:nil]; v->quiet = false; }
    static NSTextView* textOf(W2NView* v) { if (v->kind == ViewKind::TextArea) return (NSTextView*)[(NSScrollView*)v.inner documentView]; if (v->kind == ViewKind::TextField) return (NSTextView*)[(NSTextField*)v.inner currentEditor]; return v->kind == ViewKind::Text || v->kind == ViewKind::Editor ? (NSTextView*)v.inner : nil; }
    void setSelection(ViewId i, int a, int b) override { W2NView* v = at(i); NSTextView* t = textOf(v); if (!t) return; v->quiet = true; w2nSelect(t, a, b); v->quiet = false; }

    TextMetrics measureText(const TextContent& t, float w) override { return measure(t, w); }
    int hitText(ViewId i, float x, float y) override { W2NView* v = at(i); NSTextView* t = (NSTextView*)v.inner; return runAt([t layoutManager], [t textContainer], [t textStorage], NSMakePoint(x, y)); }
    static NSControl* makeControl(const ControlState& c); static void configure(NSControl* k, const ControlState& c, id target);
    ControlSize measureControl(const ControlState& c) override {
        NSFont* f = font(c.family, c.fontSize, c.weight, c.italic); CGFloat lh = ceil([f ascender] - [f descender]);
        if (c.kind == ViewKind::TextArea) { CGFloat p = c.native ? 4 : 0; return {(float)(c.cols * c.fontSize * .55 + 2 * p + 4), (float)(lh * c.rows + 2 * p), (float)([f ascender] + p)}; } if (c.kind == ViewKind::Progress) return {160, 6, 6};
        NSControl* k = makeControl(c); configure(k, c, nil); NSSize s = [[k cell] cellSize]; float base = 0;
#ifndef W2N_GNUSTEP
        NSSize q = k.intrinsicContentSize; if (q.width > 0) s.width = q.width; if (q.height > 0) s.height = q.height; base = s.height - k.baselineOffsetFromBottom;
#else
        base = (s.height - lh) / 2 + [f ascender];
#endif
        if (c.kind == ViewKind::TextField) { s.width = c.cols * c.fontSize * .55 + 12; if (!c.native) s.height = lh; } if (c.kind == ViewKind::Slider) s.width = 130; if (c.kind == ViewKind::Checkbox || c.kind == ViewKind::Radio) { s.width = std::min(s.width, (CGFloat)18); base = s.height * .8; } return {(float)ceil(s.width), (float)ceil(s.height), base};
    }
    ControlSize measureTable(const TableData& t, float w) override { NSScrollView* s = buildTable(t, nil); NSTableView* tv = [s documentView]; [tv tile]; CGFloat h = t.rows.empty() ? 0 : NSMaxY([tv rectOfRow:t.rows.size() - 1]); if ([tv headerView]) h += [[tv headerView] frame].size.height; return {std::isfinite(w) ? w : 300, (float)ceil(h + 2), 0}; }
    static NSScrollView* buildTable(const TableData& t, W2NView* src);
    bool imageSize(const std::string&, const Blob& b, float& w, float& h) override { NSImage* i = image(b); if (!i) return false; NSSize s = [i size]; NSImageRep* r = [[i representations] count] ? [[i representations] objectAtIndex:0] : nil; if (r && [r pixelsWide] > 0) s = NSMakeSize([r pixelsWide], [r pixelsHigh]); w = s.width; h = s.height; return w > 0 && h > 0; }  // como en la web: 1 píxel de imagen = 1 px de CSS
    Color resolve(SysColor c) override {
#ifndef W2N_GNUSTEP
        __block Color r; [window.effectiveAppearance performAsCurrentDrawingAppearance:^{ r = resolveColor(systemColor(c)); }];
        return r;
#else
        return resolveColor(systemColor(c));
#endif
    }
    void registerFont(const FontFaceInfo& f, const Blob& b) override { apple::registerFont(f, [NSData dataWithBytes:b.data length:b.size]); }

    void requestFrame() override { if (framePending) return; framePending = true;
#ifndef W2N_GNUSTEP
        if (!link) { link = [root displayLinkWithTarget:ctl selector:@selector(tick:)]; [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes]; } ((CADisplayLink*)link).paused = NO; if (!window.visible) [ctl performSelector:@selector(tick:) withObject:nil afterDelay:0];
#else
        [ctl performSelector:@selector(tick:) withObject:nil afterDelay:1 / 60.];
#endif
    }
    void setTimer(uint32_t id, double ms) override { NSTimer* t = [NSTimer timerWithTimeInterval:std::max(0., ms / 1000) target:ctl selector:@selector(timer:) userInfo:[NSNumber numberWithUnsignedInt:id] repeats:NO]; 
#ifdef W2N_GNUSTEP
        [[NSRunLoop currentRunLoop] addTimer:t forMode:NSDefaultRunLoopMode]; [[NSRunLoop currentRunLoop] addTimer:t forMode:NSEventTrackingRunLoopMode];  // GNUstep no agrupa los modos comunes
#else
        [[NSRunLoop mainRunLoop] addTimer:t forMode:NSRunLoopCommonModes];
#endif
    }
    void wake() override { [ctl performSelectorOnMainThread:@selector(woken:) withObject:nil waitUntilDone:NO]; }

    void setTitle(const std::string& t) override { [window setTitle:str(t)]; }
    void windowCommand(const std::string& c, float a, float b) override { if (c == "close") [window performSelector:@selector(performClose:) withObject:nil afterDelay:0]; else if (c == "minimize") [window miniaturize:nil]; else if (c == "maximize") [window zoom:nil]; else if (c == "resize" && a > 0 && b > 0) [window setContentSize:NSMakeSize(a, b)];
#ifndef W2N_GNUSTEP
        else if (c == "fullscreen") [window toggleFullScreen:nil];
#endif
    }
    void setMenu(const std::vector<MenuItem>& m) override;
    int alert(const std::string& kind, const std::string& msg, std::string& input) override {
        NSAlert* a = [[NSAlert alloc] init]; [a setMessageText:[window title]]; [a setInformativeText:str(msg)]; [a addButtonWithTitle:@"Aceptar"]; if (kind != "alert") [a addButtonWithTitle:@"Cancelar"]; NSTextField* f = nil;
#ifndef W2N_GNUSTEP
        if (kind == "prompt") { f = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)]; f.stringValue = str(input); a.accessoryView = f; a.window.initialFirstResponder = f; }
#endif
        bool ok = [a runModal] == NSAlertFirstButtonReturn; if (ok && f) input = str([f stringValue]); return ok;
    }
    void fileDialog(const DialogRequest& r) override {
        NSSavePanel* p = r.kind == DialogRequest::Save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel]; if (!r.title.empty()) [p setTitle:str(r.title)]; if (r.kind != DialogRequest::Save) { NSOpenPanel* o = (NSOpenPanel*)p; [o setCanChooseFiles:r.kind == DialogRequest::Open]; [o setCanChooseDirectories:r.kind == DialogRequest::Folder]; [o setAllowsMultipleSelection:r.multiple]; }
#ifndef W2N_GNUSTEP
        if (!r.name.empty()) p.nameFieldStringValue = str(r.name); if (!r.extensions.empty()) { NSMutableArray* t = [NSMutableArray array]; for (auto& e : r.extensions) if (UTType* u = [UTType typeWithFilenameExtension:str(e)]) [t addObject:u]; p.allowedContentTypes = t; } uint32_t token = r.token; bool save = r.kind == DialogRequest::Save; W2N_WEAK W2NController* c = ctl;
        [p beginSheetModalForWindow:window completionHandler:^(NSModalResponse m) { std::vector<std::string> v; if (m == NSModalResponseOK) { if (save) v.push_back(str(p.URL.path)); else for (NSURL* u in ((NSOpenPanel*)p).URLs) v.push_back(str(u.path)); } W2NController* k = c; if (k && k->be) k->be->engine->onDialog(token, v); }];
#else
        std::vector<std::string> v; if ([p runModal] == NSOKButton) v.push_back(str([p filename])); engine->onDialog(r.token, v);
#endif
    }
    void notify(const std::string& t, const std::string& b) override {
#ifndef W2N_GNUSTEP
        if (![NSBundle.mainBundle.bundlePath hasSuffix:@".app"]) { log("warn", "las notificaciones necesitan una app empaquetada (w2n package). Aviso: " + t + " — " + b); return; } NSString *ti = str(t), *bo = str(b); auto* c = UNUserNotificationCenter.currentNotificationCenter; [c requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound completionHandler:^(BOOL ok, NSError*) { if (!ok) return; UNMutableNotificationContent* n = [UNMutableNotificationContent new]; n.title = ti; n.body = bo; [c addNotificationRequest:[UNNotificationRequest requestWithIdentifier:NSUUID.UUID.UUIDString content:n trigger:nil] withCompletionHandler:nil]; }];
#else
        log("info", "notificación: " + t + " — " + b);
#endif
    }
    std::string clipboardGet() override { return str([[NSPasteboard generalPasteboard] stringForType:NSStringPboardType]); }
    void clipboardSet(const std::string& s) override { NSPasteboard* p = [NSPasteboard generalPasteboard]; [p declareTypes:[NSArray arrayWithObject:NSStringPboardType] owner:nil]; [p setString:str(s) forType:NSStringPboardType]; }
    void openUrl(const std::string& u) override { [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:str(u)]]; }
    void openWindow(const std::string& p, const std::string& t, float w, float h) override { ::openWindow(p, t, w, h); }
    std::string dataDir() override { return apple::dataDir(appId); }
    void log(const std::string& l, const std::string& m) override { fprintf(l == "error" || l == "warn" ? stderr : stdout, "%s: %s\n", l.c_str(), m.c_str()); fflush(stdout); }

    // Envía un evento de puntero a la vista que está debajo.
    static int mods(NSEvent* e) { NSUInteger m = [e modifierFlags]; return (m & NSShiftKeyMask ? 1 : 0) | (m & NSControlKeyMask ? 2 : 0) | (m & NSAlternateKeyMask ? 4 : 0) | (m & NSCommandKeyMask ? 8 : 0); }
    int held = 0;  // botones pulsados, con los valores de MouseEvent.buttons
    bool pointer(const char* type, NSEvent* e, int button = 0) {
        if (!engine) return false; int bit = button == 2 ? 2 : button == 1 ? 4 : 1; if (!strcmp(type, "down")) held |= bit; if (!strcmp(type, "up")) held &= ~bit; PointerInfo pi; pi.buttons = held; pi.mods = mods(e); pi.pressure = held ? .5f : 0; bool click = !strcmp(type, "down") || !strcmp(type, "up"); pi.clicks = click ? std::max(1, (int)[e clickCount]) : 1; NSPoint w = [e locationInWindow]; NSView* h = [root hitTest:[[root superview] convertPoint:w fromView:nil]]; W2NView* v = nil; for (NSView* k = h; k; k = [k superview]) if ([k isKindOfClass:[W2NView class]]) { v = (W2NView*)k; break; } NSPoint r = [root convertPoint:w fromView:nil], p = r; if (v) p = toLocal(v, w); W2NView* keep = v; (void)keep; bool res = engine->onPointer(type, v ? v->vid : 0, p.x, p.y, r.x, r.y, button, pi); if (engine) engine->flush();
        if (!strcmp(type, "move") && v && v->be) { Cursor c = v->style.cursor; bool sel = false; if (v->kind == ViewKind::Text) { int i = hitText(v->vid, p.x, p.y); if (i >= 0 && i < (int)v->text.runs.size()) c = v->text.runs[i].cursor; sel = i >= 0 && v->text.selectable; } setCursor(c, sel || v->kind == ViewKind::TextField || v->kind == ViewKind::TextArea || v->kind == ViewKind::Editor); } return res;
    }
    bool wheel(NSEvent* e) {
        if (!engine) return false; NSPoint w = [e locationInWindow]; NSView* h = [root hitTest:[[root superview] convertPoint:w fromView:nil]]; W2NView* v = nil; for (NSView* k = h; k; k = [k superview]) if ([k isKindOfClass:[W2NView class]]) { v = (W2NView*)k; break; } NSPoint r = [root convertPoint:w fromView:nil], p = v ? toLocal(v, w) : r; double dx = -[e deltaX] * 16, dy = -[e deltaY] * 16;
#ifndef W2N_GNUSTEP
        if (e.hasPreciseScrollingDeltas) { dx = -e.scrollingDeltaX; dy = -e.scrollingDeltaY; }
#endif
        return engine->onWheel(v ? v->vid : 0, p.x, p.y, r.x, r.y, dx, dy, mods(e));
    }
    static void setCursor(Cursor c, bool text) {
        NSCursor* k = [NSCursor arrowCursor]; switch (c) { case Cursor::Pointer: k = [NSCursor pointingHandCursor]; break; case Cursor::Text: k = [NSCursor IBeamCursor]; break; case Cursor::Auto: case Cursor::Default: if (text) k = [NSCursor IBeamCursor]; break; case Cursor::NotAllowed: k = [NSCursor operationNotAllowedCursor]; break; case Cursor::Crosshair: k = [NSCursor crosshairCursor]; break; case Cursor::Grab: case Cursor::Move: k = [NSCursor openHandCursor]; break; case Cursor::ColResize: k = [NSCursor resizeLeftRightCursor]; break; case Cursor::RowResize: k = [NSCursor resizeUpDownCursor]; break; default: break; } [k set];
    }
    static std::string keyName(NSEvent* e) {
        NSString* s = [e charactersIgnoringModifiers]; if (![s length]) return ""; unichar c = [s characterAtIndex:0]; switch (c) { case 0x0D: case 0x03: return "Enter"; case 0x1B: return "Escape"; case 0x09: case 0x19: return "Tab"; case 0x7F: case 0x08: return "Backspace"; case NSDeleteFunctionKey: return "Delete"; case NSUpArrowFunctionKey: return "ArrowUp"; case NSDownArrowFunctionKey: return "ArrowDown"; case NSLeftArrowFunctionKey: return "ArrowLeft"; case NSRightArrowFunctionKey: return "ArrowRight"; case NSHomeFunctionKey: return "Home"; case NSEndFunctionKey: return "End"; case NSPageUpFunctionKey: return "PageUp"; case NSPageDownFunctionKey: return "PageDown"; }
        if (c >= NSF1FunctionKey && c <= NSF1FunctionKey + 19) return "F" + std::to_string(c - NSF1FunctionKey + 1); NSString* t = [e characters]; return str([t length] ? t : s);
    }
    bool key(const char* type, NSEvent* e) { return engine && engine->onKey(type, keyName(e), mods(e)); }
};

// ================================================================ controles
NSControl* MacBackend::makeControl(const ControlState& c) {
    NSRect z = NSMakeRect(0, 0, 100, 24);
    switch (c.kind) {
        case ViewKind::TextField: return c.type == "password" ? [[W2NSecureField alloc] initWithFrame:z] : c.type == "search" && c.native ? (NSControl*)[[W2NSearch alloc] initWithFrame:z] : [[W2NField alloc] initWithFrame:z];
        case ViewKind::Select: return [[NSPopUpButton alloc] initWithFrame:z pullsDown:NO]; case ViewKind::Slider: return [[NSSlider alloc] initWithFrame:z];
#ifndef W2N_GNUSTEP
        case ViewKind::Switch: return [[NSSwitch alloc] initWithFrame:z];
#endif
        default: { NSButton* b = c.kind == ViewKind::Button && !c.native ? [[W2NButton alloc] initWithFrame:z] : [[NSButton alloc] initWithFrame:z]; [b setButtonType:c.kind == ViewKind::Button ? NSMomentaryPushInButton : c.kind == ViewKind::Radio ? NSRadioButton : NSSwitchButton]; [b setTitle:@""]; return b; }
    }
}
void MacBackend::configure(NSControl* k, const ControlState& c, id target) {
    [k setEnabled:c.enabled]; [k setTarget:target]; [k setAction:@selector(act:)]; NSFont* f = font(c.family, c.fontSize, c.weight, c.italic); bool tint = !(c.tint == Color::system(SysColor::Accent));
#ifndef W2N_GNUSTEP
    if (c.themed()) k.appearance = [NSAppearance appearanceNamed:c.dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
#endif
    switch (c.kind) {
        case ViewKind::Button: { NSButton* b = (NSButton*)k; [b setFont:f]; [b setTitle:c.native ? str(c.text) : @""]; [b setBordered:c.native]; if (c.native) { [b setBezelStyle:NSRoundedBezelStyle]; [b setKeyEquivalent:c.primary ? @"\r" : @""];
#ifndef W2N_GNUSTEP
                CGFloat h = b.intrinsicContentSize.height; if (c.fontSize > 15 && h < c.fontSize * 1.6) b.bezelStyle = NSBezelStyleFlexiblePush; if (tint) b.bezelColor = color(c.tint);
#endif
            } else {
#ifndef W2N_GNUSTEP
                b.transparent = YES;
#else
                [b setTransparent:YES];
#endif
            } break; }
        case ViewKind::TextField: { NSTextField* t = (NSTextField*)k; [t setFont:f]; [t setEditable:!c.readOnly]; [t setSelectable:YES]; if (![[t stringValue] isEqualToString:str(c.text)]) [t setStringValue:str(c.text)]; oneLine(t, c.native); [t setAlignment:c.align == TextAlign::Center ? NSCenterTextAlignment : c.align == TextAlign::Right || c.align == TextAlign::End ? NSRightTextAlignment : NSLeftTextAlignment]; if (!c.native) { [t setBordered:NO]; [t setBezeled:NO]; [t setDrawsBackground:NO]; [t setFocusRingType:NSFocusRingTypeNone]; } if (!(c.color == Color::system(SysColor::FieldText))) [t setTextColor:color(c.color)];
#ifndef W2N_GNUSTEP
            if (c.native && c.type != "search") t.bezelStyle = NSTextFieldRoundedBezel; if (c.placeholderColor == Color::system(SysColor::Placeholder)) t.placeholderString = str(c.placeholder); else t.placeholderAttributedString = [[NSAttributedString alloc] initWithString:str(c.placeholder) attributes:@{NSForegroundColorAttributeName: color(c.placeholderColor), NSFontAttributeName: f}];
#else
            [[t cell] setPlaceholderString:str(c.placeholder)];
#endif
            break; }
        case ViewKind::Checkbox: case ViewKind::Radio: [(NSButton*)k setState:c.checked ? NSOnState : NSOffState]; break;
        case ViewKind::Switch:
#ifndef W2N_GNUSTEP
            ((NSSwitch*)k).state = c.checked ? NSControlStateValueOn : NSControlStateValueOff;
#else
            [(NSButton*)k setState:c.checked ? NSOnState : NSOffState];
#endif
            break;
        case ViewKind::Select: { NSPopUpButton* p = (NSPopUpButton*)k; [p setFont:f]; [p setBordered:c.native]; [p removeAllItems]; [p setAutoenablesItems:NO]; int i = 0; for (auto& o : c.options) { [[p menu] addItem:[[NSMenuItem alloc] initWithTitle:str(o) action:(SEL)0 keyEquivalent:@""]]; [[p itemAtIndex:i] setEnabled:!c.optionDisabled[i]]; i++; } if (c.selected >= 0 && c.selected < i) [p selectItemAtIndex:c.selected];
#ifndef W2N_GNUSTEP
            if (!c.native) { p.contentTintColor = color(c.color); for (NSMenuItem* q in p.itemArray) q.attributedTitle = [[NSAttributedString alloc] initWithString:q.title attributes:@{NSFontAttributeName: f, NSForegroundColorAttributeName: color(c.color)}]; }
#endif
            break; }
        case ViewKind::Slider: { NSSlider* s = (NSSlider*)k; [s setMinValue:c.min]; [s setMaxValue:c.max]; [s setFloatValue:c.value]; [s setContinuous:YES];
#ifndef W2N_GNUSTEP
            if (tint) s.trackFillColor = color(c.tint); 
#endif
            break; }
        default: break;
    }
}
NSScrollView* MacBackend::buildTable(const TableData& t, W2NView* src) {
    NSScrollView* s = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 300, 100)]; NSTableView* v = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 300, 100)]; size_t n = t.header.size(); for (auto& r : t.rows) n = std::max(n, r.size());
    for (size_t i = 0; i < n; i++) { NSTableColumn* c = [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"%d", (int)i]]; [[c headerCell] setStringValue:i < t.header.size() ? str(t.header[i]) : @""]; [c setEditable:NO]; [c setResizingMask:NSTableColumnAutoresizingMask | NSTableColumnUserResizingMask]; [v addTableColumn:c]; } if (t.header.empty()) [v setHeaderView:nil]; [v setUsesAlternatingRowBackgroundColors:YES]; [v setRowHeight:24]; [v setColumnAutoresizingStyle:NSTableViewUniformColumnAutoresizingStyle];
    // Al medir no hay vista de origen: basta un W2NView temporal con los datos.
    static W2NView* probe = W2N_KEEP([[W2NView alloc] initWithFrame:NSZeroRect]); if (!src) { probe->table = t; src = probe; } [v setDataSource:src]; [v setDelegate:src]; [s setDocumentView:v]; [s setBorderType:NSBezelBorder];
#ifndef W2N_GNUSTEP
    s.borderType = NSLineBorder; s.scrollerStyle = NSScrollerStyleOverlay;
#endif
    [s setHasVerticalScroller:NO]; [v reloadData]; [v sizeToFit]; return s;
}

// ================================================================ vistas
@implementation W2NFlipView
- (BOOL)isFlipped { return YES; }
@end
@implementation W2NStage
- (NSView*)hitTest:(NSPoint)p { NSPoint q = [self convertPoint:p fromView:[self superview]]; for (NSView* s in [[self subviews] reverseObjectEnumerator]) { NSView* h = [s hitTest:q]; if (h) return h; } return nil; }  // mide 1 × 1: sus hijos siempre se salen
@end
static NSPoint toLocal(NSView* v, NSPoint w) {
#ifndef W2N_GNUSTEP
    for (NSView* k = v; k; k = [k superview]) if ([k isKindOfClass:[W2NView class]] && ((W2NView*)k)->mirrored) { W2NView* m = (W2NView*)k; NSView* s = [m superview]; NSPoint q = [m convertPoint:toLocal(s, w) fromView:s]; return [v convertPoint:CGPointApplyAffineTransform(q, CGAffineTransformInvert(transformFor(m->style, m->frameIn.w, m->frameIn.h))) fromView:m]; }
#endif
    return [v convertPoint:w fromView:nil];
}
@implementation W2NScrollView
#ifndef W2N_GNUSTEP
- (void)setScrollerStyle:(NSScrollerStyle)s { [super setScrollerStyle:NSScrollerStyleOverlay]; }  // el sistema la cambia si se conecta un ratón
#endif
@end
@implementation W2NCanvas
#ifndef W2N_GNUSTEP
- (instancetype)initWithFrame:(NSRect)f { if ((self = [super initWithFrame:f])) { self.layer = [CALayer layer]; self.wantsLayer = YES; self.layer.contentsGravity = kCAGravityResize; self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever; } return self; }
#else
- (void)drawRect:(NSRect)r {
    if (!surface) return; int w = surface->w, h = surface->h; NSBitmapImageRep* b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w * 4 bitsPerPixel:32]; uint8_t* p = [b bitmapData]; surface->read(0, 0, w, h, p); for (size_t i = 0; i < (size_t)w * h * 4; i += 4) for (int k = 0; k < 3; k++) p[i + k] = (uint8_t)(p[i + k] * p[i + 3] / 255);
    [[NSGraphicsContext currentContext] setImageInterpolation:pixelated ? NSImageInterpolationNone : NSImageInterpolationDefault]; NSImage* i = [[NSImage alloc] initWithSize:NSMakeSize(w, h)]; [i addRepresentation:b]; [i drawInRect:[self bounds] fromRect:NSZeroRect operation:NSCompositeSourceOver fraction:1 respectFlipped:YES hints:nil];
}
#endif
- (BOOL)isFlipped { return YES; }
- (NSView*)hitTest:(NSPoint)p { return nil; }  // el puntero lo recibe la caja
@end
@implementation W2NShadowView
- (void)drawRect:(NSRect)r { NSRect b = NSInsetRect([self bounds], margin, margin); drawShadows(style, b); }
- (NSView*)hitTest:(NSPoint)p { return nil; }
@end
@implementation W2NRootView
#ifndef W2N_GNUSTEP
- (void)updateTrackingAreas { [super updateTrackingAreas]; if (area) [self removeTrackingArea:area]; area = [[NSTrackingArea alloc] initWithRect:NSZeroRect options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect owner:self userInfo:nil]; [self addTrackingArea:area]; }
- (void)viewDidChangeEffectiveAppearance { [super viewDidChangeEffectiveAppearance]; if (be && be->engine) be->engine->onResize(); }
#endif
- (void)mouseMoved:(NSEvent*)e { if (be) be->pointer("move", e); }
- (void)mouseExited:(NSEvent*)e { if (be && be->engine) be->engine->onPointer("leave", 0, 0, 0, 0, 0, 0); }
@end
static void turn(NSView* v, CGFloat deg) {
#ifndef W2N_GNUSTEP
    if (v.frameCenterRotation != deg) v.frameCenterRotation = deg;
#endif
}
@implementation W2NView
@synthesize inner, clip, shadowView, kids;
- (NSView*)host { if (kind == ViewKind::Scroll) return [(NSScrollView*)self.inner documentView]; return self.clip ? self.clip : self; }
- (void)rehost {
    bool need = style.clip && kind == ViewKind::Container; if (need && !self.clip) { self.clip = [[W2NFlipView alloc] initWithFrame:NSZeroRect]; [self addSubview:self.clip];
#ifndef W2N_GNUSTEP
        self.clip.wantsLayer = YES; self.clip.layer.masksToBounds = YES;
#endif
    } else if (!need && self.clip) { [self.clip removeFromSuperview]; self.clip = nil; }
    NSView* h = [self host]; NSMutableArray* l = [NSMutableArray array]; for (NSView* s in self.kids) [l addObject:outer(s)]; if (kind == ViewKind::Container || kind == ViewKind::Scroll || kind == ViewKind::Button || kind == ViewKind::Text) { for (NSView* s in [[h subviews] copy]) if (s != self.inner && s != self.clip && s != self.shadowView && ![l containsObject:s]) [s removeFromSuperview]; for (NSView* s in l) [h addSubview:s]; } [self place];  // volver a agregar en orden fija el orden de dibujo
}
- (void)place {
    const w2n::Rect& f = frameIn; CGFloat w = f.w, h = f.h; NSRect r = NSMakeRect(f.x, f.y, w, h); const float* m = style.transform; double sx = 1, sy = 1, deg = 0; CGFloat bw = w > 0 ? w : 1, bh = h > 0 ? h : 1; r.size = NSMakeSize(bw, bh);  // sin tamaño no puede llevar escala; drawRect y hitTest usan el tamaño real
    // Escala y rotación con la geometría de NSView, no con la capa: AppKit reescribe la geometría de sus capas, y así los clics también usan el transform. El marco lleva la escala y los límites conservan el tamaño de la página.
    bool moved = isTranslation(m), native = moved || rotateScale(m, sx, sy, deg); if (moved) { r.origin.x += m[4]; r.origin.y += m[5]; } else if (native) {
        // m transforma alrededor del centro de la caja CSS; NSView gira alrededor del centro de la vista.
        CGFloat dx = (bw - w) / 2, dy = (bh - h) / 2; r = NSMakeRect(f.x + w / 2 + m[4] + m[0] * dx + m[2] * dy - bw * sx / 2, f.y + h / 2 + m[5] + m[1] * dx + m[3] * dy - bh * sy / 2, bw * sx, bh * sy);
    } else deg = 0;
    turn(self, 0); if (!NSEqualRects([self frame], r)) [self setFrame:r]; if (bw > 0 && bh > 0 && r.size.width > 0 && r.size.height > 0 && !NSEqualSizes([self bounds].size, NSMakeSize(bw, bh))) [self setBoundsSize:NSMakeSize(bw, bh)]; if (deg != 0) turn(self, deg); const float* b = style.borderWidth; NSRect pad = NSMakeRect(b[3], b[0], std::max(0., w - b[1] - b[3]), std::max(0., h - b[0] - b[2]));
#ifndef W2N_GNUSTEP
    mirrored = !native; NSView* o = outer(self);  // reflejo o sesgo: NSView no puede, se hace con la capa de una vista que la envuelve
    if (mirrored && o == self && [self superview]) { W2NStage* g = [[W2NStage alloc] initWithFrame:NSMakeRect(0, 0, 1, 1)]; g.wantsLayer = YES; [[self superview] replaceSubview:self with:g]; [g addSubview:self]; o = g; } else if (!mirrored && o != self) { [self removeFromSuperview]; [[o superview] replaceSubview:o with:self]; o = self; }
    if (o != self) { CALayer* l = o.layer; CGPoint q = CGPointMake(l.anchorPoint.x * l.bounds.size.width + l.bounds.origin.x - f.x, l.anchorPoint.y * l.bounds.size.height + l.bounds.origin.y - f.y); l.sublayerTransform = CATransform3DMakeAffineTransform(CGAffineTransformConcat(CGAffineTransformConcat(CGAffineTransformMakeTranslation(q.x, q.y), transformFor(style, w, h)), CGAffineTransformMakeTranslation(-q.x, -q.y))); }  // sublayerTransform gira alrededor del ancla de la capa; el transform de CSS, de la caja
    if (self.clip) { CGFloat rad = 0; CACornerMask m = 0; static const CACornerMask cm[] = {kCALayerMinXMinYCorner, kCALayerMaxXMinYCorner, kCALayerMaxXMaxYCorner, kCALayerMinXMaxYCorner}; for (int i = 0; i < 4; i++) if (style.radius[i] > 0) { rad = std::max(rad, (CGFloat)(style.radius[i] - b[0])); m |= cm[i]; } NSSize u = [self convertSize:NSMakeSize(1, 0) toView:nil]; self.clip.layer.cornerRadius = std::max((CGFloat)0, rad) * (self.window ? std::hypot(u.width, u.height) : 1); self.clip.layer.maskedCorners = m; }
#endif
    if (self.clip) { [self.clip setFrame:pad]; [self.clip setBoundsOrigin:NSMakePoint(b[3], b[0])]; } if (self.shadowView) { CGFloat m = 0; for (auto& s : style.shadow) m = std::max(m, (CGFloat)(s.blur + std::fabs(s.spread) + std::max(std::fabs(s.x), std::fabs(s.y)) + 6)); self.shadowView->margin = m; self.shadowView->style = style; [self.shadowView setFrame:NSMakeRect(-m, -m, w + 2 * m, h + 2 * m)]; }
    if (!self.inner) return;
    if (kind == ViewKind::Scroll) { [self.inner setFrame:pad]; [[(NSScrollView*)self.inner documentView] setBoundsOrigin:NSMakePoint(b[3], b[0])]; }
    else if (kind == ViewKind::Text || kind == ViewKind::Editor) { NSTextView* t = (NSTextView*)self.inner; bool free = !text.wrap && !text.ellipsis && (text.align == TextAlign::Start || text.align == TextAlign::Left); [[t textContainer] setContainerSize:NSMakeSize(free ? 1e6 : std::max(1., (double)w) + slack(text), 1e7)]; [t setFrame:NSMakeRect(0, 0, free ? std::max((double)w, (double)[[t layoutManager] usedRectForTextContainer:[t textContainer]].size.width + 2) : w + slack(text), h)]; }
    else { NSRect c = plain && kind != ViewKind::Button ? NSMakeRect(inset[3], inset[0], std::max(0., w - inset[1] - inset[3]), std::max(0., h - inset[0] - inset[2])) : NSMakeRect(0, 0, w, h);
#ifndef W2N_GNUSTEP
        if (!plain) c = [self.inner frameForAlignmentRect:c]; else if (kind == ViewKind::TextField) c = fieldFrame((NSTextField*)self.inner, c);
#endif
        [self.inner setFrame:c]; if (kind == ViewKind::Table) [(NSTableView*)[(NSScrollView*)self.inner documentView] sizeToFit]; }
}
#ifndef W2N_GNUSTEP
- (void)viewDidMoveToSuperview { [super viewDidMoveToSuperview]; if ([self superview] && mirrored && outer(self) == self) [self place]; }
#endif
- (void)drawRect:(NSRect)r { NSRect b = NSMakeRect(0, 0, frameIn.w, frameIn.h); drawBox(style, b); if (image) drawImage(image, NSMakeRect(inset[3], inset[0], b.size.width - inset[1] - inset[3], b.size.height - inset[0] - inset[2]), fit, style.pixelated); }
- (NSView*)hitTest:(NSPoint)p {
    if ([self isHidden]) return nil; NSPoint q = [self convertPoint:p fromView:[self superview]];
#ifndef W2N_GNUSTEP
    if (mirrored) q = CGPointApplyAffineTransform(q, CGAffineTransformInvert(transformFor(style, frameIn.w, frameIn.h)));
#endif
    bool inside = q.x >= 0 && q.y >= 0 && q.x < frameIn.w && q.y < frameIn.h; if (kind == ViewKind::Button) return !inside ? nil : plain ? self.inner : [super hitTest:p];
    if (kind == ViewKind::Scroll || kind == ViewKind::Table) { NSView* h = inside ? [super hitTest:p] : nil; return !style.hitTest && (h == self || h == self.inner) ? nil : h; }
    // NSView solo busca dentro de su marco, pero con overflow visible los hijos que se salen también reciben el puntero.
    if (inside || !self.clip) { NSView* host = [self host]; NSPoint r = host == self ? q : NSMakePoint(q.x + [host bounds].origin.x - [host frame].origin.x, q.y + [host bounds].origin.y - [host frame].origin.y); for (NSView* s in [[host subviews] reverseObjectEnumerator]) { NSView* h = [s hitTest:r]; if (h && (style.hitTest || h != self.inner)) return h; } }
    if (!inside || !style.hitTest) return nil; return kind == ViewKind::TextField && self.inner ? self.inner : self;
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e { return NO; }
- (void)mouseDown:(NSEvent*)e { if (be) be->pointer("down", e); }
- (void)mouseUp:(NSEvent*)e { if (be) be->pointer("up", e); }
- (void)mouseDragged:(NSEvent*)e { if (be) be->pointer("move", e); }
- (void)rightMouseDown:(NSEvent*)e { if (!be) return; auto* b = be; b->pointer("down", e, 2); if (!b->pointer("contextmenu", e, 2)) [super rightMouseDown:e]; }
- (void)rightMouseDragged:(NSEvent*)e { if (be) be->pointer("move", e); }
- (void)rightMouseUp:(NSEvent*)e { if (be) be->pointer("up", e, 2); }
- (void)otherMouseDown:(NSEvent*)e { if (be) be->pointer("down", e, 1); }
- (void)otherMouseDragged:(NSEvent*)e { if (be) be->pointer("move", e); }
- (void)otherMouseUp:(NSEvent*)e { if (be) be->pointer("up", e, 1); }
- (void)scrolled:(NSNotification*)n { if (!be || !be->engine) return; NSPoint p = [[(NSScrollView*)self.inner contentView] bounds].origin; char s[64]; snprintf(s, sizeof s, "%g,%g", p.x, p.y); be->engine->onAction(vid, Action::Scroll, s, 0); }
// --- controles
- (void)buildControl {
    if (kind == ViewKind::Table) { [self.inner removeFromSuperview]; self.inner = MacBackend::buildTable(table, self); [self addSubview:self.inner]; return; }
    plain = !ctl.native; bool make = !self.inner; if (kind == ViewKind::TextField && self.inner) make = [self.inner isKindOfClass:[NSSecureTextField class]] != (ctl.type == "password");
    if (kind == ViewKind::TextArea) {
        W2NEditor* t; if (!self.inner) { NSScrollView* s = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 100, 40)]; t = [[W2NEditor alloc] initWithFrame:NSMakeRect(0, 0, 100, 40)]; t->owner = self; [t setDelegate:self]; [t setRichText:NO]; [t setVerticallyResizable:YES]; [t setAutoresizingMask:NSViewWidthSizable]; [[t textContainer] setWidthTracksTextView:YES]; [t setAllowsUndo:YES]; [s setDocumentView:t]; [s setHasVerticalScroller:YES]; [s setAutohidesScrollers:YES]; self.inner = s; [self addSubview:s]; } NSScrollView* s = (NSScrollView*)self.inner; t = (W2NEditor*)[s documentView]; [s setBorderType:plain ? NSNoBorder : NSBezelBorder]; [s setDrawsBackground:!plain]; [t setDrawsBackground:!plain]; [t setFont:font(ctl.family, ctl.fontSize, ctl.weight, ctl.italic)]; [t setTextColor:color(ctl.color)]; [t setEditable:ctl.enabled && !ctl.readOnly]; if (![[t string] isEqualToString:str(ctl.text)]) [t setString:str(ctl.text)];
#ifndef W2N_GNUSTEP
        [s setScrollerStyle:plain ? NSScrollerStyleOverlay : [NSScroller preferredScrollerStyle]];  // con estilo propio, la barra no quita ancho ni tapa el texto
#endif
        [[t textContainer] setLineFragmentPadding:plain ? 0 : 5];  // sin margen propio, el texto se parte y el cursor cae donde en el navegador
        if (ctl.lineHeight > 0 && [t font]) { NSMutableParagraphStyle* q = [[NSMutableParagraphStyle alloc] init]; [q setMinimumLineHeight:ctl.lineHeight]; [q setMaximumLineHeight:ctl.lineHeight]; [q setAlignment:[t alignment]]; NSMutableDictionary* a = [NSMutableDictionary dictionary]; [a setObject:[t font] forKey:NSFontAttributeName]; [a setObject:q forKey:NSParagraphStyleAttributeName]; [a setObject:[NSNumber numberWithDouble:(ctl.lineHeight - [[t layoutManager] defaultLineHeightForFont:[t font]]) / 2] forKey:NSBaselineOffsetAttributeName]; if ([t textColor]) [a setObject:[t textColor] forKey:NSForegroundColorAttributeName]; [t setDefaultParagraphStyle:q]; [t setTypingAttributes:a]; if ([[t textStorage] length] && ![t hasMarkedText]) [[t textStorage] setAttributes:a range:NSMakeRange(0, [[t textStorage] length])]; }
        [t setNeedsDisplay:YES]; return;
    }
    if (kind == ViewKind::Progress) { NSProgressIndicator* p = (NSProgressIndicator*)self.inner; if (!p) { p = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(0, 0, 100, 6)]; [p setStyle:NSProgressIndicatorBarStyle]; self.inner = p; [self addSubview:p]; } [p setIndeterminate:ctl.indeterminate]; [p setMinValue:ctl.min]; [p setMaxValue:ctl.max]; [p setDoubleValue:ctl.value]; if (ctl.indeterminate) [p startAnimation:nil]; else [p stopAnimation:nil]; return; }
    if (make) { [self.inner removeFromSuperview]; NSControl* k = MacBackend::makeControl(ctl); self.inner = k; if (kind == ViewKind::TextField) [(NSTextField*)k setDelegate:self]; [self addSubview:k positioned:NSWindowBelow relativeTo:nil]; } MacBackend::configure((NSControl*)self.inner, ctl, self);
#ifndef W2N_GNUSTEP
    if (kind == ViewKind::TextField && !ctl.native && [self superview]) [self place];  // la posición depende de la fuente
#endif
}
- (void)act:(id)s {
    if (!be || !be->engine) return; Engine& e = *be->engine; switch (kind) { case ViewKind::Button: e.onAction(vid, Action::Click, "", 0); break; case ViewKind::Checkbox: case ViewKind::Radio: case ViewKind::Switch: e.onAction(vid, Action::Toggle, "", [s state] == NSOnState); break; case ViewKind::Select: e.onAction(vid, Action::Select, "", [(NSPopUpButton*)s indexOfSelectedItem]); break;
        case ViewKind::Slider: { double v = [s doubleValue], st = ctl.step > 0 ? ctl.step : 1e-9; v = ctl.min + std::round((v - ctl.min) / st) * st; e.onAction(vid, Action::Slide, "", v); if ([[NSApp currentEvent] type] == NSLeftMouseUp) e.onAction(vid, Action::Change, "", 0); break; } case ViewKind::TextField: if ([[NSApp currentEvent] type] == NSKeyDown) e.onAction(vid, Action::Submit, "", 0); break; default: break; }
}
- (void)controlTextDidChange:(NSNotification*)n {
    NSTextField* f = (NSTextField*)self.inner; NSString* s = [f stringValue]; if ([s rangeOfCharacterFromSet:[NSCharacterSet newlineCharacterSet]].location != NSNotFound) [f setStringValue:[[s componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsJoinedByString:@""]];  // un <input> quita los saltos de línea del texto pegado
    if (be) { ctl.text = str([(NSTextField*)self.inner stringValue]); be->engine->onAction(vid, Action::Input, ctl.text, 0); } }
- (void)controlTextDidEndEditing:(NSNotification*)n { if (be && !quiet) { be->engine->onAction(vid, Action::Change, "", 0); if (be) be->engine->onAction(vid, Action::Blur, "", 0); } }
// Selección hecha por la persona en un texto, un campo o un editor.
- (void)selected:(NSNotification*)n { NSTextView* t = [n object]; if (!be || !be->engine || quiet || ![t isKindOfClass:[NSTextView class]] || (edits && !edits->log.empty())) return; if (kind == ViewKind::Text && !text.selectable) return; if (MacBackend::textOf(self) != t) return; NSRange r = [t selectedRange]; be->engine->onSelect(vid, (int)r.location, (int)NSMaxRange(r)); }
- (void)textDidChange:(NSNotification*)n { if (edits) { [edits flush]; return; } if (be) { ctl.text = str([(NSTextView*)[n object] string]); be->engine->onAction(vid, Action::Input, ctl.text, 0); } }
- (void)textDidEndEditing:(NSNotification*)n { if (edits) return; if (be && !quiet) { be->engine->onAction(vid, Action::Change, "", 0); if (be) be->engine->onAction(vid, Action::Blur, "", 0); } }
- (void)focused { if (be && be->engine && !quiet) be->engine->onAction(vid, Action::Focus, "", 0); }
// --- tabla
- (NSInteger)numberOfRowsInTableView:(NSTableView*)t { return table.rows.size(); }
- (id)tableView:(NSTableView*)t objectValueForTableColumn:(NSTableColumn*)c row:(NSInteger)r { int i = [[c identifier] intValue]; auto& q = table.rows[r]; return i < (int)q.size() ? str(q[i]) : @""; }
#ifndef W2N_GNUSTEP
- (NSView*)tableView:(NSTableView*)t viewForTableColumn:(NSTableColumn*)c row:(NSInteger)r { NSTableCellView* v = [t makeViewWithIdentifier:@"w2n" owner:nil]; if (!v) { v = [NSTableCellView new]; v.identifier = @"w2n"; NSTextField* f = [NSTextField labelWithString:@""]; f.lineBreakMode = NSLineBreakByTruncatingTail; f.translatesAutoresizingMaskIntoConstraints = NO; [v addSubview:f]; v.textField = f; [NSLayoutConstraint activateConstraints:@[[f.leadingAnchor constraintEqualToAnchor:v.leadingAnchor constant:2], [f.trailingAnchor constraintEqualToAnchor:v.trailingAnchor constant:-2], [f.centerYAnchor constraintEqualToAnchor:v.centerYAnchor]]]; } v.textField.stringValue = [self tableView:t objectValueForTableColumn:c row:r]; return v; }
#endif
- (void)tableViewSelectionDidChange:(NSNotification*)n { NSInteger r = [[n object] selectedRow]; if (be && r >= 0) be->engine->onAction(vid, Action::TableRow, "", r); }
@end
@implementation W2NTextView
- (void)mouseDown:(NSEvent*)e {
    W2NView* o = owner; if (!o || !o->be) return; auto* b = o->be; NSPoint p = toLocal(self, [e locationInWindow]); int i = b->hitText(o->vid, p.x, p.y); bool link = i >= 0 && o->text.runs[i].cursor == Cursor::Pointer; bool stop = b->pointer("down", e); if (link || stop || !o->text.selectable) return;
    [super mouseDown:e];  // NSTextView sigue la selección hasta soltar el botón
    if (o->be) b->pointer("up", [NSApp currentEvent]);
}
- (void)mouseUp:(NSEvent*)e { W2NView* o = owner; if (o && o->be) o->be->pointer("up", e); }
- (BOOL)becomeFirstResponder { BOOL r = [super becomeFirstResponder]; W2NView* o = owner; if (r && o && o->edits) [o focused]; return r; }
- (BOOL)resignFirstResponder { BOOL r = [super resignFirstResponder]; W2NView* o = owner; if (r && o && o->edits && o->be && o->be->engine && !o->quiet) o->be->engine->onAction(o->vid, Action::Blur, "", 0); return r; }
- (void)drawRect:(NSRect)r { [super drawRect:r]; W2NView* o = owner; if (!o || !o->edits || o->text.hint.empty() || [[self textStorage] length]) return; TextContent h = o->text; if (h.runs.empty()) return; h.runs.resize(1); h.runs[0].text = h.hint; h.runs[0].color = h.hintColor; [attributed(h) drawInRect:NSMakeRect(0, [self textContainerInset].height, [self bounds].size.width, [self bounds].size.height)]; }
- (void)mouseMoved:(NSEvent*)e {}
- (void)resetCursorRects {}
- (void)cursorUpdate:(NSEvent*)e {}
@end
@implementation W2NButton
// El botón con aspecto propio no usa el seguimiento de NSButton: así la página recibe cada movimiento, y puede capturar el puntero.
- (W2NView*)box { W2NView* o = (W2NView*)[self superview]; return [o isKindOfClass:[W2NView class]] && o->be ? o : nil; }
- (void)mouseDown:(NSEvent*)e { W2NView* o = [self box]; if (o) o->be->pointer("down", e); }
- (void)mouseDragged:(NSEvent*)e { W2NView* o = [self box]; if (o) o->be->pointer("move", e); }
- (void)mouseUp:(NSEvent*)e { W2NView* o = [self box]; if (!o) return; o->be->pointer("up", e); if (o->be && [self isEnabled] && NSPointInRect(toLocal(self, [e locationInWindow]), [self bounds])) [o act:self]; }
- (void)rightMouseDown:(NSEvent*)e { [[self superview] rightMouseDown:e]; }
@end
#define W2N_FOCUS - (BOOL)becomeFirstResponder { BOOL r = [super becomeFirstResponder]; if (r) { id s = [self superview]; if ([s isKindOfClass:[W2NView class]]) [(W2NView*)s focused]; } return r; }
@implementation W2NField W2N_FOCUS @end
@implementation W2NSecureField W2N_FOCUS @end
@implementation W2NSearch W2N_FOCUS @end
@implementation W2NEditor - (BOOL)becomeFirstResponder { BOOL r = [super becomeFirstResponder]; W2NView* o = owner; if (r) [o focused]; return r; } @end
@implementation W2NWindow
- (void)sendEvent:(NSEvent*)e {
    if (be && [e type] == NSScrollWheel && be->wheel(e)) return;
    // Los controles nativos atienden el ratón en su propio bucle: la página recibe pointerdown antes y pointerup después.
    if (be && [e type] == NSLeftMouseDown) { NSView* h = [be->root hitTest:[[be->root superview] convertPoint:[e locationInWindow] fromView:nil]]; W2NView* v = nil; for (NSView* k = h; k; k = [k superview]) if ([k isKindOfClass:[W2NView class]]) { v = (W2NView*)k; break; } if (v && h != v && !v->plain && (v->kind == ViewKind::Button || v->kind == ViewKind::Checkbox || v->kind == ViewKind::Radio || v->kind == ViewKind::Switch || v->kind == ViewKind::Select || v->kind == ViewKind::Slider)) { be->pointer("down", e); [super sendEvent:e]; if (be) be->pointer("up", [NSApp currentEvent] ? [NSApp currentEvent] : e); return; } }
    if (be && [e type] == NSKeyDown && !([e modifierFlags] & NSCommandKeyMask && be->menuItems.empty()) && be->key("keydown", e)) return; if (be && [e type] == NSKeyUp) be->key("keyup", e); [super sendEvent:e]; }
@end

// ================================================================ menús, ventanas y arranque
static NSMenu* editMenu() { NSMenu* m = [[NSMenu alloc] initWithTitle:@"Edición"]; [m addItemWithTitle:@"Deshacer" action:@selector(undo:) keyEquivalent:@"z"]; [m addItemWithTitle:@"Rehacer" action:@selector(redo:) keyEquivalent:@"Z"]; [m addItem:[NSMenuItem separatorItem]]; [m addItemWithTitle:@"Cortar" action:@selector(cut:) keyEquivalent:@"x"]; [m addItemWithTitle:@"Copiar" action:@selector(copy:) keyEquivalent:@"c"]; [m addItemWithTitle:@"Pegar" action:@selector(paste:) keyEquivalent:@"v"]; [m addItemWithTitle:@"Seleccionar todo" action:@selector(selectAll:) keyEquivalent:@"a"]; return m; }
static NSMenu* customMenu(const std::string& title, const std::vector<MenuItem>& l, id target) { NSMenu* m = [[NSMenu alloc] initWithTitle:str(title)]; [m setAutoenablesItems:NO]; for (auto& i : l) { if (i.separator) { [m addItem:[NSMenuItem separatorItem]]; continue; } NSMenuItem* k = [m addItemWithTitle:str(i.title) action:@selector(menu:) keyEquivalent:str(i.key)]; [k setTarget:target]; [k setRepresentedObject:str(i.id)]; [k setEnabled:i.enabled]; [k setState:i.checked ? NSOnState : NSOffState]; if (!i.items.empty()) { [k setAction:(SEL)0]; [k setSubmenu:customMenu(i.title, i.items, target)]; } } return m; }
void MacBackend::setMenu(const std::vector<MenuItem>& l) {
    menuItems = l; NSString* app = str(gApp.manifest.name); NSMenu* bar = [[NSMenu alloc] initWithTitle:@""]; auto add = [&](NSMenu* m) { NSMenuItem* i = [bar addItemWithTitle:[m title] action:(SEL)0 keyEquivalent:@""]; [i setSubmenu:m]; }; NSMenu* a = [[NSMenu alloc] initWithTitle:app]; [a addItemWithTitle:[@"Acerca de " stringByAppendingString:app] action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""]; [a addItem:[NSMenuItem separatorItem]]; [a addItemWithTitle:[@"Ocultar " stringByAppendingString:app] action:@selector(hide:) keyEquivalent:@"h"]; [a addItemWithTitle:[@"Salir de " stringByAppendingString:app] action:@selector(terminate:) keyEquivalent:@"q"]; add(a);
    for (auto& i : l) add(customMenu(i.title, i.items, ctl)); add(editMenu()); NSMenu* w = [[NSMenu alloc] initWithTitle:@"Ventana"]; [w addItemWithTitle:@"Minimizar" action:@selector(performMiniaturize:) keyEquivalent:@"m"]; [w addItemWithTitle:@"Cerrar" action:@selector(performClose:) keyEquivalent:@"w"]; add(w); [NSApp setMainMenu:bar];
}
@implementation W2NController
- (void)picked:(NSColorPanel*)p { if (be && be->colorCb) be->colorCb(MacBackend::hexOf([p color]), false); }
- (void)pickEnd:(NSNotification*)n { [[NSNotificationCenter defaultCenter] removeObserver:self name:NSWindowWillCloseNotification object:[n object]]; if (!be || !be->colorCb) return; auto f = std::move(be->colorCb); be->colorCb = nullptr; f(MacBackend::hexOf([(NSColorPanel*)[n object] color]), true); }
- (void)timer:(NSTimer*)t { if (be) be->engine->onTimer([[t userInfo] unsignedIntValue]); }
- (void)tick:(id)s { if (!be || !be->framePending) return; be->framePending = false;
#ifndef W2N_GNUSTEP
    ((CADisplayLink*)be->link).paused = YES;
#endif
    be->engine->onFrame(0); }
- (void)woken:(id)s { if (be) be->engine->onWake(); }
- (void)menu:(NSMenuItem*)i { if (be) be->engine->onMenu(str([i representedObject])); }
- (void)windowDidResize:(NSNotification*)n { if (be && be->engine) { be->engine->onResize(); be->engine->flush(); } }
- (void)windowDidBecomeKey:(NSNotification*)n { if (be) be->setMenu(be->menuItems); }
- (void)windowWillClose:(NSNotification*)n { [self performSelector:@selector(die:) withObject:nil afterDelay:0]; }  // el cierre puede venir de una llamada de JS en curso
- (void)die:(id)s { if (!be) return; auto* b = be; be = nullptr; b->window->be = nullptr; b->root->be = nullptr;
#ifndef W2N_GNUSTEP
    [(CADisplayLink*)b->link invalidate];
#endif
    b->engine.reset(); for (auto& v : b->views) v.second->be = nullptr; delete b; [gControllers removeObject:self]; if (![gControllers count]) [NSApp terminate:nil]; }
@end
static void openWindow(const std::string& page, const std::string& title, float w, float h) {
    auto* b = new MacBackend(); W2NController* c = [[W2NController alloc] init]; c->be = b; b->ctl = c; b->appId = gApp.manifest.id; [gControllers addObject:c]; NSRect r = NSMakeRect(0, 0, w > 0 ? w : gApp.manifest.width, h > 0 ? h : gApp.manifest.height);
    W2NWindow* win = [[W2NWindow alloc] initWithContentRect:r styleMask:NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask | NSResizableWindowMask backing:NSBackingStoreBuffered defer:NO]; [win setReleasedWhenClosed:NO]; win->be = b; b->window = win; [win setDelegate:c]; W2NRootView* v = [[W2NRootView alloc] initWithFrame:r]; v->be = b; b->root = v;
#ifndef W2N_GNUSTEP
    v.wantsLayer = YES;
#endif
    [win setContentView:v]; [win setAcceptsMouseMovedEvents:YES]; if (!title.empty()) [win setTitle:str(title)]; b->setMenu({}); b->engine = std::make_unique<Engine>(*b, gApp.res, gApp.manifest); b->engine->load(page); b->engine->flush(); [win center]; [win makeKeyAndOrderFront:nil];
}
@interface W2NAppDelegate : NSObject @end
@implementation W2NAppDelegate
- (void)applicationDidFinishLaunching:(NSNotification*)n {
    @try { openWindow(gApp.page, "", 0, 0); } @catch (NSException* x) { fprintf(stderr, "error: %s\n%s\n", str([x reason]).c_str(), str([[x callStackSymbols] description]).c_str()); exit(1); } [NSApp activateIgnoringOtherApps:YES];
    // W2N_SNAPSHOT=<archivo.png>: guarda una captura de la ventana y termina. Sirve para pruebas automáticas.
    if (getenv("W2N_SNAPSHOT")) [self performSelector:@selector(snapshot:) withObject:nil afterDelay:1];
}
- (void)snapshot:(id)s { W2NController* c = [gControllers objectAtIndex:0]; NSView* v = c->be->root; NSBitmapImageRep* r = [v bitmapImageRepForCachingDisplayInRect:[v bounds]]; [v cacheDisplayInRect:[v bounds] toBitmapImageRep:r]; [[r representationUsingType:NSPNGFileType properties:[NSDictionary dictionary]] writeToFile:[NSString stringWithUTF8String:getenv("W2N_SNAPSHOT")] atomically:YES]; [NSApp terminate:nil]; }
- (BOOL)application:(NSApplication*)a openFile:(NSString*)f { return YES; }  // AppKit trata los argumentos del comando como archivos por abrir
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)a { return YES; }
@end
int w2n::runNativeApp(AppConfig cfg) {
    @autoreleasepool { gApp = cfg; gControllers = W2N_KEEP([NSMutableArray array]); NSApplication* app = [NSApplication sharedApplication];
#ifndef W2N_GNUSTEP
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
#endif
        static W2NAppDelegate* d = W2N_KEEP([[W2NAppDelegate alloc] init]); [app setDelegate:(id)d]; [app run]; }
    return 0;
}
