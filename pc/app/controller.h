// Lo que el usuario elige en la ventana y lo que hay que pedir al celular. Sin interfaz.
#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/settings.h"

namespace wcu {

class Controller {
public:
    explicit Controller(Settings settings) : settings_(std::move(settings)) {}

    // Las funciones que devuelven StartRequest solo lo hacen si hay que enviarlo.
    std::optional<StartRequest> OnCaps(const Caps& caps);
    std::optional<StartRequest> SelectCamera(const std::string& id);
    std::optional<StartRequest> SelectSize(uint16_t width, uint16_t height);
    std::optional<StartRequest> SelectFps(uint8_t fps);
    std::optional<StartRequest> SelectBitrate(uint32_t bitsPerSecond);
    void SelectRotation(Rotation rotation) { settings_.rotation = rotation; }
    void SelectMirror(bool mirror) { settings_.mirror = mirror; }

    // Devuelven los controles completos, ajustados a la camara.
    Controls SetZoom(float zoom);
    Controls SetEv(int32_t ev);
    Controls SetFocusLocked(bool locked);
    Controls SetTorch(bool on);
    Controls CurrentControls() const;

    const Settings& settings() const { return settings_; }
    const Caps& caps() const { return caps_; }
    const CameraInfo* Camera() const;  // null hasta recibir las capacidades
    // La siguiente camara con modos, en circulo; vacio si no hay otra.
    std::optional<std::string> NextCamera() const;
    std::vector<std::pair<uint16_t, uint16_t>> Sizes() const;
    std::vector<uint8_t> Rates() const;  // para el tamano elegido
    // El celular ofrece mas de lo que la camara virtual se creo ofreciendo.
    bool NeedsRestart() const { return needsRestart_; }

private:
    std::optional<StartRequest> Apply(StartRequest request);
    bool Supports(uint16_t width, uint16_t height, uint8_t fps) const;
    void FitControls();

    Settings settings_;
    Caps caps_;
    std::optional<StartRequest> sent_;
    bool focusLocked_ = false;
    bool torch_ = false;  // nunca se guarda: la linterna no se enciende sola
    bool needsRestart_ = false;
};

}  // namespace wcu
