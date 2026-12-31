// Web2Native — backend de Windows (WinUI 3 con C++/WinRT). La ventana usa Mica como fondo.
#include <windows.h>
#undef GetCurrentTime
#include <shobjidl.h>
#include <shellapi.h>
#include <dbghelp.h>
#include <unknwn.h>
// W2N_UWP_CHECK compila este archivo contra Windows.UI.Xaml: misma API con otro espacio de nombres. Sirve para revisarlo sin el Windows App SDK.
#ifdef W2N_UWP_CHECK
#define W2N_NS(x) winrt::Windows::UI::x
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>
#else
#define W2N_NS(x) winrt::Microsoft::UI::x
#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Text.h>
#include <winrt/Microsoft.UI.Windowing.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Documents.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Microsoft.Windows.AppNotifications.h>
#ifndef W2N_SDK11_CHECK  // los metadatos MIT de la versión 1.1 no tienen estas API más nuevas
#include <winrt/Microsoft.Windows.AppNotifications.Builder.h>
#endif
#include <MddBootstrap.h>
#include <WindowsAppSDK-VersionInfo.h>
#include <microsoft.ui.xaml.window.h>
#endif
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include "../../core/app.h"
#include "../../core/headless.h"
#include "win_surface.h"
#include "win_player.h"
#include "win_fx.h"

using namespace w2n;
namespace wf = winrt::Windows::Foundation; namespace xaml = W2N_NS(Xaml); namespace xc = W2N_NS(Xaml::Controls); namespace xm = W2N_NS(Xaml::Media); namespace xd = W2N_NS(Xaml::Documents); namespace xt = W2N_NS(Text); namespace comp = W2N_NS(Composition); namespace xi = W2N_NS(Xaml::Input); namespace xs = W2N_NS(Xaml::Shapes);
using winrt::box_value; using winrt::hstring;

static hstring hs(const std::string& s) { return winrt::to_hstring(s); }
static std::string us(const hstring& s) { return winrt::to_string(s); }
static winrt::Windows::UI::Color rgba(const Color& c) { return {c.a, c.r, c.g, c.b}; }

// ================================================================ errores de XAML
// Una excepción que sale de un evento de XAML cierra el proceso con 0xC000027B y sin mensaje. Por eso cada operación del backend atrapa sus errores, los escribe una vez en el registro y la app sigue.
struct Thrown { uint32_t line = 0; const char* file = nullptr; }; static thread_local Thrown gThrown;  // última línea de C++/WinRT que lanzó un error
static void __stdcall onThrow(uint32_t line, char const* file, char const*, void*, winrt::hresult const) noexcept { gThrown = {line, file}; }
static void report(const char* what, const std::string& msg, int32_t code) {
    static std::set<std::string> said; char h[16]; snprintf(h, sizeof h, "0x%08x", (unsigned)code); std::string s = std::string("error: WinUI: ") + what + ": " + msg + " (" + h + ")"; if (gThrown.file) s += std::string(" [") + gThrown.file + ":" + std::to_string(gThrown.line) + "]"; gThrown = {}; s += "\n"; if (!said.insert(s).second) return; OutputDebugStringW(hs(s).c_str()); fputs(s.c_str(), stderr); fflush(stderr);
}
/** Ante un fallo de memoria o de instrucción, escribe la pila en stderr. Es vectorizado porque WinUI cierra la app sin llamar al filtro de excepciones no controladas: módulo+desplazamiento, y función y línea si el .pdb está al lado. */
static LONG WINAPI onCrash(EXCEPTION_POINTERS* e) {
    DWORD code = e->ExceptionRecord->ExceptionCode; if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_IN_PAGE_ERROR && code != EXCEPTION_PRIV_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
    static LONG count = 0; if (InterlockedIncrement(&count) > 3) return EXCEPTION_CONTINUE_SEARCH; HANDLE p = GetCurrentProcess(); SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME); SymInitialize(p, nullptr, TRUE); fprintf(stderr, "error: fallo 0x%08lx en %p, hilo %lu\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, GetCurrentThreadId());
    CONTEXT c = *e->ContextRecord; for (int i = 0; i < 48; i++) {
#if defined(_M_ARM64)
        DWORD64 pc = c.Pc;
#else
        DWORD64 pc = c.Rip;
#endif
        if (!pc) break; alignas(SYMBOL_INFO) char b[sizeof(SYMBOL_INFO) + 512] = {}; auto* s = (SYMBOL_INFO*)b; s->SizeOfStruct = sizeof(SYMBOL_INFO); s->MaxNameLen = 511; DWORD64 d = 0; IMAGEHLP_LINE64 l{sizeof l}; DWORD ld = 0; HMODULE m = nullptr; char mod[MAX_PATH] = "?"; if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)pc, &m)) GetModuleFileNameA(m, mod, MAX_PATH); const char* base = strrchr(mod, '\\');
        bool sym = SymFromAddr(p, pc, &d, s), line = SymGetLineFromAddr64(p, pc, &ld, &l); fprintf(stderr, "    %2d %s+0x%llx %s", i, base ? base + 1 : mod, (unsigned long long)(pc - (DWORD64)m), sym ? s->Name : ""); if (line) fprintf(stderr, " (%s:%lu)", l.FileName, l.LineNumber); fputc('\n', stderr);
        DWORD64 img = 0, frame = 0; void* data = nullptr; auto* f = RtlLookupFunctionEntry(pc, &img, nullptr);
#if defined(_M_ARM64)
        if (!f) { if (c.Pc == c.Lr) break; c.Pc = c.Lr; } else
#else
        if (!f) { MEMORY_BASIC_INFORMATION q; if (!VirtualQuery((void*)c.Rsp, &q, sizeof q) || q.State != MEM_COMMIT) break; c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; } else  // función hoja o salto a una dirección mala: el retorno está en la pila
#endif
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, img, pc, f, &c, &data, &frame, nullptr);
    }
    fflush(stderr); return EXCEPTION_CONTINUE_SEARCH;
}
template <class F> static auto safe(const char* what, F&& f) -> decltype(f()) {
    try { return f(); } catch (const winrt::hresult_error& e) { report(what, us(e.message()), e.code()); } catch (const std::exception& e) { report(what, e.what(), E_FAIL); }
    if constexpr (!std::is_void_v<decltype(f())>) return {};
}

// ================================================================ colores del tema (Fluent)
static const wchar_t* brushKey(SysColor c) {
    switch (c) {
        case SysColor::SecondaryText: return L"TextFillColorSecondaryBrush"; case SysColor::Placeholder: return L"TextFillColorTertiaryBrush"; case SysColor::Canvas: return L"SolidBackgroundFillColorBaseBrush"; case SysColor::Link: return L"AccentTextFillColorPrimaryBrush"; case SysColor::Accent: return L"AccentFillColorDefaultBrush"; case SysColor::Separator: return L"DividerStrokeColorDefaultBrush";
        case SysColor::Field: return L"ControlFillColorDefaultBrush"; case SysColor::ButtonFace: return L"ControlFillColorDefaultBrush"; case SysColor::Fill: return L"CardBackgroundFillColorDefaultBrush"; case SysColor::Selection: return L"AccentFillColorSelectedTextBackgroundBrush"; case SysColor::Error: return L"SystemFillColorCriticalBrush"; default: return L"TextFillColorPrimaryBrush";
    }
}
static xm::Brush brush(const Color& c) {
    if (c.kind == Color::System) { auto r = xaml::Application::Current().Resources(); auto k = box_value(brushKey(c.sys)); if (r.HasKey(k)) return r.Lookup(k).try_as<xm::Brush>(); return xm::SolidColorBrush(winrt::Windows::UI::Color{255, 128, 128, 128}); }
    return c.transparent() ? nullptr : xm::Brush(xm::SolidColorBrush(rgba(c)));
}
static std::map<std::string, std::wstring>& fontFiles() { static std::map<std::string, std::wstring> m; return m; }
static xm::FontFamily family(const std::vector<std::string>& f) {
    std::wstring r; for (auto& n0 : f) { std::string n = lower(n0); std::wstring k = n == "system-ui" || n == "sans-serif" || n == "-apple-system" || n == "ui-sans-serif" ? L"Segoe UI Variable, Segoe UI" : n == "monospace" || n == "ui-monospace" ? L"Cascadia Mono, Consolas" : n == "serif" || n == "ui-serif" ? L"Georgia" : fontFiles().count(n) ? fontFiles()[n] : std::wstring(hs(n0)); r += (r.empty() ? L"" : L", ") + k; } return xm::FontFamily(r.empty() ? L"Segoe UI Variable, Segoe UI" : hstring(r));
}
static winrt::Windows::UI::Text::FontWeight weight(int w) { return {(uint16_t)std::clamp(w, 1, 999)}; }
static xaml::Thickness thick(float l, float t, float r, float b) { return {l, t, r, b}; }

// ================================================================ vista
struct WinView {
    ViewId id = 0; ViewKind kind; xc::Canvas root; xc::Canvas host{nullptr};  // host: donde van los hijos
    xc::Canvas deco{nullptr}; xc::Canvas shadow{nullptr}; xc::Border clip{nullptr}; xaml::FrameworkElement inner{nullptr}; xc::ScrollViewer scroll{nullptr}; xc::RichTextBlock text{nullptr}; xc::Image image{nullptr};
    ViewStyle style; Rect frame; float inset[4] = {}; ControlState ctl; TableData table; TextContent content; std::vector<xd::Run> runs; std::vector<ViewId> kids; bool quiet = false; std::string made; std::shared_ptr<Surface2D> surface; float shown = 0; uint32_t player = 0; bool clipped = false; std::vector<xc::RichTextBlock> echoes; xc::RichEditBox edit{nullptr}; std::wstring last; int sa = -1, sb = -1; bool composing = false;  // echoes: copias del texto que hacen de text-shadow
    xc::Canvas wrap{nullptr}, veil{nullptr}, glass{nullptr}, back{nullptr};  // con filter o mezcla: wrap contiene la vista real, invisible, y glass, que muestra su imagen con efectos
    const xc::Canvas& outer() const { return wrap ? wrap : root; }
};
class WinBackend;
struct WinWindow { std::unique_ptr<WinBackend> be; };
static std::vector<std::shared_ptr<WinBackend>> gWindows; static AppConfig gApp; static void openWin(const std::string& page, const std::string& title, float w, float h);

