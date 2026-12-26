// Web2Native — salida de sonido: AudioQueue (macOS, iOS), AAudio (Android) y WASAPI (Windows).
#include "audio.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
namespace w2n {
/** Sin salida de sonido, el audio corre con un reloj real y se descarta. Así currentTime avanza, como en Chromium. */
class NullSink : public AudioSink { public: AudioRender r; int sr; std::thread t; std::atomic<bool> quit{false}, on{false}; NullSink(int rate, AudioRender f) : r(std::move(f)), sr(rate ? rate : 48000) { t = std::thread([this] { std::vector<float> b(512 * 2); auto nx = std::chrono::steady_clock::now(); while (!quit) { nx += std::chrono::microseconds((int64_t)(512e6 / sr)); if (on) r(b.data(), 512); std::this_thread::sleep_until(nx); auto n = std::chrono::steady_clock::now(); if (n > nx + std::chrono::milliseconds(100)) nx = n; } }); } ~NullSink() override { quit = true; t.join(); } int rate() const override { return sr; } int channels() const override { return 2; } void start() override { on = true; } void stop() override { on = false; } };
}
#if defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
namespace w2n {
class QueueSink : public AudioSink {
public:
    AudioQueueRef q = nullptr; AudioQueueBufferRef b[3] = {}; AudioRender r; int sr; bool on = false; static constexpr int N = 512;
    QueueSink(int rate, AudioRender f) : r(std::move(f)), sr(rate ? rate : 48000) { AudioStreamBasicDescription d{}; d.mSampleRate = sr; d.mFormatID = kAudioFormatLinearPCM; d.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked; d.mBitsPerChannel = 32; d.mChannelsPerFrame = 2; d.mFramesPerPacket = 1; d.mBytesPerFrame = d.mBytesPerPacket = 8; if (AudioQueueNewOutput(&d, [](void* u, AudioQueueRef q, AudioQueueBufferRef b) { auto* s = (QueueSink*)u; s->r((float*)b->mAudioData, N); b->mAudioDataByteSize = N * 8; AudioQueueEnqueueBuffer(q, b, 0, nullptr); }, this, nullptr, nullptr, 0, &q)) { q = nullptr; return; } for (auto& x : b) AudioQueueAllocateBuffer(q, N * 8, &x); }
    ~QueueSink() override { if (q) { AudioQueueStop(q, true); AudioQueueDispose(q, true); } } int rate() const override { return sr; } int channels() const override { return 2; } double latency() const override { return 3. * N / sr; }
    void start() override { if (!q || on) return; on = true; if (!primed) { primed = true; for (auto x : b) { memset(x->mAudioData, 0, N * 8); x->mAudioDataByteSize = N * 8; AudioQueueEnqueueBuffer(q, x, 0, nullptr); } } AudioQueueStart(q, nullptr); } void stop() override { if (q && on) { on = false; AudioQueuePause(q); } } bool primed = false;
};
std::unique_ptr<AudioSink> makeAudioSink(int rate, AudioRender r) { auto s = std::make_unique<QueueSink>(rate, r); if (!s->q) return std::make_unique<NullSink>(rate, std::move(r)); return s; }
}
#elif defined(__ANDROID__)
#include <aaudio/AAudio.h>
namespace w2n {
class AaSink : public AudioSink {
public:
    AAudioStream* s = nullptr; AudioRender r; int sr = 48000, ch = 2;
    AaSink(int rate, AudioRender f) : r(std::move(f)) { AAudioStreamBuilder* b; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return; AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT); AAudioStreamBuilder_setChannelCount(b, 2); if (rate) AAudioStreamBuilder_setSampleRate(b, rate); AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY); AAudioStreamBuilder_setDataCallback(b, [](AAudioStream*, void* u, void* o, int32_t n) -> aaudio_data_callback_result_t { ((AaSink*)u)->r((float*)o, n); return AAUDIO_CALLBACK_RESULT_CONTINUE; }, this); if (AAudioStreamBuilder_openStream(b, &s) != AAUDIO_OK) s = nullptr; AAudioStreamBuilder_delete(b); if (s) { sr = AAudioStream_getSampleRate(s); ch = AAudioStream_getChannelCount(s); } }
    ~AaSink() override { if (s) { AAudioStream_requestStop(s); AAudioStream_close(s); } } int rate() const override { return sr; } int channels() const override { return ch; } double latency() const override { return s ? (double)AAudioStream_getBufferSizeInFrames(s) / sr : 0; } void start() override { if (s) AAudioStream_requestStart(s); } void stop() override { if (s) AAudioStream_requestPause(s); }
};
std::unique_ptr<AudioSink> makeAudioSink(int rate, AudioRender r) { auto s = std::make_unique<AaSink>(rate, r); if (!s->s) return std::make_unique<NullSink>(rate, std::move(r)); return s; }
}
#elif defined(_WIN32)
#include <windows.h>
#include <initguid.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
namespace w2n {
class WaSink : public AudioSink {
public:
    IAudioClient* c = nullptr; IAudioRenderClient* rc = nullptr; HANDLE ev = nullptr; AudioRender r; int sr; UINT32 size = 0; std::thread t; std::atomic<bool> quit{false}, on{false};
    WaSink(int rate, AudioRender f) : r(std::move(f)), sr(rate ? rate : 48000) { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); IMMDeviceEnumerator* e = nullptr; IMMDevice* d = nullptr; if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&e))) return; if (SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d))) { if (SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c))) { WAVEFORMATEX w{}; w.wFormatTag = 3; w.nChannels = 2; w.nSamplesPerSec = sr; w.wBitsPerSample = 32; w.nBlockAlign = 8; w.nAvgBytesPerSec = sr * 8; ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (FAILED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | 0x80000000 | 0x08000000, 200000, 0, &w, nullptr)) || FAILED(c->SetEventHandle(ev)) || FAILED(c->GetBufferSize(&size)) || FAILED(c->GetService(__uuidof(IAudioRenderClient), (void**)&rc))) { c->Release(); c = nullptr; } } d->Release(); } e->Release(); if (!c) return;
        t = std::thread([this] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); while (!quit) { WaitForSingleObject(ev, 50); if (!on) continue; UINT32 pad = 0; if (FAILED(c->GetCurrentPadding(&pad))) continue; UINT32 n = size - pad; BYTE* p; if (n && SUCCEEDED(rc->GetBuffer(n, &p))) { r((float*)p, (int)n); rc->ReleaseBuffer(n, 0); } } CoUninitialize(); }); }
    ~WaSink() override { quit = true; if (ev) SetEvent(ev); if (t.joinable()) t.join(); if (c) { c->Stop(); c->Release(); } if (rc) rc->Release(); if (ev) CloseHandle(ev); } int rate() const override { return sr; } int channels() const override { return 2; } double latency() const override { return (double)size / sr; } void start() override { if (c && !on.exchange(true)) c->Start(); } void stop() override { if (c && on.exchange(false)) c->Stop(); }
};
std::unique_ptr<AudioSink> makeAudioSink(int rate, AudioRender r) { auto s = std::make_unique<WaSink>(rate, r); if (!s->c) return std::make_unique<NullSink>(rate, std::move(r)); return s; }
}
#else
namespace w2n {
std::unique_ptr<AudioSink> makeAudioSink(int rate, AudioRender r) { return std::make_unique<NullSink>(rate, std::move(r)); }  // Linux: solo para pruebas
}
#endif
