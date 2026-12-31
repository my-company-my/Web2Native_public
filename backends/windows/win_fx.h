// Web2Native — filter, backdrop-filter, mix-blend-mode y clip-path en Windows con Composition. El sistema ejecuta los efectos de Direct2D en la GPU.
#pragma once
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Effects.h>
#include "../../core/effects.h"
// Interfaces de windows.graphics.effects.interop.h y windows.graphics.interop.h, declaradas aquí para no depender de la versión del SDK.
#ifdef _MSC_VER
#define W2N_IID(t, s, ...) 
#define W2N_COM(s) __declspec(uuid(s))
#else
#define W2N_IID(t, s, ...) __CRT_UUID_DECL(t, __VA_ARGS__)
#define W2N_COM(s)
#endif
struct W2N_COM("2FC57384-A068-44D7-A331-30982FCF7177") IW2nEffectInterop : ::IUnknown {
    virtual HRESULT __stdcall GetEffectId(GUID* id) = 0; virtual HRESULT __stdcall GetNamedPropertyMapping(LPCWSTR name, UINT* index, int* mapping) = 0; virtual HRESULT __stdcall GetPropertyCount(UINT* n) = 0; virtual HRESULT __stdcall GetProperty(UINT i, void** value) = 0; virtual HRESULT __stdcall GetSource(UINT i, void** source) = 0; virtual HRESULT __stdcall GetSourceCount(UINT* n) = 0; };
