#pragma once
// Volumen general (altavoz predeterminado) con Core Audio. Solo se crea si el monitor muestra el volumen: carga el
// audio de Windows (COM). No consulta nada periódicamente: Windows avisa de cada cambio de volumen y de cada
// dispositivo conectado, quitado o elegido como predeterminado, y entonces se envía `notifyMsg` a `notifyWnd`
// (desde otro hilo) con wParam = kVolume o kDevices. Con kDevices, quien lo recibe llama a rebind().
#include <windows.h>

class AudioVolume {
 public:
  static constexpr WPARAM kVolume = 0, kDevices = 1;

  AudioVolume(HWND notifyWnd, UINT notifyMsg);
  ~AudioVolume();
  AudioVolume(const AudioVolume&) = delete;
  AudioVolume& operator=(const AudioVolume&) = delete;

  bool ok() const { return devices_ != nullptr; }        // el audio de Windows está disponible
  bool hasDevice() const { return endpoint_ != nullptr; }  // hay un altavoz o auriculares predeterminados
  int level() const;  // 0..100
  bool muted() const;
  void setLevel(int percent);
  void rebind();  // vuelve a buscar el dispositivo predeterminado (en el hilo de la interfaz)

 private:
  struct VolumeCallback;
  struct DeviceCallback;
  void unbind();

  HWND wnd_;
  UINT msg_;
  bool comInit_ = false;
  struct IMMDeviceEnumerator* devices_ = nullptr;
  struct IAudioEndpointVolume* endpoint_ = nullptr;
  VolumeCallback* volumeCallback_ = nullptr;
  DeviceCallback* deviceCallback_ = nullptr;
};
