#include "platform/AudioVolume.h"

#include <endpointvolume.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace {

// Base COM mínima: cuenta de referencias y QueryInterface para una interfaz.
template <class I>
struct Notifier : I {
  HWND wnd;
  UINT msg;
  std::atomic<ULONG> refs{1};
  Notifier(HWND w, UINT m) : wnd(w), msg(m) {}
  virtual ~Notifier() = default;
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG n = --refs;
    if (n == 0) delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (iid == __uuidof(IUnknown) || iid == __uuidof(I)) {
      *out = static_cast<I*>(this);
      AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  void post(WPARAM what) { PostMessageW(wnd, msg, what, 0); }
};

}  // namespace

// Cambio de volumen o de silencio (en un hilo de Windows): solo deja un mensaje.
struct AudioVolume::VolumeCallback : Notifier<IAudioEndpointVolumeCallback> {
  using Notifier::Notifier;
  HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
    post(AudioVolume::kVolume);
    return S_OK;
  }
};

// Dispositivos conectados, quitados o elegidos como predeterminados (en un hilo de Windows). Al conectar unos
// auriculares llegan varios avisos seguidos: se deja un solo mensaje hasta que se atiende (rebind).
struct AudioVolume::DeviceCallback : Notifier<IMMNotificationClient> {
  using Notifier::Notifier;
  std::atomic<bool> queued{false};
  void post(WPARAM what) {
    if (!queued.exchange(true)) Notifier::post(what);
  }
  HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
    post(AudioVolume::kDevices);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
    post(AudioVolume::kDevices);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {
    post(AudioVolume::kDevices);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
    if (flow == eRender && role == eConsole) post(AudioVolume::kDevices);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

AudioVolume::AudioVolume(HWND notifyWnd, UINT notifyMsg) : wnd_(notifyWnd), msg_(notifyMsg) {
  comInit_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices_)))) {
    devices_ = nullptr;
    return;
  }
  deviceCallback_ = new DeviceCallback(wnd_, msg_);
  if (FAILED(devices_->RegisterEndpointNotificationCallback(deviceCallback_))) {
    deviceCallback_->Release();
    deviceCallback_ = nullptr;
  }
  rebind();
}

AudioVolume::~AudioVolume() {
  unbind();
  if (devices_) {
    if (deviceCallback_) devices_->UnregisterEndpointNotificationCallback(deviceCallback_);
    devices_->Release();
  }
  if (deviceCallback_) deviceCallback_->Release();
  if (comInit_) CoUninitialize();
}

void AudioVolume::unbind() {
  if (endpoint_) {
    if (volumeCallback_) endpoint_->UnregisterControlChangeNotify(volumeCallback_);
    endpoint_->Release();
    endpoint_ = nullptr;
  }
  if (volumeCallback_) {
    volumeCallback_->Release();
    volumeCallback_ = nullptr;
  }
}

void AudioVolume::rebind() {
  if (deviceCallback_) deviceCallback_->queued = false;
  unbind();
  if (!devices_) return;
  IMMDevice* device = nullptr;
  if (FAILED(devices_->GetDefaultAudioEndpoint(eRender, eConsole, &device)) || !device) return;  // sin audio
  device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                   reinterpret_cast<void**>(&endpoint_));
  device->Release();
  if (!endpoint_) return;
  volumeCallback_ = new VolumeCallback(wnd_, msg_);
  if (FAILED(endpoint_->RegisterControlChangeNotify(volumeCallback_))) {
    volumeCallback_->Release();
    volumeCallback_ = nullptr;
  }
}

int AudioVolume::level() const {
  float v = 0;
  if (!endpoint_ || FAILED(endpoint_->GetMasterVolumeLevelScalar(&v))) return 0;
  return static_cast<int>(std::lround(v * 100));
}

bool AudioVolume::muted() const {
  BOOL m = FALSE;
  return endpoint_ && SUCCEEDED(endpoint_->GetMute(&m)) && m;
}

void AudioVolume::setLevel(int percent) {
  if (endpoint_) endpoint_->SetMasterVolumeLevelScalar(std::clamp(percent, 0, 100) / 100.f, nullptr);
}
