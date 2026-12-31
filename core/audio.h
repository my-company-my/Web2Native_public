// Web2Native — Web Audio. El grafo se calcula en C++ en bloques de 128 muestras; la plataforma solo recibe las muestras.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "js.h"
#include "pcm.h"
namespace w2n {
struct WebHost;
// Salida de sonido. render(out, cuadros) llena muestras intercaladas y se llama desde el hilo de audio.
struct AudioSink { virtual ~AudioSink() = default; virtual int rate() const = 0; virtual int channels() const = 0; virtual void start() = 0; virtual void stop() = 0; virtual double latency() const { return .02; } };
using AudioRender = std::function<void(float* out, int frames)>;
std::unique_ptr<AudioSink> makeAudioSink(int wantedRate, AudioRender r);          // core/audio_out.cpp. wantedRate 0: la del dispositivo. Sin salida de sonido: un reloj real que descarta el audio
struct AudioData { int rate = 0; std::vector<std::vector<float>> ch; };
bool decodeWav(const uint8_t* p, size_t n, AudioData& out); void resample(AudioData& a, int rate);
struct AudioGraph;
class AudioHost {
public:
    using Event = std::function<void(uint32_t ctx, const char* kind, uint32_t node, std::string data)>;  // desde cualquier hilo
    AudioHost(std::shared_ptr<WebHost> h, std::string js, Event ev); ~AudioHost();
    JsVal op(int code, std::vector<JsVal>& a); std::shared_ptr<PcmHub> hub = std::make_shared<PcmHub>(); std::function<bool(const uint8_t*, size_t, AudioData&)> decode;  // decode: formatos del sistema (MP3, AAC…)
private:
    std::shared_ptr<WebHost> host_; std::string js_; Event ev_; std::map<uint32_t, std::shared_ptr<AudioGraph>> g_; std::map<uint32_t, std::shared_ptr<AudioData>> buf_; std::map<uint32_t, std::shared_ptr<void>> waves_; uint32_t next_ = 1;
};
}  // namespace w2n