class WinBackend : public Backend, public std::enable_shared_from_this<WinBackend> {
public:
    xaml::Window window{nullptr}; xc::Grid shell; xc::Canvas root; xc::Canvas lab; xc::ContentControl sink; xc::MenuBar menuBar{nullptr}; std::map<ViewId, std::unique_ptr<WinView>> views; std::unique_ptr<Engine> engine; HWND hwnd = nullptr; winrt::event_token frameTok{}; bool framing = false; ViewId rootId = 0;
#ifdef W2N_UWP_CHECK
    winrt::Windows::System::DispatcherQueue queue{nullptr};
#else
    winrt::Microsoft::UI::Dispatching::DispatcherQueue queue{nullptr};
#endif
    std::map<uint32_t, decltype(queue.CreateTimer())> timers;
    WinView& at(ViewId i) { return *views.at(i); }
    void act(ViewId i, Action a, const std::string& s = "", double n = 0) { if (engine) engine->onAction(i, a, s, n); }
    Env environment() override { Env e = platformEnv(Platform::Windows); e.width = std::max(1.f, (float)root.ActualWidth()); e.height = std::max(1.f, (float)root.ActualHeight()); if (auto x = shell.XamlRoot()) e.scale = (float)x.RasterizationScale(); e.dark = shell.ActualTheme() == xaml::ElementTheme::Dark; BOOL an = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &an, 0); e.reducedMotion = !an; return e; }

    // ================================================================ operaciones protegidas: ver safe()
    void createView(ViewId i, ViewKind k) override { safe("createView", [&] { createView_(i, k); }); }
    void setChildren(ViewId i, const std::vector<ViewId>& k) override { safe("setChildren", [&] { setChildren_(i, k); }); }
    void setFrame(ViewId i, Rect f, const float in[4]) override { safe("setFrame", [&] { setFrame_(i, f, in); }); }
    void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { safe("setSurface", [&] { setSurface_(i, s); }); }
    void setStyle(ViewId i, const ViewStyle& s) override { safe("setStyle", [&] { setStyle_(i, s); }); }
    TextMetrics measureText(const TextContent& t, float maxW) override { auto r = safe("measureText", [&] { return measureText_(t, maxW); }); r.attachments.resize(t.attachments.size()); lab.Children().Clear(); return r; }
    void setText(ViewId i, const TextContent& t) override { safe("setText", [&] { setText_(i, t); }); }
    int hitText(ViewId i, float x, float y) override { auto r = safe("hitText", [&]() -> std::optional<int> { return hitText_(i, x, y); }); return r.value_or(-1); }
    ControlSize measureControl(const ControlState& c) override { auto r = safe("measureControl", [&] { return measureControl_(c); }); lab.Children().Clear(); return r; }
    void setControl(ViewId i, const ControlState& c) override { safe("setControl", [&] { setControl_(i, c); }); }
    void setTable(ViewId i, const TableData& t) override { safe("setTable", [&] { setTable_(i, t); }); }
    void setImage(ViewId i, const std::string& n, const Blob& b) override { safe("setImage", [&] { setImage_(i, n, b); }); }
    void setContentSize(ViewId i, float w, float h) override { safe("setContentSize", [&] { setContentSize_(i, w, h); }); }
    void scrollTo(ViewId i, float x, float y, bool an) override { safe("scrollTo", [&] { scrollTo_(i, x, y, an); }); }
    void focus(ViewId i, bool on) override { safe("focus", [&] { focus_(i, on); }); }

    void createView_(ViewId i, ViewKind k) {
        auto p = std::make_unique<WinView>(); WinView& v = *p; v.id = i; v.kind = k; v.root.Tag(box_value(i)); v.deco = xc::Canvas(); v.deco.IsHitTestVisible(false); v.root.Children().Append(v.deco); v.host = v.root;
        if (k == ViewKind::Button) { v.host = xc::Canvas(); v.host.IsHitTestVisible(false); v.root.Children().Append(v.host); }  // el contenido va encima del botón nativo: sin esto, él recibiría el puntero y el botón no haría clic
        if (k == ViewKind::Scroll) { v.scroll = xc::ScrollViewer(); v.host = xc::Canvas(); v.scroll.Content(v.host); v.scroll.HorizontalScrollBarVisibility(xc::ScrollBarVisibility::Hidden); v.scroll.VerticalScrollBarVisibility(xc::ScrollBarVisibility::Auto); v.scroll.ViewChanged([this, i](auto&&, auto&&) { auto it = views.find(i); if (it == views.end()) return; char b[64]; snprintf(b, sizeof b, "%g,%g", it->second->scroll.HorizontalOffset(), it->second->scroll.VerticalOffset()); act(i, Action::Scroll, b); }); v.host.Background(xm::SolidColorBrush(winrt::Windows::UI::Color{0, 0, 0, 0})); v.host.PointerWheelChanged([this](auto&&, xi::PointerRoutedEventArgs const& a) { wheel(a); }); v.root.Children().Append(v.scroll); v.inner = v.scroll; }
        else if (k == ViewKind::Editor) makeEditor(v);
        else if (k == ViewKind::Video) { v.inner = xc::Grid(); v.root.Children().Append(v.inner); }
        else if (k == ViewKind::Text) { v.text = xc::RichTextBlock(); v.inner = v.text; v.root.Children().Append(v.text); v.text.SelectionChanged([this, i](auto&&...) { textSelected(i); }); } else if (k == ViewKind::Image || k == ViewKind::Canvas) { v.image = xc::Image(); v.image.IsHitTestVisible(k == ViewKind::Image); v.inner = v.image; v.root.Children().Append(v.image); } views[i] = std::move(p);
    }
    static void detach(const xaml::UIElement& e) { if (auto p = xm::VisualTreeHelper::GetParent(e).try_as<xc::Panel>()) { uint32_t n; if (p.Children().IndexOf(e, n)) p.Children().RemoveAt(n); } }
    void destroyView(ViewId i) override { auto it = views.find(i); if (it == views.end()) return; detach(it->second->outer()); views.erase(it); }
    void setChildren_(ViewId i, const std::vector<ViewId>& k) { if (!i) { rootId = k.empty() ? 0 : k[0]; place(root, k); return; } WinView& v = at(i); v.kids = k; place(v.clip ? v.clip.Child().as<xc::Canvas>() : v.host, k); }
    void place(const xc::Canvas& h, const std::vector<ViewId>& k) {  // conserva los elementos propios (sin Tag) y ordena los hijos
        auto c = h.Children(); for (uint32_t n = c.Size(); n-- > 0;) { auto f = c.GetAt(n).try_as<xaml::FrameworkElement>(); if (f && f.Tag() && std::none_of(k.begin(), k.end(), [&](ViewId q) { return at(q).outer() == f; })) c.RemoveAt(n); } int z = 1; for (ViewId q : k) { auto e = at(q).outer(); uint32_t n; if (!c.IndexOf(e, n)) { detach(e); c.Append(e); } xc::Canvas::SetZIndex(e, z++); }
    }
    void setFrame_(ViewId i, Rect f, const float in[4]) { WinView& v = at(i); v.frame = f; std::copy(in, in + 4, v.inset); layout(v); }
    static void box(const xaml::FrameworkElement& e, double x, double y, double w, double h) { xc::Canvas::SetLeft(e, x); xc::Canvas::SetTop(e, y); e.Width(std::max(0., w)); e.Height(std::max(0., h)); }
    void layout(WinView& v) {
        const Rect& f = v.frame; const float* b = v.style.borderWidth; if (v.wrap) { box(v.wrap, f.x, f.y, f.w, f.h); box(v.root, 0, 0, f.w, f.h); } else box(v.root, f.x, f.y, f.w, f.h); effects(v); const float* m = v.style.transform; if (m[0] == 1 && !m[1] && !m[2] && m[3] == 1 && !m[4] && !m[5]) v.root.RenderTransform(nullptr); else { xm::MatrixTransform t; t.Matrix({m[0], m[1], m[2], m[3], m[4], m[5]}); v.root.RenderTransform(t); v.root.RenderTransformOrigin({.5f, .5f}); }
        double pw = f.w - b[1] - b[3], ph = f.h - b[0] - b[2]; decorate(v); if (v.clip) { box(v.clip, b[3], b[0], pw, ph); auto c = v.clip.Child().as<xc::Canvas>(); xm::TranslateTransform t; t.X(-b[3]); t.Y(-b[0]); c.RenderTransform(t); xm::RectangleGeometry g; g.Rect({0, 0, (float)std::max(0., pw), (float)std::max(0., ph)}); v.clip.Clip(g); }  // Border solo recorta a su hijo si tiene esquinas redondeadas
        if (!v.inner) return;
        if (v.kind == ViewKind::TextField && !v.ctl.native) {  // TextBox pone el texto arriba y no obedece a VerticalContentAlignment
            double x = v.inset[3], y = v.inset[0], w = f.w - x - v.inset[1], h = f.h - y - v.inset[2], n = std::min(h, (double)fieldHeight(v.ctl)); box(v.inner, x, y + (h - n) / 2, w, n); return;
        }
        if (v.kind == ViewKind::Checkbox || v.kind == ViewKind::Radio) {  // WinUI dibuja la marca de 20 px a la izquierda de un control de 32 px de alto y no la cambia de tamaño: se escala para llenar la caja CSS
            bool own = std::fabs(f.w - 28) < 1; double g = own ? 20 : f.w, s = std::max(.01, std::min<double>(g, f.h) / 20); xm::ScaleTransform t; t.ScaleX(s); t.ScaleY(s); v.inner.RenderTransform(t); box(v.inner, (g - 20 * s) / 2, f.h / 2 - 16 * s, 20, 32); return;
        }
        if (v.kind == ViewKind::Scroll) { box(v.inner, b[3], b[0], pw, ph); xm::TranslateTransform t; t.X(-b[3]); t.Y(-b[0]); v.host.RenderTransform(t); } else if (v.kind == ViewKind::Text) { bool free = !v.content.wrap && !v.content.ellipsis; xc::Canvas::SetLeft(v.inner, 0); xc::Canvas::SetTop(v.inner, 0); v.inner.Width(free ? std::nan("") : std::max(0.f, f.w)); for (auto& e : v.echoes) e.Width(v.inner.Width()); } else if (v.kind == ViewKind::Image || v.kind == ViewKind::Canvas || (!v.ctl.native && v.kind != ViewKind::Button)) box(v.inner, v.inset[3], v.inset[0], f.w - v.inset[1] - v.inset[3], f.h - v.inset[0] - v.inset[2]); else box(v.inner, 0, 0, f.w, f.h);
        if (v.kind == ViewKind::Canvas && v.surface && v.shown != zoom(v)) show(v);
    }
    // Fondo, degradados y bordes son elementos Border apilados. Cada color de borde distinto usa el suyo.
    // filter y mix-blend-mode: una superficie de Composition copia la vista en cada cuadro y un pincel de efectos la pinta. backdrop-filter usa el pincel de fondo del sistema.
    // «veil» se oculta con la opacidad de Composition, no con la de XAML: XAML no dibuja un árbol oculto y la copia sale vacía.
    // Un botón lleva «wrap» desde el principio: si cambia de padre cuando «:hover» pone el filtro, XAML pierde su clic.
    void effects(WinView& v) {
        const ViewStyle& s = v.style; bool on = !s.filter.empty() || s.blend != MixBlend::Normal, keep = on || bool(v.inner.try_as<xc::Button>()); auto real = [&](std::vector<Filter> l) { for (auto& f : l) if (f.s.color.kind == Color::System) f.s.color = resolve(f.s.color.sys); return filterStages(l); };
        if (keep != bool(v.wrap)) { auto old = v.outer(); auto p = xm::VisualTreeHelper::GetParent(old).try_as<xc::Panel>(); uint32_t n = 0; bool in = p && p.Children().IndexOf(old, n); if (in) p.Children().RemoveAt(n); if (keep) { v.wrap = xc::Canvas(); v.wrap.Tag(box_value(v.id)); v.veil = xc::Canvas(); v.glass = xc::Canvas(); v.glass.IsHitTestVisible(false); v.veil.Children().Append(v.root); v.wrap.Children().Append(v.veil); v.wrap.Children().Append(v.glass); xc::Canvas::SetZIndex(v.wrap, xc::Canvas::GetZIndex(v.root)); box(v.wrap, v.frame.x, v.frame.y, v.frame.w, v.frame.h); box(v.root, 0, 0, v.frame.w, v.frame.h); } else { v.veil.Children().Clear(); xc::Canvas::SetZIndex(v.root, xc::Canvas::GetZIndex(v.wrap)); v.wrap = v.veil = v.glass = nullptr; box(v.root, v.frame.x, v.frame.y, v.frame.w, v.frame.h); } if (in) p.Children().InsertAt(n, v.outer()); }
        using HP = xaml::Hosting::ElementCompositionPreview; auto vis = HP::GetElementVisual(v.root); auto cp = vis.Compositor(); float w = v.frame.w, h = v.frame.h; if (w < 1 || h < 1) return;
        if (v.wrap) { HP::GetElementVisual(v.veil).Opacity(on ? 0.f : 1.f); if (!on) HP::SetElementChildVisual(v.glass, nullptr); }
        if (on) { auto st = real(s.filter); float p = effectPad(st); auto sf = cp.CreateVisualSurface(); sf.SourceVisual(vis); sf.SourceOffset({-p, -p}); sf.SourceSize({w + 2 * p, h + 2 * p}); auto fx = win::filterFx(comp::CompositionEffectSourceParameter(L"src"), st, false); if (s.blend != MixBlend::Normal) fx = win::blendFx(comp::CompositionEffectSourceParameter(L"back"), fx, s.blend); auto sp = cp.CreateSpriteVisual(); sp.Size({w + 2 * p, h + 2 * p}); sp.Offset({-p, -p, 0}); if (auto g = fx.try_as<win::ge::IGraphicsEffect>()) { auto b = cp.CreateEffectFactory(g).CreateBrush(); b.SetSourceParameter(L"src", cp.CreateSurfaceBrush(sf)); if (s.blend != MixBlend::Normal) b.SetSourceParameter(L"back", cp.CreateBackdropBrush()); sp.Brush(b); } else sp.Brush(cp.CreateSurfaceBrush(sf)); HP::SetElementChildVisual(v.glass, sp); }
        if (s.backdrop.empty()) { if (v.back) { detach(v.back); v.back = nullptr; } return; } if (!v.back) { v.back = xc::Canvas(); v.back.IsHitTestVisible(false); xc::Canvas::SetZIndex(v.back, -1); v.root.Children().InsertAt(0, v.back); }
        auto g = win::filterFx(comp::CompositionEffectSourceParameter(L"back"), real(s.backdrop), true).try_as<win::ge::IGraphicsEffect>(); if (!g) return; auto b = cp.CreateEffectFactory(g).CreateBrush(); b.SetSourceParameter(L"back", cp.CreateBackdropBrush()); auto sp = cp.CreateSpriteVisual(); sp.Size({w, h}); sp.Brush(b); auto rr = cp.CreateRoundedRectangleGeometry(); rr.Size({w, h}); rr.CornerRadius({s.radius[0], s.radius[0]}); sp.Clip(cp.CreateGeometricClip(rr)); HP::SetElementChildVisual(v.back, sp);
    }
    static bool special(BorderStyle b) { return b == BorderStyle::Dashed || b == BorderStyle::Dotted || b == BorderStyle::Double; }
    void decorate(WinView& v) {
        const ViewStyle& s = v.style; const Rect& f = v.frame; auto c = v.deco.Children(); c.Clear(); xaml::CornerRadius r{s.radius[0], s.radius[1], s.radius[2], s.radius[3]}; auto layer = [&] { xc::Border b; b.Width(std::max(0.f, f.w)); b.Height(std::max(0.f, f.h)); b.CornerRadius(r); return b; }; bool transparentRoot = v.id == rootId && s.background == Color::system(SysColor::Canvas);  // deja ver Mica
        if (!s.background.transparent() && !transparentRoot) { auto b = layer(); b.Background(brush(s.background)); c.Append(b); }
        for (auto g = s.gradient.rbegin(); g != s.gradient.rend(); ++g) { auto b = layer(); std::vector<xm::GradientStop> st; for (auto& q : g->stops) { xm::GradientStop k; k.Color(rgba(q.color.kind == Color::System ? resolve(q.color.sys) : q.color)); k.Offset(q.pos); st.push_back(k); } if (g->radial) {
#ifndef W2N_UWP_CHECK
            xm::RadialGradientBrush k; for (auto& q : st) k.GradientStops().Append(q); b.Background(k);
#endif
        } else { double a = g->angle * 3.14159265 / 180, sx = std::sin(a), sy = -std::cos(a), len = std::fabs(f.w * sx) + std::fabs(f.h * sy), w = std::max(1.f, f.w), h = std::max(1.f, f.h); xm::LinearGradientBrush k; for (auto& q : st) k.GradientStops().Append(q); k.StartPoint({(float)(.5 - sx * len / 2 / w), (float)(.5 - sy * len / 2 / h)}); k.EndPoint({(float)(.5 + sx * len / 2 / w), (float)(.5 + sy * len / 2 / h)}); b.Background(k); } c.Append(b); }
        bool done[4] = {}; for (int i = 0; i < 4; i++) { if (done[i] || special(s.borderStyle[i]) || s.borderWidth[i] <= 0 || s.borderColor[i].transparent()) continue; float t[4] = {}; for (int k = i; k < 4; k++) if (!done[k] && !special(s.borderStyle[k]) && s.borderColor[k] == s.borderColor[i]) { t[k] = s.borderWidth[k]; done[k] = true; } auto b = layer(); b.BorderBrush(brush(s.borderColor[i])); b.BorderThickness(thick(t[3], t[0], t[1], t[2])); c.Append(b); }
        bool extra = false; for (auto& h : s.shadow) extra |= h.inset; for (int i = 0; i < 4; i++) extra |= s.borderWidth[i] > 0 && special(s.borderStyle[i]); if (extra && f.w > 0 && f.h > 0 && f.w < 4096 && f.h < 4096) { float k = shell.XamlRoot() ? (float)shell.XamlRoot().RasterizationScale() : 1; if (auto q = win::paintDecoration(s, f.w, f.h, k, [this](Color c) { return c.kind == Color::System ? resolve(c.sys) : c; })) { xc::Image i; i.Width(f.w); i.Height(f.h); i.Stretch(xm::Stretch::Fill); i.Source(source(*q, 1)); c.Append(i); } }
        shadows(v);
    }
    // Lienzo: los píxeles pasan a un WriteableBitmap. image-rendering: pixelated usa una ampliación entera, porque Image siempre suaviza.
    int zoom(WinView& v) { if (!v.style.pixelated || !v.surface) return 1; float k = shell.XamlRoot() ? (float)shell.XamlRoot().RasterizationScale() : 1; return std::clamp((int)std::ceil(v.frame.w * k / std::max(1, v.surface->w)), 1, std::max(1, 4096 / std::max(v.surface->w, v.surface->h))); }
    static xm::ImageSource source(Surface2D& s, int k) { xm::Imaging::WriteableBitmap b(s.w * k, s.h * k); win::copyPixels(s, b.PixelBuffer().data(), k); b.Invalidate(); return b; }
    void show(WinView& v) { v.shown = (float)zoom(v); v.image.Stretch(xm::Stretch::Fill); v.image.Source(source(*v.surface, (int)v.shown)); }
    std::shared_ptr<Surface2D> createSurface(int w, int h) override { return win::makeSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return win::decodeSurface(b); } std::unique_ptr<GlContext> createGl() override { return win::makeGl(); } bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) override { return win::decodeAudio(p, n, o); }
    void setSurface_(ViewId i, std::shared_ptr<Surface2D> s) { WinView& v = at(i); v.surface = s; if (s) show(v); else v.image.Source(nullptr); }
    void pickColor(ViewId, const std::string& hex, std::function<void(std::string, bool)> cb) override {
        unsigned c = (unsigned)strtoul(hex.c_str() + (hex[0] == '#'), nullptr, 16); xc::ColorPicker p; p.IsAlphaEnabled(false); p.Color({255, (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}); auto text = [](winrt::Windows::UI::Color k) { char b[8]; snprintf(b, sizeof b, "#%02x%02x%02x", k.R, k.G, k.B); return std::string(b); }; p.ColorChanged([cb, text](auto&&, xc::ColorChangedEventArgs const& a) { cb(text(a.NewColor()), false); });
        xc::ContentDialog d; d.XamlRoot(shell.XamlRoot()); d.PrimaryButtonText(L"Aceptar"); d.CloseButtonText(L"Cancelar"); d.DefaultButton(xc::ContentDialogButton::Primary); d.Content(p); d.ShowAsync().Completed([cb, p, text, hex](auto&& o, auto&&) { cb(o.GetResults() == xc::ContentDialogResult::Primary ? text(p.Color()) : hex, true); });
    }
    std::set<std::string> said; void once(const std::string& m) { if (said.insert(m).second) log("warn", m); }
    void shadows(WinView& v) {  // sombras con Composition: un DropShadow por cada box-shadow externa
        const ViewStyle& s = v.style; bool any = false; for (auto& h : s.shadow) { any |= !h.inset; } if (!any) { if (v.shadow) { detach(v.shadow); v.shadow = nullptr; } return; } if (!v.shadow) { v.shadow = xc::Canvas(); v.shadow.IsHitTestVisible(false); xc::Canvas::SetZIndex(v.shadow, -1); v.root.Children().InsertAt(0, v.shadow); }
        auto cp = xaml::Hosting::ElementCompositionPreview::GetElementVisual(v.shadow).Compositor(); auto box = cp.CreateContainerVisual(); v.shadow.Children().Clear();
        for (auto h = s.shadow.rbegin(); h != s.shadow.rend(); ++h) { if (h->inset) continue; float w = std::max(1.f, v.frame.w + 2 * h->spread), hh = std::max(1.f, v.frame.h + 2 * h->spread); xs::Rectangle m; m.Width(w); m.Height(hh); m.RadiusX(s.radius[0]); m.RadiusY(s.radius[0]); m.Fill(xm::SolidColorBrush(winrt::Windows::UI::Color{255, 0, 0, 0})); m.Opacity(0); v.shadow.Children().Append(m); auto d = cp.CreateDropShadow(); d.BlurRadius(h->blur); d.Color(rgba(h->color.kind == Color::System ? resolve(h->color.sys) : h->color)); d.Opacity(1); d.Mask(m.GetAlphaMask()); auto sp = cp.CreateSpriteVisual(); sp.Size({w, hh}); sp.Offset({h->x - h->spread, h->y - h->spread, 0}); sp.Shadow(d); box.Children().InsertAtTop(sp); }
        xaml::Hosting::ElementCompositionPreview::SetElementChildVisual(v.shadow, box);
    }
    void setStyle_(ViewId i, const ViewStyle& s) {
        WinView& v = at(i); v.style = s; v.root.Opacity(s.opacity); v.root.Visibility(s.visible ? xaml::Visibility::Visible : xaml::Visibility::Collapsed); v.root.IsHitTestVisible(s.hitTest); v.root.Background(v.kind == ViewKind::Container ? xm::Brush(xm::SolidColorBrush(winrt::Windows::UI::Color{0, 0, 0, 0})) : nullptr);  // transparente, pero recibe eventos
        bool need = s.clip && v.kind == ViewKind::Container; if (need && !v.clip) { v.clip = xc::Border(); xc::Canvas c; v.clip.Child(c); v.root.Children().Append(v.clip); place(c, v.kids); } else if (!need && v.clip) { auto k = v.kids; place(v.clip.Child().as<xc::Canvas>(), {}); detach(v.clip); v.clip = nullptr; place(v.host, k); } if (v.clip) { auto r = [&](int k) { return std::max(0.f, s.radius[k] - s.borderWidth[0]); }; v.clip.CornerRadius({r(0), r(1), r(2), r(3)}); }
        if (v.scroll) { bool top = i == rootId; v.scroll.HorizontalScrollMode(s.scrollX ? xc::ScrollMode::Auto : xc::ScrollMode::Disabled); v.scroll.VerticalScrollMode(s.scrollY || top ? xc::ScrollMode::Auto : xc::ScrollMode::Disabled); v.scroll.HorizontalScrollBarVisibility(s.scrollX ? xc::ScrollBarVisibility::Auto : xc::ScrollBarVisibility::Hidden); } if (!s.clipPoly.empty() || v.clipped) { auto vis = xaml::Hosting::ElementCompositionPreview::GetElementVisual(v.root); v.clipped = !s.clipPoly.empty(); if (v.clipped) vis.Clip(vis.Compositor().CreateGeometricClip(vis.Compositor().CreatePathGeometry(comp::CompositionPath(winrt::make<win::Poly>(s.clipPoly))))); else vis.Clip(nullptr); } if (v.image && v.kind == ViewKind::Image) v.image.Stretch(s.fit == ObjectFit::Fill ? xm::Stretch::Fill : s.fit == ObjectFit::Cover ? xm::Stretch::UniformToFill : s.fit == ObjectFit::None ? xm::Stretch::None : xm::Stretch::Uniform);
        xaml::DependencyObject t = v.inner && !v.scroll ? xaml::DependencyObject(v.inner) : xaml::DependencyObject(v.root); if (!s.label.empty()) xaml::Automation::AutomationProperties::SetName(t, hs(s.label)); if (s.role == "heading") xaml::Automation::AutomationProperties::SetHeadingLevel(v.root, xaml::Automation::Peers::AutomationHeadingLevel::Level1); layout(v);
    }

    // ================================================================ texto
    // Los adjuntos son bordes vacíos que reservan el espacio; el margen inferior negativo los baja hasta su línea base.
    // Medida de un editor: un párrafo por línea, con su sangría y su separación.
    static void paragraphs(const xc::RichTextBlock& r, const TextContent& t) {
        auto all = r.Blocks().GetAt(0).as<xd::Paragraph>(); std::vector<xd::Inline> in; for (auto k : all.Inlines()) in.push_back(k); all.Inlines().Clear(); r.Blocks().Clear(); size_t np = 0; xd::Paragraph p{nullptr}; auto start = [&] { p = xd::Paragraph(); TextPara q = np < t.paras.size() ? t.paras[np] : TextPara{}; p.Margin(thick(q.left, q.before, 0, 0)); p.TextIndent(q.first - q.left); if (q.line > 0) { p.LineHeight(q.line); p.LineStackingStrategy(xaml::LineStackingStrategy::BlockLineHeight); } p.TextAlignment(q.align == TextAlign::Center ? xaml::TextAlignment::Center : q.align == TextAlign::Right || q.align == TextAlign::End ? xaml::TextAlignment::Right : xaml::TextAlignment::Left); r.Blocks().Append(p); np++; }; start();
        for (auto& k : in) { auto run = k.try_as<xd::Run>(); if (!run) { p.Inlines().Append(k); continue; } std::wstring s(run.Text()); size_t a = 0; for (;;) { size_t z = s.find(L'\n', a); xd::Run c; c.Text(winrt::hstring(s.substr(a, z == std::wstring::npos ? z : z - a))); c.FontSize(run.FontSize()); c.FontFamily(run.FontFamily()); c.FontWeight(run.FontWeight()); c.FontStyle(run.FontStyle()); c.CharacterSpacing(run.CharacterSpacing()); p.Inlines().Append(c); if (z == std::wstring::npos) break; a = z + 1; start(); } }
    }
    static void fill(const xc::RichTextBlock& r, const TextContent& t, std::vector<xd::Run>* runs, std::vector<xc::Border>* gaps) {
        r.Blocks().Clear(); xd::Paragraph p; r.TextWrapping(t.wrap ? (t.breakAnywhere ? xaml::TextWrapping::Wrap : xaml::TextWrapping::WrapWholeWords) : xaml::TextWrapping::NoWrap); r.TextTrimming(t.ellipsis ? xaml::TextTrimming::CharacterEllipsis : xaml::TextTrimming::None); r.TextAlignment(t.align == TextAlign::Center ? xaml::TextAlignment::Center : t.align == TextAlign::Right || t.align == TextAlign::End ? xaml::TextAlignment::Right : t.align == TextAlign::Justify ? xaml::TextAlignment::Justify : xaml::TextAlignment::Left); r.IsTextSelectionEnabled(t.selectable); p.TextIndent(t.indent); if (!t.selBack.transparent()) r.SelectionHighlightColor(xm::SolidColorBrush(rgba(t.selBack))); if (t.lineHeight > 0) { r.LineHeight(t.lineHeight); r.LineStackingStrategy(t.attachments.empty() ? xaml::LineStackingStrategy::BlockLineHeight : xaml::LineStackingStrategy::MaxHeight);  // un control más alto que line-height agranda su línea
         } if (!t.runs.empty()) r.FontSize(std::max(.1f, t.runs[0].size));
        for (auto& q : t.runs) {
            if (q.attachment >= 0) { auto& a = t.attachments[q.attachment]; xc::Border b; b.Width(a.w); b.Height(std::max(0.f, a.h)); b.Margin(thick(0, 0, 0, -(a.h - a.baseline))); xd::InlineUIContainer u; u.Child(b); p.Inlines().Append(u); if (gaps) gaps->push_back(b); if (runs) runs->push_back(nullptr); continue; }
            xd::Run k; k.Text(hs(q.text)); k.FontSize(std::max(.1f, q.size)); k.FontFamily(family(q.family)); k.FontWeight(weight(q.weight)); if (q.italic) k.FontStyle(winrt::Windows::UI::Text::FontStyle::Italic); k.Foreground(brush(q.color)); auto d = winrt::Windows::UI::Text::TextDecorations::None; if (q.deco & DecoUnderline) d |= winrt::Windows::UI::Text::TextDecorations::Underline; if (q.deco & DecoLineThrough) d |= winrt::Windows::UI::Text::TextDecorations::Strikethrough; k.TextDecorations(d); if (q.letterSpacing && q.size > 0) k.CharacterSpacing((int)std::lround(q.letterSpacing / q.size * 1000)); if (q.rise > 0) xd::Typography::SetVariants(k, xaml::FontVariants::Superscript); else if (q.rise < 0) xd::Typography::SetVariants(k, xaml::FontVariants::Subscript); p.Inlines().Append(k); if (runs) runs->push_back(k);
        }
        r.Blocks().Append(p); if (!t.paras.empty()) paragraphs(r, t); r.TextHighlighters().Clear(); int pos = 0; for (auto& q : t.runs) { int n = q.attachment >= 0 ? 1 : (int)hs(q.text).size(); if (!q.background.transparent()) { xd::TextHighlighter h; h.Background(brush(q.background)); h.Foreground(brush(q.color)); h.Ranges().Append({pos, n}); r.TextHighlighters().Append(h); } pos += n; }
    }
    TextMetrics measureText_(const TextContent& t, float maxW) {
        TextMetrics m; m.attachments.resize(t.attachments.size()); if (t.runs.empty()) return m; constexpr float inf = std::numeric_limits<float>::infinity();
        if (maxW == 0 && t.wrap) {  // min-content: se miden las palabras más largas
            for (auto& a : t.attachments) m.w = std::max(m.w, a.w); std::vector<std::pair<size_t, TextContent>> ws; TextContent cur = t; cur.runs.clear(); cur.attachments.clear(); cur.wrap = false; size_t len = 0; auto flush = [&] { if (len) ws.push_back({len, cur}); cur.runs.clear(); len = 0; }; for (auto& r : t.runs) { if (r.attachment >= 0) { flush(); continue; } std::string w; auto put = [&] { if (w.empty()) return; TextRun q = r; q.text = w; cur.runs.push_back(q); len += w.size(); w.clear(); }; for (char c : r.text) if (c == ' ' || c == '\n') { put(); flush(); } else w += c; put(); } flush();
            std::stable_sort(ws.begin(), ws.end(), [](auto& a, auto& b) { return a.first > b.first; }); for (size_t i = 0; i < ws.size() && i < 4; i++) m.w = std::max(m.w, measureText(ws[i].second, -1).w); return m;
        }
        xc::RichTextBlock r; std::vector<xc::Border> gaps; fill(r, t, nullptr, &gaps); bool free = maxW < 0 || (!t.wrap && !t.ellipsis); lab.Children().Append(r); if (!free) r.Width(maxW); r.Measure({free ? inf : maxW, inf}); auto d = r.DesiredSize(); r.Arrange({0, 0, free ? d.Width : maxW, d.Height}); r.UpdateLayout(); float base = (float)r.BaselineOffset(); m.w = std::ceil(d.Width); m.h = std::ceil(d.Height); m.firstBaseline = base;
        size_t g = 0; float bottom = m.h; for (auto& q : t.runs) if (q.attachment >= 0) { auto& a = t.attachments[q.attachment]; auto p = gaps[g++].TransformToVisual(r).TransformPoint({0, 0}); m.attachments[q.attachment] = {p.X, p.Y, a.w, a.h}; bottom = std::max(bottom, p.Y + a.h); m.lastBaseline = std::max(m.lastBaseline, p.Y + a.baseline); if (gaps.size() == 1 || g == 1) m.firstBaseline = std::max(m.firstBaseline, p.Y + a.baseline); } m.h = std::ceil(bottom); float line = t.lineHeight > 0 ? t.lineHeight : t.runs[0].size * 1.33f; m.lastBaseline = std::max({m.lastBaseline, m.firstBaseline, m.h - std::max(0.f, line - base)}); lab.Children().Clear(); return m;
    }
    // ================================================================ contenteditable: RichEditBox con el formato de cada tramo
    static std::wstring textOf(const xc::RichEditBox& e) { winrt::hstring s; e.Document().GetText(xt::TextGetOptions::None, s); std::wstring w(s); if (!w.empty() && w.back() == L'\r') w.pop_back(); for (auto& c : w) if (c == L'\r' || c == L'\v') c = L'\n'; return w; }
    void makeEditor(WinView& v) {
        xc::RichEditBox e; v.edit = e; v.inner = e; e.Padding(thick(0, 0, 0, 0)); e.BorderThickness(thick(0, 0, 0, 0)); e.MinWidth(0); e.MinHeight(0); e.AcceptsReturn(true); e.TextWrapping(xaml::TextWrapping::Wrap); e.DisabledFormattingAccelerators(xc::DisabledFormattingAccelerators::All); xm::SolidColorBrush none(winrt::Windows::UI::Color{0, 0, 0, 0}); for (auto k : {L"TextControlBackground", L"TextControlBackgroundPointerOver", L"TextControlBackgroundFocused", L"TextControlBorderBrush", L"TextControlBorderBrushPointerOver", L"TextControlBorderBrushFocused"}) e.Resources().Insert(winrt::box_value(k), none); e.Background(none); v.root.Children().Append(e);
        ViewId i = v.id; auto get = [this, i]() -> WinView* { auto it = views.find(i); return it != views.end() && !it->second->quiet ? it->second.get() : nullptr; };
        // RichEditBox no dice qué cambió: se comparan los textos. El cursor indica dónde termina lo escrito.
        auto check = [this, get, i] { WinView* w = get(); if (!w || !engine) return false; std::wstring now = textOf(w->edit); if (now == w->last) return false; std::wstring old = std::move(w->last); w->last = now; size_t c = std::min<size_t>(now.size(), std::max(0, (int)w->edit.Document().Selection().EndPosition())), tail = now.size() - c; if (tail > old.size() || old.compare(old.size() - tail, tail, now, c, tail) != 0) { tail = 0; while (tail < old.size() && tail < now.size() && old[old.size() - 1 - tail] == now[now.size() - 1 - tail]) tail++; } size_t p = 0, m = std::min(old.size(), now.size()) - tail; while (p < m && old[p] == now[p]) p++; engine->onEdit(i, (int)p, (int)(old.size() - tail - p), us(winrt::hstring(now.substr(p, now.size() - tail - p)))); return true; };
        e.TextChanged([check](auto&&...) { check(); }); e.SelectionChanged([this, get, check, i](auto&&...) { if (check()) return; WinView* w = get(); if (!w || !engine) return; auto s = w->edit.Document().Selection(); int a = s.StartPosition(), b = s.EndPosition(); if (a == w->sa && b == w->sb) return; w->sa = a; w->sb = b; engine->onSelect(i, a, b); });
        e.TextCompositionStarted([get](auto&&...) { if (auto* w = get()) w->composing = true; }); e.TextCompositionEnded([this, get, check, i](auto&&...) { if (auto* w = get()) { w->composing = false; if (!check()) formatEditor(*w); } });
        e.GotFocus([this, get, i](auto&&...) { if (get()) engine->onAction(i, Action::Focus, "", 0); }); e.LostFocus([this, get, i](auto&&...) { if (get()) engine->onAction(i, Action::Blur, "", 0); });
    }
    std::map<std::string, float> lineCache; float lineOf(const TextRun& r) { std::string k = std::to_string(r.size) + "/" + std::to_string(r.weight); for (auto& f : r.family) k += f + ","; auto& h = lineCache[k]; if (h <= 0) { TextContent t; TextRun q = r; q.text = "x"; q.attachment = -1; q.rise = 0; t.runs.push_back(q); h = measureText(t, -1).h; } return h; }
    // Solo se cambia el formato que difiere: así deshacer conserva los pasos de la persona. RichEditBox mide en puntos.
    void formatEditor(WinView& v) {
        if (v.composing) return; const TextContent& t = v.content; auto d = v.edit.Document(); bool was = v.quiet; v.quiet = true; d.BatchDisplayUpdates(); int at = 0; std::vector<float> line(t.paras.size(), 0); size_t np = 0; auto apply = [&](const xt::ITextRange& r, const TextRun& q) { auto f = r.CharacterFormat().GetClone(); f.Name(family(q.family).Source()); f.Size(q.size * .75f); f.Weight(q.weight); f.Italic(q.italic ? xt::FormatEffect::On : xt::FormatEffect::Off); f.Underline(q.deco & DecoUnderline ? xt::UnderlineType::Single : xt::UnderlineType::None); f.Strikethrough(q.deco & DecoLineThrough ? xt::FormatEffect::On : xt::FormatEffect::Off); f.ForegroundColor(rgba(q.color)); f.BackgroundColor(rgba(q.background)); f.Spacing(q.letterSpacing * .75f); f.Superscript(q.rise > 0 ? xt::FormatEffect::On : xt::FormatEffect::Off); f.Subscript(q.rise < 0 ? xt::FormatEffect::On : xt::FormatEffect::Off); if (!r.CharacterFormat().IsEqual(f)) r.CharacterFormat(f); };
        for (auto& q : t.runs) { int n = (int)hs(q.text).size(); if (n) apply(d.GetRange(at, at + n), q); else if (t.runs.size() == 1) apply(d.GetRange(0, 1), q); float h = lineOf(q); size_t a = 0; for (;;) { size_t z = q.text.find('\n', a); if (np < line.size() && (z != a || line[np] == 0)) line[np] = std::max(line[np], h); if (z == std::string::npos) break; np++; a = z + 1; } at += n; }
        at = 0; for (size_t k = 0; k < t.paras.size(); k++) { size_t e = v.last.find(L'\n', at); int z = e == std::wstring::npos ? (int)v.last.size() : (int)e; auto& p = t.paras[k]; auto r = d.GetRange(at, z + 1); auto f = r.ParagraphFormat().GetClone(); f.SetIndents((p.first - p.left) * .75f, p.left * .75f, 0); f.SpaceBefore(p.before * .75f); f.SpaceAfter(0); f.SetLineSpacing(xt::LineSpacingRule::Exactly, (p.line > 0 ? p.line : line[k] > 0 ? line[k] : 20) * .75f); f.Alignment(p.align == TextAlign::Center ? xt::ParagraphAlignment::Center : p.align == TextAlign::Right || p.align == TextAlign::End ? xt::ParagraphAlignment::Right : p.align == TextAlign::Justify ? xt::ParagraphAlignment::Justify : xt::ParagraphAlignment::Left); if (!r.ParagraphFormat().IsEqual(f)) r.ParagraphFormat(f); if (e == std::wstring::npos) break; at = z + 1; }
        d.ApplyDisplayUpdates(); v.quiet = was;
    }
    void setEditor(WinView& v, const TextContent& t) {
        v.content = t; std::wstring now; for (auto& r : t.runs) now += std::wstring(hs(r.text)); auto plain = [](std::wstring s) { for (auto& c : s) if (c == 0xA0) c = L' '; return s; }; v.quiet = true; auto d = v.edit.Document();
        if (plain(now) != plain(v.last)) { int a = d.Selection().StartPosition(); std::wstring w = now; for (auto& c : w) if (c == L'\n') c = L'\r'; d.SetText(xt::TextSetOptions::None, winrt::hstring(w)); a = std::min(a, (int)now.size()); d.Selection().SetRange(a, a); v.sa = v.sb = a; v.last = now; } else if (now != v.last && !v.composing) { for (size_t i = 0; i < now.size(); i++) if (now[i] != v.last[i]) d.GetRange((int)i, (int)i + 1).SetText(xt::TextSetOptions::None, winrt::hstring(now.substr(i, 1))); v.last = now; }
        v.edit.PlaceholderText(hs(t.hint)); if (!t.runs.empty()) { v.edit.FontSize(t.runs[0].size); v.edit.FontFamily(family(t.runs[0].family)); } if (!t.selBack.transparent()) v.edit.SelectionHighlightColor(xm::SolidColorBrush(rgba(t.selBack))); v.edit.TextWrapping(t.wrap ? xaml::TextWrapping::Wrap : xaml::TextWrapping::NoWrap); formatEditor(v); v.quiet = false; layout(v);
    }
    // Posiciones de RichTextBlock: cada tramo cuenta además su inicio y su final, así que se busca el tramo primero.
    void setSelection(ViewId i, int a, int b) override {
        WinView& v = at(i); v.quiet = true; if (v.edit) { v.sa = a; v.sb = b; auto s = v.edit.Document().Selection(); if (s.StartPosition() != a || s.EndPosition() != b) s.SetRange(a, b); } else if (auto t = v.inner ? v.inner.try_as<xc::TextBox>() : nullptr) t.Select(a, std::max(0, b - a)); else if (auto r = v.inner ? v.inner.try_as<xc::RichEditBox>() : nullptr) r.Document().Selection().SetRange(a, b); else if (v.kind == ViewKind::Text && v.text) { auto at = [&](int p) { xd::TextPointer r = v.text.ContentStart(); for (size_t k = 0; k < v.runs.size(); k++) { int n = v.runs[k] ? (int)v.runs[k].Text().size() : 1; if (p <= n && v.runs[k]) return v.runs[k].ContentStart().GetPositionAtOffset(p, xd::LogicalDirection::Forward); p -= n; } return v.text.ContentEnd(); }; if (a == b) v.text.Select(v.text.ContentStart(), v.text.ContentStart()); else v.text.Select(at(a), at(b)); } v.quiet = false;
    }
    void textSelected(ViewId i) { auto it = views.find(i); if (it == views.end() || it->second->quiet || !engine) return; WinView& v = *it->second; auto at = [&](const xd::TextPointer& p) { int n = 0; for (auto& k : v.runs) { int len = k ? (int)k.Text().size() : 1; if (k && p.Offset() <= k.ContentEnd().Offset()) return n + std::max(0, std::min(len, p.Offset() - k.ContentStart().Offset())); n += len; } return n; }; auto s = v.text.SelectionStart(), e = v.text.SelectionEnd(); if (!s || !e) return; int a = at(s), b = at(e); if (a == v.sa && b == v.sb) return; v.sa = a; v.sb = b; engine->onSelect(i, a, b); }
    void setText_(ViewId i, const TextContent& t) { WinView& v = at(i); if (v.edit) { setEditor(v, t); return; } v.content = t; v.runs.clear(); fill(v.text, t, &v.runs, nullptr);
        // text-shadow: RichTextBlock no tiene sombra. Se repite el texto con el color de la sombra; el desenfoque son varias copias tenues alrededor.
        for (auto& e : v.echoes) detach(e); v.echoes.clear(); size_t most = 0; for (auto& r : t.runs) most = std::max(most, r.shadow.size()); for (size_t n = most; n-- > 0;) { const Shadow* h = nullptr; for (auto& r : t.runs) if (!h && n < r.shadow.size()) h = &r.shadow[n]; int k = h->blur > .5f ? 13 : 1; for (int c = 0; c < k; c++) { TextContent q = t; q.selectable = false; for (auto& r : q.runs) { r.background = Color(); r.deco = 0; r.color = n < r.shadow.size() ? r.shadow[n].color : Color::rgba(0, 0, 0, 0); if (r.color.kind == Color::System) r.color = resolve(r.color.sys); r.color.a = (uint8_t)std::lround(r.color.a / std::pow(k, .62)); r.shadow.clear(); } float d = c == 0 ? 0 : c <= 4 ? h->blur * .22f : h->blur * .5f, a = c * (c <= 4 ? 1.5708f : .7854f); xc::RichTextBlock e; fill(e, q, nullptr, nullptr); e.IsHitTestVisible(false); xm::TranslateTransform m; m.X(h->x + d * std::cos(a)); m.Y(h->y + d * std::sin(a)); e.RenderTransform(m); v.root.Children().InsertAt((uint32_t)v.echoes.size() + 1, e); v.echoes.push_back(e); } }
        layout(v); }
    int hitText_(ViewId i, float x, float y) { WinView& v = at(i); if (!v.text) return -1; auto p = v.text.GetPositionFromPoint({x, y}); if (!p) return -1; auto k = p.Parent().try_as<xd::Run>(); auto r = p.GetCharacterRect(xd::LogicalDirection::Forward); if (std::fabs(r.X - x) > 40 || y < r.Y - 2 || y > r.Y + r.Height + 2) return -1; for (size_t n = 0; n < v.runs.size(); n++) if (k && v.runs[n] == k) return (int)n; return -1; }

    // ================================================================ controles
    // <textarea> con line-height: cada renglón mide lo mismo que en el navegador. RichEditBox mide en puntos.
    static void setArea(const xc::RichEditBox& r, const ControlState& c) {
        r.PlaceholderText(hs(c.placeholder)); r.IsReadOnly(false); auto d = r.Document();
        if (us(winrt::hstring(textOf(r))) != c.text) { std::wstring w(hs(c.text)); for (auto& q : w) if (q == L'\n') q = L'\r'; d.SetText(xt::TextSetOptions::None, winrt::hstring(w)); }
        if (!(c.color == Color::system(SysColor::FieldText))) r.Foreground(brush(c.color));
        auto range = d.GetRange(0, std::numeric_limits<int32_t>::max()); auto f = range.ParagraphFormat().GetClone(); f.SetLineSpacing(xt::LineSpacingRule::Exactly, c.lineHeight * .75f); f.SpaceBefore(0); f.SpaceAfter(0); f.Alignment(c.align == TextAlign::Center ? xt::ParagraphAlignment::Center : c.align == TextAlign::Right || c.align == TextAlign::End ? xt::ParagraphAlignment::Right : xt::ParagraphAlignment::Left); if (!range.ParagraphFormat().IsEqual(f)) range.ParagraphFormat(f);
        r.IsReadOnly(c.readOnly);
    }
    static std::string signature(const ControlState& c) { return std::to_string((int)c.kind) + (c.native ? "n" : "p") + (c.kind == ViewKind::TextField ? c.type == "password" ? "pw" : c.type == "search" && c.native ? "se" : "" : c.kind == ViewKind::TextArea && c.lineHeight > 0 ? "lh" : ""); }
    static xaml::FrameworkElement make(const ControlState& c) {
        switch (c.kind) {
            case ViewKind::Button: return xc::Button(); case ViewKind::TextField: if (c.type == "password") return xc::PasswordBox(); if (c.type == "search" && c.native) return xc::AutoSuggestBox(); return xc::TextBox(); case ViewKind::TextArea: { if (c.lineHeight > 0) { xc::RichEditBox r; r.AcceptsReturn(true); r.TextWrapping(xaml::TextWrapping::Wrap); r.DisabledFormattingAccelerators(xc::DisabledFormattingAccelerators::All); return r; }  // TextBox no tiene alto de línea
                xc::TextBox t; t.AcceptsReturn(true); t.TextWrapping(xaml::TextWrapping::Wrap); return t; }
            case ViewKind::Checkbox: { xc::CheckBox b; b.MinWidth(0); return b; } case ViewKind::Radio: { xc::RadioButton b; b.MinWidth(0); b.GroupName(L"w2n" + winrt::to_hstring(GetTickCount64()) + winrt::to_hstring(rand())); return b; } case ViewKind::Switch: { xc::ToggleSwitch s; s.OnContent(nullptr); s.OffContent(nullptr); s.MinWidth(0); return s; } case ViewKind::Select: return xc::ComboBox(); case ViewKind::Slider: return xc::Slider(); default: return xc::ProgressBar();
        }
    }
    static void configure(const xaml::FrameworkElement& e, const ControlState& c) {
        auto k = e.as<xc::Control>(); k.IsEnabled(c.enabled); k.FontSize(std::max(.1f, c.fontSize)); if (!(c.family.size() == 1 && c.family[0] == "system-ui")) k.FontFamily(family(c.family)); if (c.weight != 400) k.FontWeight(weight(c.weight)); if (c.italic) k.FontStyle(winrt::Windows::UI::Text::FontStyle::Italic); bool tint = !(c.tint == Color::system(SysColor::Accent)), bare = !c.native; auto none = xm::SolidColorBrush(winrt::Windows::UI::Color{0, 0, 0, 0});
        bool light = c.color.kind == Color::RGB && c.color.r * .3 + c.color.g * .59 + c.color.b * .11 > 150; k.RequestedTheme(c.themed() ? c.dark ? xaml::ElementTheme::Dark : xaml::ElementTheme::Light : light ? xaml::ElementTheme::Dark : xaml::ElementTheme::Default);
        // Sin aspecto nativo: se quitan fondo, borde y relleno en todos los estados del control.
        if (bare) { k.Background(none); k.BorderThickness(thick(0, 0, 0, 0)); k.Padding(thick(0, 0, 0, 0)); k.MinHeight(0); k.MinWidth(0); for (auto n : {L"ButtonBackgroundPointerOver", L"ButtonBackgroundPressed", L"ButtonBackgroundDisabled", L"TextControlBackgroundPointerOver", L"TextControlBackgroundFocused", L"TextControlBackgroundDisabled", L"TextControlBorderBrushFocused", L"TextControlBorderBrushPointerOver", L"ComboBoxBackgroundPointerOver", L"ComboBoxBackgroundPressed", L"ComboBoxBackgroundFocused", L"ComboBoxBackgroundUnfocused", L"ComboBoxBorderBrushPointerOver", L"ComboBoxBorderBrushPressed"}) k.Resources().Insert(box_value(n), none); }
        switch (c.kind) {
            case ViewKind::Button: { auto b = e.as<xc::Button>(); if (c.native) { b.Content(box_value(hs(c.text))); if (c.primary) { auto r = xaml::Application::Current().Resources(); auto q = box_value(L"AccentButtonStyle"); if (r.HasKey(q)) b.Style(r.Lookup(q).as<xaml::Style>()); } if (tint) b.Background(brush(c.tint)); } break; }
            case ViewKind::TextField: case ViewKind::TextArea: {
                if (auto p = e.try_as<xc::PasswordBox>()) { p.PlaceholderText(hs(c.placeholder)); if (us(p.Password()) != c.text) p.Password(hs(c.text)); break; } if (auto s = e.try_as<xc::AutoSuggestBox>()) { s.PlaceholderText(hs(c.placeholder)); s.QueryIcon(xc::SymbolIcon(xc::Symbol::Find)); if (us(s.Text()) != c.text) s.Text(hs(c.text)); break; }
                // El color se repite en los recursos: con el foco el control usa el del tema y un texto transparente se veía.
                if (!(c.color == Color::system(SysColor::FieldText))) for (auto n : {L"TextControlForeground", L"TextControlForegroundPointerOver", L"TextControlForegroundFocused"}) k.Resources().Insert(box_value(n), brush(c.color));
                if (auto r = e.try_as<xc::RichEditBox>()) { setArea(r, c); break; }
                auto t = e.as<xc::TextBox>(); t.PlaceholderText(hs(c.placeholder)); t.IsReadOnly(c.readOnly); std::string now = us(t.Text()); std::replace(now.begin(), now.end(), '\r', '\n'); if (now != c.text) t.Text(hs(c.text)); if (!(c.color == Color::system(SysColor::FieldText))) t.Foreground(brush(c.color)); t.TextAlignment(c.align == TextAlign::Center ? xaml::TextAlignment::Center : c.align == TextAlign::Right || c.align == TextAlign::End ? xaml::TextAlignment::Right : xaml::TextAlignment::Left); xi::InputScope sc; xi::InputScopeName n; n.NameValue(c.type == "email" ? xi::InputScopeNameValue::EmailSmtpAddress : c.type == "number" ? xi::InputScopeNameValue::Number : c.type == "tel" ? xi::InputScopeNameValue::TelephoneNumber : c.type == "url" ? xi::InputScopeNameValue::Url : xi::InputScopeNameValue::Default); sc.Names().Append(n); t.InputScope(sc); break; }
            case ViewKind::Checkbox: case ViewKind::Radio: e.as<xc::Primitives::ToggleButton>().IsChecked(c.checked); break; case ViewKind::Switch: e.as<xc::ToggleSwitch>().IsOn(c.checked); break;
            case ViewKind::Select: { auto b = e.as<xc::ComboBox>(); if (bare && !(c.color == Color::system(SysColor::FieldText))) for (auto n : {L"ComboBoxForeground", L"ComboBoxForegroundPointerOver", L"ComboBoxForegroundPressed", L"ComboBoxDropDownGlyphForeground"}) b.Resources().Insert(box_value(n), brush(c.color)); b.Items().Clear(); for (size_t n = 0; n < c.options.size(); n++) { xc::ComboBoxItem q; q.Content(box_value(hs(c.options[n]))); q.IsEnabled(!c.optionDisabled[n]); b.Items().Append(q); } b.SelectedIndex(c.selected < (int)c.options.size() ? c.selected : -1); break; }
            case ViewKind::Slider: { auto s = e.as<xc::Slider>(); s.Minimum(c.min); s.Maximum(std::max(c.max, c.min)); s.StepFrequency(c.step > 0 ? c.step : .001); s.Value(c.value); if (tint) s.Foreground(brush(c.tint)); break; } default: { auto p = e.as<xc::ProgressBar>(); p.IsIndeterminate(c.indeterminate); p.Minimum(c.min); p.Maximum(c.max); p.Value(c.value); if (tint) p.Foreground(brush(c.tint)); }
        }
    }
    std::map<std::string, float> fieldH; float fieldHeight(const ControlState& c) { std::string k = c.type + "|" + std::to_string(c.fontSize) + "|" + std::to_string(c.weight); for (auto& f : c.family) k += "|" + f; auto it = fieldH.find(k); if (it == fieldH.end()) it = fieldH.emplace(k, measureControl_(c).h).first; return it->second; }
    ControlSize measureControl_(const ControlState& c) {
        auto e = make(c); configure(e, c); lab.Children().Append(e); constexpr float inf = std::numeric_limits<float>::infinity(); if (c.kind == ViewKind::TextField || c.kind == ViewKind::TextArea) e.Width(c.cols * c.fontSize * .55 + (c.native ? 24 : 0)); if (c.kind == ViewKind::TextArea) e.Height(c.rows * c.fontSize * 1.36 + (c.native ? 13 : 0)); if (c.kind == ViewKind::Slider || c.kind == ViewKind::Progress) e.Width(180); e.Measure({inf, inf}); auto s = e.DesiredSize(); lab.Children().Clear(); float w = std::ceil(s.Width), h = std::ceil(s.Height); if (c.kind == ViewKind::Checkbox || c.kind == ViewKind::Radio) w = std::min(w, 28.f); return {w, h, c.kind == ViewKind::TextArea ? c.fontSize * 1.1f + (c.native ? 6 : 0) : h / 2 + c.fontSize * .36f};
    }
    void setControl_(ViewId i, const ControlState& c) {
        WinView& v = at(i); v.ctl = c; std::string sig = signature(c); v.quiet = true; bool fresh = v.made != sig; if (fresh) { if (v.inner) detach(v.inner); v.inner = make(c); v.made = sig; v.root.Children().InsertAt(1, v.inner); } configure(v.inner, c); if (fresh) wire(v); v.quiet = false; layout(v);
    }
    void wire(WinView& v) {
        ViewId i = v.id; auto ok = [this, i] { auto it = views.find(i); return it != views.end() && !it->second->quiet; }; auto on = [&](auto&& f) { return [ok, f](auto&&...) { if (ok()) f(); }; };
        v.inner.GotFocus(on([this, i] { act(i, Action::Focus); })); v.inner.LostFocus(on([this, i] { act(i, Action::Change); act(i, Action::Blur); }));
        if (auto b = v.inner.try_as<xc::Button>()) { b.Click(on([this, i] { queue.TryEnqueue([w = weak_from_this(), i] { auto s = w.lock(); if (s && s->views.count(i)) safe("click", [&] { s->act(i, Action::Click); }); }); })); }  // el clic va después de soltar el puntero, como en el DOM
        auto enter = [this, i, ok](auto&&, xi::KeyRoutedEventArgs const& a) { if (a.Key() == winrt::Windows::System::VirtualKey::Enter && ok()) act(i, Action::Submit); };
        if (auto t = v.inner.try_as<xc::TextBox>()) { t.TextChanged(on([this, i, t] { std::string s = us(t.Text()); std::replace(s.begin(), s.end(), '\r', '\n'); at(i).ctl.text = s; act(i, Action::Input, s); })); t.SelectionChanged(on([this, i, t] { if (engine) engine->onSelect(i, t.SelectionStart(), t.SelectionStart() + t.SelectionLength()); })); if (v.kind == ViewKind::TextField) t.KeyDown(enter); } if (auto r = v.inner.try_as<xc::RichEditBox>()) { r.TextChanged(on([this, i, r] { std::string s = us(winrt::hstring(textOf(r))); if (s == at(i).ctl.text) return; at(i).ctl.text = s; act(i, Action::Input, s); })); r.SelectionChanged(on([this, i, r] { if (engine) { auto s = r.Document().Selection(); engine->onSelect(i, s.StartPosition(), s.EndPosition()); } })); } if (auto p = v.inner.try_as<xc::PasswordBox>()) { p.PasswordChanged(on([this, i, p] { act(i, Action::Input, us(p.Password())); })); p.KeyDown(enter); } if (auto s = v.inner.try_as<xc::AutoSuggestBox>()) { s.TextChanged(on([this, i, s] { act(i, Action::Input, us(s.Text())); })); s.QuerySubmitted(on([this, i] { act(i, Action::Submit); })); }
        if (auto c = v.inner.try_as<xc::Primitives::ToggleButton>()) c.Click(on([this, i, c] { auto s = c.IsChecked(); act(i, Action::Toggle, "", s && s.Value()); })); if (auto s = v.inner.try_as<xc::ToggleSwitch>()) s.Toggled(on([this, i, s] { act(i, Action::Toggle, "", s.IsOn()); })); if (auto c = v.inner.try_as<xc::ComboBox>()) c.SelectionChanged(on([this, i, c] { if (c.SelectedIndex() >= 0) act(i, Action::Select, "", c.SelectedIndex()); })); if (auto s = v.inner.try_as<xc::Slider>()) s.ValueChanged(on([this, i, s] { act(i, Action::Slide, "", s.Value()); }));
    }
    // ---- tabla: ListView con una cuadrícula por fila
    static xc::ListView makeTable(const TableData& t) {
        xc::ListView l; size_t n = t.header.size(); for (auto& r : t.rows) n = std::max(n, r.size()); auto row = [&](const std::vector<std::string>& r, bool head) { xc::Grid g; g.ColumnSpacing(12); for (size_t k = 0; k < n; k++) { xc::ColumnDefinition c; c.Width({1, xaml::GridUnitType::Star}); g.ColumnDefinitions().Append(c); } for (size_t k = 0; k < r.size(); k++) { xc::TextBlock x; x.Text(hs(r[k])); x.TextTrimming(xaml::TextTrimming::CharacterEllipsis); x.VerticalAlignment(xaml::VerticalAlignment::Center); if (head) x.FontWeight(weight(600)); xc::Grid::SetColumn(x, (int)k); g.Children().Append(x); } return g; };
        if (!t.header.empty()) { auto h = row(t.header, true); h.Padding(thick(16, 10, 16, 10)); h.BorderBrush(brush(Color::system(SysColor::Separator))); h.BorderThickness(thick(0, 0, 0, 1)); l.Header(h); } for (auto& r : t.rows) { xc::ListViewItem k; k.HorizontalContentAlignment(xaml::HorizontalAlignment::Stretch); k.Content(row(r, false)); l.Items().Append(k); } xc::ScrollViewer::SetVerticalScrollMode(l, xc::ScrollMode::Disabled); return l;
    }
    ControlSize measureTable(const TableData& t, float w) override { return {std::isfinite(w) ? w : 300, (float)(t.rows.size() * 44 + (t.header.empty() ? 0 : 41)), 0}; }
    void setTable_(ViewId i, const TableData& t) { WinView& v = at(i); v.table = t; if (v.inner) detach(v.inner); auto l = makeTable(t); v.inner = l; v.root.Children().Append(l); l.SelectionChanged([this, i, l](auto&&, auto&&) { if (l.SelectedIndex() >= 0) act(i, Action::TableRow, "", l.SelectedIndex()); }); layout(v); }

    winrt::Windows::Storage::Streams::InMemoryRandomAccessStream stream(const Blob& b) { winrt::Windows::Storage::Streams::InMemoryRandomAccessStream s; winrt::Windows::Storage::Streams::DataWriter w(s); w.WriteBytes({b.data, b.data + b.size}); auto op = w.StoreAsync(); while (op.Status() == wf::AsyncStatus::Started) Sleep(0); w.DetachStream(); s.Seek(0); return s; }
    void setImage_(ViewId i, const std::string&, const Blob& b) { WinView& v = at(i); if (!b.data) { v.image.Source(nullptr); return; } xm::Imaging::BitmapImage m; m.SetSourceAsync(stream(b)); v.image.Source(m); } bool imageSize(const std::string&, const Blob& b, float& w, float& h) override { return sniffImage(b.data, b.size, w, h); }
    void setContentSize_(ViewId i, float w, float h) { WinView& v = at(i); v.host.Width(w); v.host.Height(h); } void scrollTo_(ViewId i, float x, float y, bool an) { if (auto s = at(i).scroll) { s.UpdateLayout(); s.ChangeView((double)x, (double)y, nullptr, !an); }  // sin UpdateLayout, limita con el tamaño anterior del contenido
    }
    void focus_(ViewId i, bool on) { WinView& v = at(i); v.quiet = true; if (!on) queue.TryEnqueue([w = weak_from_this(), i] { auto s = w.lock(); if (!s) return; auto it = s->views.find(i); if (it == s->views.end() || !it->second->inner) return; if (auto k = it->second->inner.try_as<xc::Control>(); k && k.FocusState() != xaml::FocusState::Unfocused) s->sink.Focus(xaml::FocusState::Programmatic); });  // después del evento: mover el foco mientras se presiona un botón cancela su clic. Si el botón ya lo tomó, no hace falta
        else if (auto c = v.inner ? v.inner.try_as<xc::Control>() : nullptr) c.Focus(xaml::FocusState::Programmatic);  // WinUI no permite quitar el foco: lo recibe un control invisible
        v.quiet = false; }
    Color resolve(SysColor c) override { if (auto b = brush(Color::system(c)).try_as<xm::SolidColorBrush>()) { auto k = b.Color(); return Color::rgba(k.R, k.G, k.B, (int)std::lround(k.A * b.Opacity())); } return Color::rgba(128, 128, 128); }
    void registerFont(const FontFaceInfo& f, const Blob& b) override { auto p = std::filesystem::path(std::wstring(hs(dataDir()))) / L"fonts"; std::error_code ec; std::filesystem::create_directories(p, ec); std::string n; for (char c : f.family) n += isalnum((unsigned char)c) ? c : '_'; p /= n + "_" + std::to_string(f.weight) + (f.italic ? "i" : "") + ".ttf"; std::ofstream(p, std::ios::binary).write((const char*)b.data, b.size); win::addFontFile(p.wstring()); fontFiles()[lower(f.family)] = L"file:///" + p.generic_wstring() + L"#" + std::wstring(hs(f.family)); }

    // ================================================================ tiempo
    void requestFrame() override { if (framing) return; framing = true; frameTok = xm::CompositionTarget::Rendering([w = weak_from_this()](auto&&, auto&&) { auto s = w.lock(); if (!s) return; xm::CompositionTarget::Rendering(s->frameTok); s->framing = false; if (s->engine) s->engine->onFrame(0); }); }
    void setTimer(uint32_t id, double ms) override { auto t = queue.CreateTimer(); t.IsRepeating(false); t.Interval(std::chrono::microseconds((int64_t)std::max(1., ms * 1000))); t.Tick([w = weak_from_this(), id](auto&&, auto&&) { auto s = w.lock(); if (!s) return; s->timers.erase(id); if (s->engine) s->engine->onTimer(id); }); timers.insert_or_assign(id, t); t.Start(); }
    void wake() override { queue.TryEnqueue([w = weak_from_this()] { if (auto s = w.lock()) if (s->engine) s->engine->onWake(); }); }

    // ================================================================ servicios
    void setTitle(const std::string& t) override { SetWindowTextW(hwnd, hs(t).c_str()); }
    void windowCommand(const std::string& c, float a, float b) override { if (c == "close") PostMessageW(hwnd, WM_CLOSE, 0, 0); else if (c == "minimize") ShowWindow(hwnd, SW_MINIMIZE); else if (c == "maximize") ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE); else if (c == "resize" && a > 0 && b > 0) size(a, b);
#ifndef W2N_UWP_CHECK
        else if (c == "fullscreen") { auto w = winrt::Microsoft::UI::Windowing::AppWindow::GetFromWindowId({(uint64_t)(uintptr_t)hwnd}); auto k = winrt::Microsoft::UI::Windowing::AppWindowPresenterKind::FullScreen; w.SetPresenter(w.Presenter().Kind() == k ? winrt::Microsoft::UI::Windowing::AppWindowPresenterKind::Default : k); }
#endif
    }
    void size(float w, float h) { UINT d = GetDpiForWindow(hwnd); RECT r{0, 0, MulDiv((int)w, d, 96), MulDiv((int)h, d, 96)}; AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE, 0, d); SetWindowPos(hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    void items(wf::Collections::IVector<xc::MenuFlyoutItemBase> const& o, const std::vector<MenuItem>& l) { for (auto& m : l) { if (m.separator) { o.Append(xc::MenuFlyoutSeparator()); continue; } if (!m.items.empty()) { xc::MenuFlyoutSubItem s; s.Text(hs(m.title)); items(s.Items(), m.items); o.Append(s); continue; } xc::MenuFlyoutItem k{nullptr}; if (m.checked) { xc::ToggleMenuFlyoutItem t; t.IsChecked(true); k = t; } else k = xc::MenuFlyoutItem(); k.Text(hs(m.title)); k.IsEnabled(m.enabled); if (m.key.size() == 1 && isalnum((unsigned char)m.key[0])) { xi::KeyboardAccelerator a; a.Modifiers(winrt::Windows::System::VirtualKeyModifiers::Control); a.Key((winrt::Windows::System::VirtualKey)toupper(m.key[0])); k.KeyboardAccelerators().Append(a); } k.Click([this, id = m.id](auto&&, auto&&) { if (engine) engine->onMenu(id); }); o.Append(k); } }
    void setMenu(const std::vector<MenuItem>& l) override { uint32_t n; if (menuBar && shell.Children().IndexOf(menuBar, n)) shell.Children().RemoveAt(n); menuBar = nullptr; if (l.empty()) return; menuBar = xc::MenuBar(); for (auto& m : l) { xc::MenuBarItem b; b.Title(hs(m.title)); items(b.Items(), m.items); menuBar.Items().Append(b); } shell.Children().Append(menuBar); }
    int alert(const std::string& kind, const std::string& msg, std::string& in) override {
        if (kind != "prompt") { wchar_t t[256] = {}; GetWindowTextW(hwnd, t, 256); return MessageBoxW(hwnd, hs(msg).c_str(), t, kind == "alert" ? MB_OK | MB_ICONINFORMATION : MB_OKCANCEL | MB_ICONQUESTION) == IDOK; }
#if !defined(W2N_UWP_CHECK) && !defined(W2N_SDK11_CHECK)
        xc::ContentDialog d; d.XamlRoot(shell.XamlRoot()); d.Title(box_value(hs(msg))); d.PrimaryButtonText(L"Aceptar"); d.CloseButtonText(L"Cancelar"); d.DefaultButton(xc::ContentDialogButton::Primary); xc::TextBox t; t.Text(hs(in)); d.Content(t); int r = 0; winrt::Microsoft::UI::Dispatching::DispatcherExitDeferral ex; auto op = d.ShowAsync(); op.Completed([&](auto&& o, auto&&) { r = o.GetResults() == xc::ContentDialogResult::Primary; ex.Complete(); }); queue.RunEventLoop(winrt::Microsoft::UI::Dispatching::DispatcherRunOptions::None, ex); if (r) in = us(t.Text()); return r;  // prompt() es síncrono en la web
#else
        return 0;
#endif
    }
    // ================================================================ servicios del sistema
    win::SysTable sys; struct Pick { xc::ContentDialog d{nullptr}; xc::ListView l{nullptr}; std::vector<std::string> ids; }; std::map<uint32_t, std::shared_ptr<Pick>> picks;
    bool system(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r) override {
        if (!sys.host.ui) { auto w = weak_from_this(); sys.host.ui = [q = queue](std::function<void()> f) { q.TryEnqueue([f] { f(); }); }; sys.host.hwnd = [w]() -> void* { auto s = w.lock(); return s ? s->hwnd : nullptr; }; sys.host.window = [this](uint32_t i, const std::string& o, const Json& a, const SysReply& k) { return windowOp(i, o, a, k); }; } return sys.run(id, op, json, std::move(data), r);
    }
    std::shared_ptr<Surface2D> mediaFrame(uint32_t id) override { return sys.frame(id); }
    bool windowOp(uint32_t id, const std::string& op, const Json& a, const SysReply& r) {
        if (op == ".view") { ViewId to = (ViewId)a["id"].num(); for (auto& v : views) if (v.second->player == id && v.first != to) { v.second->player = 0; if (auto g = v.second->inner.try_as<xc::Grid>()) g.Children().Clear(); } auto it = views.find(to); auto pl = win::gPlayers().find(id); if (it == views.end() || pl == win::gPlayers().end()) return true; auto p = pl->second.lock(); auto g = it->second->inner.try_as<xc::Grid>(); if (!p || !g) return true; it->second->player = id; g.Children().Clear();
            bool c = a["controls"].boolean(); if (p->serving) { xc::Image im; im.Stretch(xm::Stretch::Uniform); im.IsHitTestVisible(false); g.Children().Append(im); it->second->image = im; }  // los cuadros llegan por onFrame bool c = a["controls"].boolean();
#ifndef W2N_SDK11_CHECK
            if (!p->serving || c) { xc::MediaPlayerElement e; e.SetMediaPlayer(p->p); e.AreTransportControlsEnabled(c); e.Stretch(xm::Stretch::Uniform); e.IsHitTestVisible(c); g.Children().Append(e); }
#endif
            p->onFrame = [w = weak_from_this(), q = queue, id, to] { q.TryEnqueue([w, id, to] { auto s = w.lock(); if (!s) return; auto it = s->views.find(to); if (it == s->views.end() || it->second->player != id || !it->second->image) return; if (auto f = s->sys.frame(id)) { it->second->surface = f; s->show(*it->second); it->second->image.Stretch(xm::Stretch::Uniform); } }); };
            p->onServe = [w = weak_from_this(), id, a, r] { if (auto s = w.lock()) s->windowOp(id, ".view", a, r); }; return true; }
        if (op == "pick.open") { auto p = std::make_shared<Pick>(); p->l = xc::ListView(); p->l.MinHeight(180); p->l.MaxHeight(320); p->l.SelectionMode(xc::ListViewSelectionMode::Single); xc::StackPanel s; xc::ProgressBar b; b.IsIndeterminate(true); s.Children().Append(b); s.Children().Append(p->l); p->d = xc::ContentDialog(); p->d.XamlRoot(shell.XamlRoot()); p->d.Title(box_value(hs(a["title"].str()))); p->d.Content(s); p->d.PrimaryButtonText(L"Conectar"); p->d.CloseButtonText(L"Cancelar"); p->d.DefaultButton(xc::ContentDialogButton::Primary); p->d.IsPrimaryButtonEnabled(false); p->l.SelectionChanged([d = p->d](wf::IInspectable const& l, auto&&) { d.IsPrimaryButtonEnabled(l.as<xc::ListView>().SelectedIndex() >= 0); }); picks[id] = p; std::weak_ptr<Pick> k = p; p->d.ShowAsync().Completed([k, r](auto const& o, auto&&) { auto p = k.lock(); if (!p) return; int i = p->l.SelectedIndex(); if (o.GetResults() == xc::ContentDialogResult::Primary && i >= 0 && i < (int)p->ids.size()) r("ok", "{\"id\":" + Json::quote(p->ids[i]) + "}", ""); else r("error", "{\"name\":\"AbortError\",\"message\":\"la persona canceló\"}", ""); }); return true; }
        auto it = picks.find(id); if (it == picks.end() || op[0] != '.') return false; auto p = it->second; if (op == ".items") { int s = p->l.SelectedIndex(); std::string was = s >= 0 && s < (int)p->ids.size() ? p->ids[s] : ""; p->ids.clear(); p->l.Items().Clear(); int at = -1; for (auto& x : a["items"].a) { if (x["id"].str() == was && !was.empty()) at = (int)p->ids.size(); p->ids.push_back(x["id"].str()); p->l.Items().Append(box_value(hs(x["text"].str()))); } p->l.SelectedIndex(at); } else if (op == ".close") { picks.erase(it); p->d.Hide(); } return true;
    }
    void fileDialog(const DialogRequest& r) override {
        std::vector<std::string> out; winrt::com_ptr<IFileDialog> d; if (SUCCEEDED(CoCreateInstance(r.kind == DialogRequest::Save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(d.put())))) {
            DWORD o = 0; d->GetOptions(&o); o |= FOS_FORCEFILESYSTEM; if (r.kind == DialogRequest::Folder) o |= FOS_PICKFOLDERS; if (r.multiple) o |= FOS_ALLOWMULTISELECT; d->SetOptions(o); if (!r.title.empty()) d->SetTitle(hs(r.title).c_str()); if (!r.name.empty()) d->SetFileName(hs(r.name).c_str()); std::wstring pat; for (auto& e : r.extensions) pat += (pat.empty() ? L"*." : L";*.") + std::wstring(hs(e)); if (!pat.empty() && r.kind != DialogRequest::Folder) { COMDLG_FILTERSPEC f{pat.c_str(), pat.c_str()}; d->SetFileTypes(1, &f); if (r.extensions.size()) d->SetDefaultExtension(hs(r.extensions[0]).c_str()); }
            if (SUCCEEDED(d->Show(hwnd))) { auto add = [&](IShellItem* it) { PWSTR p = nullptr; if (it && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out.push_back(us(hstring(p))); CoTaskMemFree(p); } }; if (r.kind == DialogRequest::Save) { winrt::com_ptr<IShellItem> it; d->GetResult(it.put()); add(it.get()); } else if (auto od = d.try_as<IFileOpenDialog>()) { winrt::com_ptr<IShellItemArray> a; od->GetResults(a.put()); DWORD n = 0; if (a) a->GetCount(&n); for (DWORD k = 0; k < n; k++) { winrt::com_ptr<IShellItem> it; a->GetItemAt(k, it.put()); add(it.get()); } } } }
        queue.TryEnqueue([w = weak_from_this(), t = r.token, out] { if (auto s = w.lock()) if (s->engine) s->engine->onDialog(t, out); });
    }
    void notify(const std::string& t, const std::string& b) override {
#if !defined(W2N_UWP_CHECK) && !defined(W2N_SDK11_CHECK)
        namespace n = winrt::Microsoft::Windows::AppNotifications; try { static bool reg = [] { n::AppNotificationManager::Default().Register(); return true; }(); (void)reg; n::Builder::AppNotificationBuilder k; k.AddText(hs(t)); k.AddText(hs(b)); n::AppNotificationManager::Default().Show(k.BuildNotification()); } catch (const winrt::hresult_error& e) { log("error", "notificación: " + us(e.message())); }
#endif
    }
    std::string clipboardGet() override { std::string r; if (!OpenClipboard(hwnd)) return r; if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) { r = us(hstring(p)); GlobalUnlock(h); } CloseClipboard(); return r; }
    void clipboardSet(const std::string& s) override { hstring w = hs(s); if (!OpenClipboard(hwnd)) return; EmptyClipboard(); if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) { memcpy(GlobalLock(g), w.c_str(), (w.size() + 1) * sizeof(wchar_t)); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); } CloseClipboard(); }
    void openUrl(const std::string& u) override { ShellExecuteW(hwnd, L"open", hs(u).c_str(), nullptr, nullptr, SW_SHOWNORMAL); } void openWindow(const std::string& p, const std::string& t, float w, float h) override { openWin(p, t, w, h); }
    std::string dataDir() override { wchar_t b[MAX_PATH]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH); std::string d = us(hstring(b, n)) + "\\" + gApp.manifest.id; std::replace(d.begin(), d.end(), '\\', '/'); return d; }
    void log(const std::string& l, const std::string& m) override { std::string s = l + ": " + m + "\n"; OutputDebugStringW(hs(s).c_str()); fputs(s.c_str(), stderr); }

    // ================================================================ eventos: se escuchan en la raíz, también los que ya manejó un control
    WinView* viewOf(const wf::IInspectable& src) { auto e = src.try_as<xaml::DependencyObject>(); while (e) { if (auto f = e.try_as<xc::Canvas>()) if (auto t = f.Tag()) { auto it = views.find(winrt::unbox_value_or<uint32_t>(t, 0)); if (it != views.end()) return it->second.get(); } e = xm::VisualTreeHelper::GetParent(e); } return nullptr; }
    static int mods() { return (GetKeyState(VK_SHIFT) < 0 ? 1 : 0) | (GetKeyState(VK_CONTROL) < 0 ? 2 : 0) | (GetKeyState(VK_MENU) < 0 ? 4 : 0) | (GetKeyState(VK_LWIN) < 0 ? 8 : 0); }
    struct Press { float x, y; bool moved = false; int clicks = 1; }; std::map<int, Press> pressed; ULONGLONG lastDown = 0; float lastX = 0, lastY = 0; int lastClicks = 0; uint64_t wheelStamp = 0;
    bool pointer(const char* type, const xi::PointerRoutedEventArgs& a) {
        if (!engine) return false; std::string t = type; WinView* v = viewOf(a.OriginalSource()); auto pt = a.GetCurrentPoint(root); auto r = pt.Position(), p = v ? a.GetCurrentPoint(v->root).Position() : r; auto k = pt.Properties(); int dev = (int)a.Pointer().PointerDeviceType(); PointerInfo pi; pi.kind = dev == 0 ? 1 : dev == 1 ? 2 : 0; pi.id = pi.kind == 0 ? 1 : (int)a.Pointer().PointerId() + 2; pi.mods = mods(); pi.pressure = k.Pressure();
        using U = W2N_NS(Input::PointerUpdateKind); auto u = k.PointerUpdateKind(); int b = u == U::RightButtonPressed || u == U::RightButtonReleased ? 2 : u == U::MiddleButtonPressed || u == U::MiddleButtonReleased ? 1 : 0; pi.buttons = (k.IsLeftButtonPressed() ? 1 : 0) | (k.IsRightButtonPressed() ? 2 : 0) | (k.IsMiddleButtonPressed() ? 4 : 0); auto it = pressed.find(pi.id);
        if (t == "down") { ULONGLONG now = GetTickCount64(); bool same = std::hypot(r.X - lastX, r.Y - lastY) < 6; lastClicks = same && now - lastDown < GetDoubleClickTime() ? lastClicks + 1 : 1; lastDown = now; lastX = r.X; lastY = r.Y; pressed[pi.id] = {r.X, r.Y, false, pi.clicks = lastClicks}; }
        else if (it != pressed.end()) { if (std::hypot(r.X - it->second.x, r.Y - it->second.y) > 8) it->second.moved = true; pi.clicks = pi.kind == 1 && it->second.moved ? 0 : it->second.clicks; if (t == "up" || t == "cancel") pressed.erase(it); } else if (t == "up" || t == "cancel") return false;  // PointerCaptureLost también llega después de soltar
        ViewId id = v ? v->id : 0; bool native = v && v->inner && !v->scroll && !v->text && !v->image; bool res = engine->onPointer(type, id, p.X, p.Y, r.X, r.Y, b, pi); if (engine) engine->flush(); if (t != "down" || !engine) { if (t == "up" && b == 2 && engine) engine->onPointer("contextmenu", id, p.X, p.Y, r.X, r.Y, 2, pi); return res; }
        auto alive = views.find(id); if (pi.kind == 1 && alive != views.end() && (res || engine->touchMode(id) == 1)) alive->second->root.CancelDirectManipulations();  // la página maneja el gesto: ScrollViewer no se desplaza
        if (!native) root.CapturePointer(a.Pointer()); return res;
    }
    void wheel(const xi::PointerRoutedEventArgs& a) {  // llega antes al contenido que a su ScrollViewer; cada evento se procesa una vez
        if (!engine) return; auto pt = a.GetCurrentPoint(root); if (pt.Timestamp() == wheelStamp) return; wheelStamp = pt.Timestamp(); WinView* v = viewOf(a.OriginalSource()); auto r = pt.Position(), p = v ? a.GetCurrentPoint(v->root).Position() : r; float d = -pt.Properties().MouseWheelDelta() / 120.f * 100; bool h = pt.Properties().IsHorizontalMouseWheel(); if (engine->onWheel(v ? v->id : 0, p.X, p.Y, r.X, r.Y, h ? -d : 0, h ? 0 : d, mods())) a.Handled(true);
    }
    static std::string keyName(winrt::Windows::System::VirtualKey k, bool shift) {
        using V = winrt::Windows::System::VirtualKey; switch (k) { case V::Enter: return "Enter"; case V::Escape: return "Escape"; case V::Tab: return "Tab"; case V::Back: return "Backspace"; case V::Delete: return "Delete"; case V::Up: return "ArrowUp"; case V::Down: return "ArrowDown"; case V::Left: return "ArrowLeft"; case V::Right: return "ArrowRight"; case V::Home: return "Home"; case V::End: return "End"; case V::PageUp: return "PageUp"; case V::PageDown: return "PageDown"; case V::Space: return " "; case V::Shift: return "Shift"; case V::Control: return "Control"; case V::Menu: return "Alt"; default: break; }
        if (k >= V::F1 && k <= V::F24) return "F" + std::to_string((int)k - (int)V::F1 + 1); BYTE st[256] = {}; if (shift) st[VK_SHIFT] = 0x80; if (GetKeyState(VK_CAPITAL) & 1) st[VK_CAPITAL] = 1; wchar_t w[8] = {}; int n = ToUnicode((UINT)k, MapVirtualKeyW((UINT)k, MAPVK_VK_TO_VSC), st, w, 8, 4); return n > 0 ? us(hstring(w, n)) : "";
    }
    bool key(const char* t, const xi::KeyRoutedEventArgs& a) { int m = mods(); std::string n = keyName(a.Key(), m & 1); return engine && !n.empty() && engine->onKey(t, n, m); }
    void start(const std::string& page, const std::string& title, float w, float h) {
        shell = xc::Grid(); xc::RowDefinition a, b; a.Height({0, xaml::GridUnitType::Auto}); b.Height({1, xaml::GridUnitType::Star}); shell.RowDefinitions().Append(a); shell.RowDefinitions().Append(b); root = xc::Canvas(); root.Background(xm::SolidColorBrush(winrt::Windows::UI::Color{0, 0, 0, 0})); lab = xc::Canvas(); lab.Opacity(0); lab.IsHitTestVisible(false); lab.Width(0); lab.Height(0); xc::Grid::SetRow(root, 1); xc::Grid::SetRow(lab, 1); shell.Children().Append(lab); sink = xc::ContentControl(); sink.IsTabStop(true); sink.UseSystemFocusVisuals(false); sink.Opacity(0); sink.IsHitTestVisible(false); sink.Width(1); sink.Height(1); sink.HorizontalAlignment(xaml::HorizontalAlignment::Left); sink.VerticalAlignment(xaml::VerticalAlignment::Top); xaml::Automation::AutomationProperties::SetAccessibilityView(sink, xaml::Automation::Peers::AccessibilityView::Raw); xc::Grid::SetRow(sink, 1); shell.Children().Append(sink); shell.Children().Append(root); window.Content(shell);
#ifndef W2N_UWP_CHECK
#ifndef W2N_SDK11_CHECK
        if (winrt::Microsoft::UI::Composition::SystemBackdrops::MicaController::IsSupported()) window.SystemBackdrop(xm::MicaBackdrop()); else
#endif
        shell.Background(brush(Color::system(SysColor::Canvas))); window.try_as<::IWindowNative>()->get_WindowHandle(&hwnd); size(w, h); if (!title.empty()) window.Title(hs(title)); window.Closed([k = shared_from_this()](auto&&, auto&&) { k->engine.reset(); gWindows.erase(std::remove(gWindows.begin(), gWindows.end(), k), gWindows.end()); });
#endif
        auto self = weak_from_this(); auto pe = [&](const xaml::RoutedEvent& ev, const char* t) { root.AddHandler(ev, box_value(xi::PointerEventHandler([self, t](auto&&, xi::PointerRoutedEventArgs const& a) { auto s = self.lock(); if (!s) return; safe("pointer", [&] { if (s->pointer(t, a) && !strcmp(t, "down")) a.Handled(true); }); })), true); };
        pe(xaml::UIElement::PointerPressedEvent(), "down"); pe(xaml::UIElement::PointerReleasedEvent(), "up"); pe(xaml::UIElement::PointerMovedEvent(), "move"); pe(xaml::UIElement::PointerCanceledEvent(), "cancel"); pe(xaml::UIElement::PointerCaptureLostEvent(), "cancel"); root.PointerWheelChanged([self](auto&&, xi::PointerRoutedEventArgs const& a) { if (auto s = self.lock()) safe("wheel", [&] { s->wheel(a); }); }); root.PointerExited([self](auto&&, auto&&) { if (auto s = self.lock()) if (s->engine) s->engine->onPointer("leave", 0, 0, 0, 0, 0, 0); });
        shell.PreviewKeyDown([self](auto&&, xi::KeyRoutedEventArgs const& a) { if (auto s = self.lock()) safe("keydown", [&] { if (s->key("keydown", a)) a.Handled(true); }); }); shell.PreviewKeyUp([self](auto&&, xi::KeyRoutedEventArgs const& a) { if (auto s = self.lock()) safe("keyup", [&] { s->key("keyup", a); }); });
        auto refresh = [self] { if (auto s = self.lock()) if (s->engine) { s->engine->onResize(); s->engine->flush(); } }; root.SizeChanged([self, refresh, page](auto&&, auto&&) { auto s = self.lock(); if (!s) return; if (!s->engine) { s->engine = std::make_unique<Engine>(*s, gApp.res, gApp.manifest); s->engine->load(page); s->engine->flush(); } else refresh(); }); shell.ActualThemeChanged([refresh](auto&&, auto&&) { refresh(); }); window.VisibilityChanged([self](auto&&, auto const& a) { if (auto s = self.lock()) if (s->engine) { s->engine->onVisibility(a.Visible()); s->engine->flush(); } }); window.Activate();
    }
};
static void openWin(const std::string& page, const std::string& title, float w, float h) {
    auto b = std::make_shared<WinBackend>();
#ifndef W2N_UWP_CHECK
    b->window = xaml::Window(); b->queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
#else
    b->window = xaml::Window::Current(); b->queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
#endif
    gWindows.push_back(b); b->start(page, title, w > 0 ? w : gApp.manifest.width, h > 0 ? h : gApp.manifest.height);
}
#ifndef W2N_UWP_CHECK
// Aplicación sin XAML compilado: entrega los tipos de WinUI con XamlControlsXamlMetaDataProvider.
struct App : xaml::ApplicationT<App, xaml::Markup::IXamlMetadataProvider> {
    xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider provider;
    App() { UnhandledException([](auto&&, xaml::UnhandledExceptionEventArgs const& e) { report("error no controlado", us(e.Message()), e.Exception()); }); }
    void OnLaunched(xaml::LaunchActivatedEventArgs const&) { Resources().MergedDictionaries().Append(xc::XamlControlsResources()); openWin(gApp.page, "", 0, 0); }
    xaml::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const& t) { return provider.GetXamlType(t); } xaml::Markup::IXamlType GetXamlType(hstring const& n) { return provider.GetXamlType(n); } winrt::com_array<xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions() { return provider.GetXmlnsDefinitions(); }
};
int w2n::runNativeApp(AppConfig cfg) {
    gApp = cfg; winrt_throw_hresult_handler = onThrow; winrt::init_apartment(winrt::apartment_type::single_threaded); HRESULT hr = MddBootstrapInitialize2(WINDOWSAPPSDK_RELEASE_MAJORMINOR, WINDOWSAPPSDK_RELEASE_VERSION_TAG_W, PACKAGE_VERSION{WINDOWSAPPSDK_RUNTIME_VERSION_UINT64}, MddBootstrapInitializeOptions_OnNoMatch_ShowUI); if (FAILED(hr)) { fprintf(stderr, "w2n: falta Windows App Runtime (0x%08lx)\n", (unsigned long)hr); return 1; }
    AddVectoredExceptionHandler(1, onCrash); xaml::Application::Start([](auto&&) { winrt::make<App>(); }); MddBootstrapShutdown(); return 0;
}
#else
int w2n::runNativeApp(AppConfig cfg) { gApp = cfg; openWin(cfg.page, "", 0, 0); return 0; }
#endif