struct W2N_COM("0657AF73-53FD-47CF-84FF-C8492D2A80A3") IW2nGeometryInterop : ::IUnknown { virtual HRESULT __stdcall GetGeometry(ID2D1Geometry** g) = 0; virtual HRESULT __stdcall TryGetGeometryUsingFactory(ID2D1Factory* f, ID2D1Geometry** g) = 0; };
W2N_IID(IW2nEffectInterop, "", 0x2FC57384, 0xA068, 0x44D7, 0xA3, 0x31, 0x30, 0x98, 0x2F, 0xCF, 0x71, 0x77)
W2N_IID(IW2nGeometryInterop, "", 0x0657AF73, 0x53FD, 0x47CF, 0x84, 0xFF, 0xC8, 0x49, 0x2D, 0x2A, 0x80, 0xA3)
namespace w2n::win {
namespace ge = winrt::Windows::Graphics::Effects; namespace wfn = winrt::Windows::Foundation; using PV = wfn::PropertyValue;
struct Effect : winrt::implements<Effect, ge::IGraphicsEffect, ge::IGraphicsEffectSource, IW2nEffectInterop> {
    GUID id; std::vector<wfn::IInspectable> props; std::vector<ge::IGraphicsEffectSource> src; winrt::hstring name; Effect(const GUID& g, std::vector<wfn::IInspectable> p, std::vector<ge::IGraphicsEffectSource> s) : id(g), props(std::move(p)), src(std::move(s)) {}
    winrt::hstring Name() { return name; } void Name(const winrt::hstring& n) { name = n; }
    HRESULT __stdcall GetEffectId(GUID* g) noexcept override { *g = id; return S_OK; } HRESULT __stdcall GetNamedPropertyMapping(LPCWSTR, UINT*, int*) noexcept override { return E_INVALIDARG; } HRESULT __stdcall GetPropertyCount(UINT* n) noexcept override { *n = (UINT)props.size(); return S_OK; }
    HRESULT __stdcall GetProperty(UINT i, void** v) noexcept override { if (i >= props.size()) return E_INVALIDARG; *v = winrt::detach_abi(props[i].as<wfn::IPropertyValue>()); return S_OK; } HRESULT __stdcall GetSource(UINT i, void** s) noexcept override { if (i >= src.size()) return E_INVALIDARG; auto k = src[i]; *s = winrt::detach_abi(k); return S_OK; } HRESULT __stdcall GetSourceCount(UINT* n) noexcept override { *n = (UINT)src.size(); return S_OK; }
};
inline ge::IGraphicsEffect matrixFx(ge::IGraphicsEffectSource s, const float (&m)[20]) { float o[20]; for (int in = 0; in < 5; in++) for (int out = 0; out < 4; out++) o[in * 4 + out] = m[out * 5 + in]; return winrt::make<Effect>(CLSID_D2D1ColorMatrix, std::vector<wfn::IInspectable>{PV::CreateSingleArray(o), PV::CreateUInt32(1), PV::CreateBoolean(true)}, std::vector<ge::IGraphicsEffectSource>{s}).as<ge::IGraphicsEffect>(); }
inline ge::IGraphicsEffect blurFx(ge::IGraphicsEffectSource s, float sigma, bool hard) { return winrt::make<Effect>(CLSID_D2D1GaussianBlur, std::vector<wfn::IInspectable>{PV::CreateSingle(sigma), PV::CreateUInt32(1), PV::CreateUInt32(hard ? 1 : 0)}, std::vector<ge::IGraphicsEffectSource>{s}).as<ge::IGraphicsEffect>(); }
// Encadena las etapas de un filter. Devuelve la misma fuente si no hay ninguna.
inline ge::IGraphicsEffectSource filterFx(ge::IGraphicsEffectSource s, const std::vector<FilterStage>& st, bool hard) {
    for (auto& f : st) { if (f.color) s = matrixFx(s, f.m).as<ge::IGraphicsEffectSource>(); else if (f.blur > 0) s = blurFx(s, f.blur, hard).as<ge::IGraphicsEffectSource>(); else { float m[20] = {}; m[4] = f.drop.color.r / 255.f; m[9] = f.drop.color.g / 255.f; m[14] = f.drop.color.b / 255.f; m[18] = f.drop.color.a / 255.f; float t[6] = {1, 0, 0, 1, f.drop.x, f.drop.y}; auto d = winrt::make<Effect>(CLSID_D2D12DAffineTransform, std::vector<wfn::IInspectable>{PV::CreateUInt32(1), PV::CreateUInt32(0), PV::CreateSingleArray(t), PV::CreateSingle(0)}, std::vector<ge::IGraphicsEffectSource>{matrixFx(s, m).as<ge::IGraphicsEffectSource>()}).as<ge::IGraphicsEffectSource>(); if (f.drop.blur > 0) d = blurFx(d, f.drop.blur, false).as<ge::IGraphicsEffectSource>(); s = winrt::make<Effect>(CLSID_D2D1Composite, std::vector<wfn::IInspectable>{PV::CreateUInt32(0)}, std::vector<ge::IGraphicsEffectSource>{d, s}).as<ge::IGraphicsEffectSource>(); } } return s;
}
inline ge::IGraphicsEffectSource blendFx(ge::IGraphicsEffectSource back, ge::IGraphicsEffectSource front, MixBlend b) { static const uint32_t k[] = {0, 0, 1, 11, 2, 3, 9, 5, 13, 12, 18, 19, 20, 21, 22, 23, 10}; return winrt::make<Effect>(CLSID_D2D1Blend, std::vector<wfn::IInspectable>{PV::CreateUInt32(k[(int)b])}, std::vector<ge::IGraphicsEffectSource>{back, front}).as<ge::IGraphicsEffectSource>(); }
// Polígono de clip-path
struct Poly : winrt::implements<Poly, winrt::Windows::Graphics::IGeometrySource2D, IW2nGeometryInterop> {
    winrt::com_ptr<ID2D1PathGeometry> g; explicit Poly(const std::vector<float>& p) { static winrt::com_ptr<ID2D1Factory> f = [] { winrt::com_ptr<ID2D1Factory> x; winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory), nullptr, x.put_void())); return x; }(); winrt::check_hresult(f->CreatePathGeometry(g.put())); winrt::com_ptr<ID2D1GeometrySink> s; winrt::check_hresult(g->Open(s.put())); s->SetFillMode(D2D1_FILL_MODE_WINDING); s->BeginFigure({p[0], p[1]}, D2D1_FIGURE_BEGIN_FILLED); for (size_t i = 2; i + 1 < p.size(); i += 2) s->AddLine({p[i], p[i + 1]}); s->EndFigure(D2D1_FIGURE_END_CLOSED); winrt::check_hresult(s->Close()); }
    HRESULT __stdcall GetGeometry(ID2D1Geometry** o) noexcept override { g.as<ID2D1Geometry>().copy_to(o); return S_OK; } HRESULT __stdcall TryGetGeometryUsingFactory(ID2D1Factory*, ID2D1Geometry** o) noexcept override { *o = nullptr; return E_NOTIMPL; }
};
}  // namespace w2n::win
