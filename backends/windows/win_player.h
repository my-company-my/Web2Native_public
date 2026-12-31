// Web2Native — reproductor de Windows: lo comparten win_sys.cpp (control) y winui_backend.cpp (vista).
#pragma once
#include <d3d11_4.h>
#include <inspectable.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <atomic>
#include <functional>
#include <map>
#include "win_surface.h"
#include "win_sys.h"
extern "C" HRESULT __stdcall CreateDirect3D11SurfaceFromDXGISurface(::IDXGISurface* s, ::IInspectable** o);
namespace w2n::win {
struct PlayerCore : std::enable_shared_from_this<PlayerCore> {
    winrt::Windows::Media::Playback::MediaPlayer p; SysReply r; std::atomic<bool> ready{false}, want{false}, dead{false}, fresh{false}; bool serving = false; double seek = -1; std::function<void()> onServe, onFrame; std::shared_ptr<Surface2D> last; winrt::com_ptr<ID3D11Device> dev; winrt::com_ptr<ID3D11DeviceContext> ctx; winrt::com_ptr<ID3D11Texture2D> tex, copy;
    void start(const winrt::Windows::Media::Core::MediaSource& src); void command(const std::string& c, const Json& a); void close(); std::shared_ptr<Surface2D> frame();
};
std::map<uint32_t, std::weak_ptr<PlayerCore>>& gPlayers();  // solo desde el hilo de la ventana
}  // namespace w2n::win
