// Comprueba la medida de texto de macOS e iOS contra la tinta que dibuja TextKit y contra la caja de línea de CSS.
#include "../backends/apple/apple_common.h"
#include <cmath>
#include <cstdio>
#include <vector>
using namespace w2n; using namespace w2n::apple;
static int bad = 0, total = 0;
static void check(const char* what, double got, double want, double tol) { total++; bool ok = std::fabs(got - want) <= tol; if (!ok) bad++; printf("%s %s: %.2f (se espera %.2f ± %.2f)\n", ok ? "  bien" : "FALLA ", what, got, want, tol); }
static TextRun run(const char* s, float size = 16) { TextRun r; r.text = s; r.family = {"system-ui"}; r.size = size; r.color = Color::rgba(0, 0, 0); return r; }
static TextRun gap(TextContent& t, float w, float h, float base) { TextRun r = run("\uFFFC"); r.attachment = (int)t.attachments.size(); t.attachments.push_back({w, h, base}); return r; }
/** Primera y última fila con tinta. */
static std::pair<double, double> ink(const TextContent& t, float width) {
    const int W = 300, H = 300, S = 2; std::vector<uint8_t> px(W * S * H * S * 4, 255); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(px.data(), W * S, H * S, 8, W * S * 4, cs, (uint32_t)kCGImageAlphaPremultipliedLast); CGContextScaleCTM(c, S, S); CGContextTranslateCTM(c, 0, H); CGContextScaleCTM(c, 1, -1);
    NSTextStorage* ts = [[NSTextStorage alloc] initWithAttributedString:attributed(t)]; NSLayoutManager* lm = makeLayoutManager(); NSTextContainer* tc = [[NSTextContainer alloc] initWithSize:CGSizeMake(width, 1e6)]; tc.lineFragmentPadding = 0; [lm addTextContainer:tc]; [ts addLayoutManager:lm]; NSRange g = [lm glyphRangeForTextContainer:tc]; for (NSUInteger i = 0; i < g.length; i++) { CGPoint p = [lm locationForGlyphAtIndex:i]; CGRect f = [lm lineFragmentRectForGlyphAtIndex:i effectiveRange:NULL]; printf("  glifo %d: y %.2f en una línea de %.2f a %.2f\n", (int)i, p.y, f.origin.y, CGRectGetMaxY(f)); }
#if W2N_MAC
    [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:YES]; [lm drawGlyphsForGlyphRange:g atPoint:CGPointZero]; [NSGraphicsContext restoreGraphicsState];
#else
    UIGraphicsPushContext(c); [lm drawGlyphsForGlyphRange:g atPoint:CGPointZero]; UIGraphicsPopContext();
#endif
    int a = -1, b = -1; for (int y = 0; y < H * S; y++) for (int x = 0; x < W * S; x++) if (px[(y * W * S + x) * 4] < 128) { if (a < 0) a = y; b = y; break; } CGContextRelease(c); CGColorSpaceRelease(cs); return {a / (double)S, (b + 1) / (double)S};
}
#if W2N_MAC
/** Última fila con tinta (línea base de una «H») de un campo colocado en una caja de 40. */
static double fieldInk(NSTextField* t, CGRect f) {
    NSView* v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 80)]; [v addSubview:t]; [t setFrame:NSMakeRect(0, 80 - f.origin.y - f.size.height, 200, f.size.height)];
    const int S = 2; NSBitmapImageRep* b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:200 * S pixelsHigh:80 * S bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0]; b.size = NSMakeSize(200, 80); [v cacheDisplayInRect:v.bounds toBitmapImageRep:b];
    int last = -1; for (int y = 0; y < 80 * S; y++) for (int x = 0; x < 200 * S; x++) if (b.bitmapData[y * b.bytesPerRow + x * 4 + 3] > 128) { last = y; break; } [t removeFromSuperview]; return (last + 1) / (double)S;
}
static void fields() {
    [NSApplication sharedApplication];
    for (const char* fam : {"system-ui", "Courier New", "Menlo", "Georgia", "Arial"}) for (int size : {10, 12, 16, 24}) {
        NSTextField* t = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 200, 40)]; t.font = font({fam}, size, 400, false); t.stringValue = @"H"; t.textColor = NSColor.blackColor; t.bordered = NO; t.bezeled = NO; t.drawsBackground = NO; [[t cell] setUsesSingleLineMode:YES]; [[t cell] setScrollable:YES];
        CGFloat h = ceil([[t cell] cellSize].height), A = round(t.font.ascender), D = round(-t.font.descender); double old = fieldInk(t, CGRectMake(0, 20 + floor((40 - h) / 2), 200, h)), want = 20 + (40 - A - D) / 2 + A; CGRect f = fieldFrame(t, CGRectMake(0, 20, 200, 40));
        printf("%s %d: celda %.0f, A %.0f, D %.0f, base de AppKit %.2f, marco y %.1f, antes %.1f\n", fam, size, h, A, D, t.firstBaselineOffsetFromTop, f.origin.y, old); check("línea base del campo", fieldInk(t, f), want, 1);
    }
}
#endif
int main() {
    @autoreleasepool {
        for (float lh : {0.f, 24.f, 40.f}) for (int order = 0; order < 3; order++) for (auto [h, base] : std::vector<std::pair<float, float>>{{31, 20}, {16, 12}, {60, 50}}) {
            TextContent t; t.lineHeight = lh; t.wrap = false; if (order != 1) t.runs.push_back(run("H")); t.runs.push_back(gap(t, 30, h, base)); if (order == 1) t.runs.push_back(run("H"));
            if (order == 2) t.runs.push_back(run("H", 28)); TextMetrics m = measure(t, -1); auto k = ink(t, 1e6); printf("line-height %g, orden %d, control %g/%g: alto %g\n", lh, order, h, base, m.h);
            check("línea base del texto", m.firstBaseline, k.second, 1); check("línea base del control", m.attachments[0].y + base, k.second, 1); check("arriba del control dentro de la línea", std::min(0.f, m.attachments[0].y), 0, .01); check("abajo del control dentro de la línea", std::max(0.f, m.attachments[0].y + h - m.h), 0, .51);
        }
        { TextContent t; t.lineHeight = 40; t.runs = {run("H")}; TextMetrics m = measure(t, -1); check("alto de una línea de 40", m.h, 40, .01); t.runs = {run("H H H H")}; m = measure(t, 14); check("alto de 4 líneas de 40", m.h, 160, .01); check("última línea base", m.lastBaseline - m.firstBaseline, 120, .01); }
        { TextContent t; t.runs.push_back(gap(t, 30, 60, 50)); TextMetrics m = measure(t, -1); check("control solo: arriba", m.attachments[0].y, 0, .01); check("control solo: alto", m.h, 60, .01); }
        { TextContent t; t.lineHeight = 40; t.runs = {run("H")}; auto k = ink(t, 1e6); check("texto centrado en su línea", (k.first + k.second) / 2, 20, 2); }
#if W2N_MAC
        fields();
#endif
    }
    printf("texto de Apple: %d/%d comprobaciones correctas\n", total - bad, total); return bad > 0;
}
