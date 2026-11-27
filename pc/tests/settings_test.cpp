#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "app/controller.h"
#include "app/settings.h"
#include "check.h"

using namespace wcu;
namespace fs = std::filesystem;

namespace {

fs::path TempFile(const char* name) {
    fs::path dir = fs::temp_directory_path() /
                   ("wcu_settings_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    fs::path file = dir / name;
    fs::remove(file);
    return file;
}

void Write(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

// Como el Moto G60s: trasera "0" hasta 4K, frontal "1" hasta 1080p.
const CameraInfo kRear{"0", 1, 1, 8, -12, 12, 0.5f, true, true,
                       {{640, 480, 30}, {1280, 720, 30}, {1920, 1080, 30}, {3840, 2160, 30}}};
const CameraInfo kFront{"1", 0, 1, 4, -6, 6, 0.5f, false, false,
                        {{640, 480, 30}, {1280, 720, 30}, {1920, 1080, 30}}};
const Caps kCaps{{kRear, kFront}};

void defaults_when_missing_or_garbage() {
    const Settings fresh;
    CHECK(LoadSettings(TempFile("missing.ini")) == fresh);
    const auto garbage = TempFile("garbage.ini");
    Write(garbage, std::string("\x00\x01\xff=\n=\nwidth=abc\nheight=-5\nfps=9999\nbitrate=\n"
                               "rotation=45\nmirror=quiza\nzoom=nan\nnada\n", 90));
    CHECK(LoadSettings(garbage) == fresh);
    CHECK(fresh.cameraId.empty() && fresh.width == 1920 && fresh.height == 1080);
    CHECK(fresh.fps == 30 && fresh.bitrate == 16000000 && !fresh.mirror);
    CHECK(fresh.limits.maxWidth == 1920 && fresh.limits.maxHeight == 1080 &&
          fresh.limits.maxFps == 30);
}

void round_trip() {
    Settings s;
    s.cameraId = "0";
    s.width = 3840;
    s.height = 2160;
    s.fps = 30;
    s.bitrate = 40000000;
    s.rotation = Rotation::R270;
    s.mirror = true;
    s.zoom = 2.5f;
    s.ev = -3;
    s.limits = {3840, 2160, 60};
    const auto path = TempFile("round.ini");
    fs::remove_all(path.parent_path() / "new");
    const auto nested = path.parent_path() / "new" / "settings.ini";
    SaveSettings(nested, s);  // crea la carpeta
    CHECK(LoadSettings(nested) == s);
    s.rotation = Rotation::R90;
    s.mirror = false;
    SaveSettings(nested, s);
    CHECK(LoadSettings(nested) == s);
    CHECK(DefaultSettingsPath().filename() == L"settings.ini");
}

void partial_file_keeps_the_rest() {
    const auto path = TempFile("partial.ini");
    Write(path, "mirror=1\r\nbitrate=999999999\r\nwidth=1280\r\nheight=720\r\n");
    const Settings s = LoadSettings(path);
    CHECK(s.mirror && s.width == 1280 && s.height == 720);
    CHECK(s.bitrate == 60000000);  // dentro de 4 a 60 Mbps
}

void bitrates() {
    CHECK(DefaultBitrate(640, 480, 30) == 8000000);
    CHECK(DefaultBitrate(1280, 720, 30) == 8000000);
    CHECK(DefaultBitrate(1920, 1080, 30) == 16000000);
    CHECK(DefaultBitrate(1920, 1080, 60) == 24000000);
    CHECK(DefaultBitrate(2560, 1440, 30) == 28000000);
    CHECK(DefaultBitrate(3840, 2160, 30) == 40000000);
}

bool Is(const std::optional<StartRequest>& r, const char* id, int w, int h, int fps) {
    return r && r->cameraId == id && r->width == w && r->height == h && r->fps == fps;
}

void choose_start() {
    Settings s;
    CHECK(Is(ChooseStart(s, kCaps), "1", 1920, 1080, 30));  // primera vez: frontal
    s.cameraId = "0";
    s.width = 3840;
    s.height = 2160;
    CHECK(Is(ChooseStart(s, kCaps), "0", 3840, 2160, 30));  // guardado
    s.cameraId = "1";
    CHECK(Is(ChooseStart(s, kCaps), "1", 1920, 1080, 30));  // el mayor que no supere
    s.cameraId = "9";
    s.width = 1280;
    s.height = 720;
    CHECK(Is(ChooseStart(s, kCaps), "1", 1280, 720, 30));  // camara ausente: frontal
    CHECK(Is(ChooseStart(s, Caps{{kRear}}), "0", 1280, 720, 30));  // sin frontal: la primera
    s.width = 320;
    s.height = 240;
    CHECK(Is(ChooseStart(s, kCaps), "1", 640, 480, 30));  // el menor disponible
    CameraInfo empty = kFront;
    empty.modes.clear();
    CHECK(!ChooseStart(s, Caps{{empty}}).has_value());
    CHECK(!ChooseStart(s, Caps{}).has_value());
    CHECK(Is(ChooseStart(s, Caps{{empty, kRear}}), "0", 640, 480, 30));
    s.bitrate = 20000000;
    CHECK(ChooseStart(s, kCaps)->bitrate == 20000000);
}

void controller_first_connection() {
    Controller c{Settings{}};
    CHECK(c.Camera() == nullptr && c.Sizes().empty() && c.Rates().empty());
    CHECK(!c.NeedsRestart());
    CHECK(Is(c.OnCaps(kCaps), "1", 1920, 1080, 30));
    CHECK(c.Camera() && c.Camera()->id == "1" && c.Sizes().size() == 3 && c.Rates().size() == 1);
    // La camara trasera llega a 4K: hay que reiniciar para ofrecerlo.
    CHECK(c.NeedsRestart());
    CHECK(c.settings().limits.maxWidth == 3840 && c.settings().limits.maxHeight == 2160);
    // Al reconectar, la sesion ya repite el pedido.
    CHECK(!c.OnCaps(kCaps).has_value());

    Controller known{c.settings()};
    known.OnCaps(kCaps);
    CHECK(!known.NeedsRestart());
}

void controller_choices() {
    Controller c{Settings{}};
    c.OnCaps(kCaps);
    auto r = c.SelectCamera("0");
    CHECK(Is(r, "0", 1920, 1080, 30));
    r = c.SelectSize(3840, 2160);
    CHECK(Is(r, "0", 3840, 2160, 30) && r->bitrate == 40000000);
    r = c.SelectBitrate(50000000);
    CHECK(r && r->bitrate == 50000000);
    CHECK(!c.SelectBitrate(50000000).has_value());  // sin cambios no se reinicia
    CHECK(c.SelectBitrate(1)->bitrate == 4000000);
    CHECK(!c.SelectSize(800, 600).has_value());
    CHECK(!c.SelectFps(60).has_value());
    CHECK(!c.SelectCamera("9").has_value());
    r = c.SelectCamera("1");  // la frontal no llega a 4K
    CHECK(Is(r, "1", 1920, 1080, 30) && r->bitrate == 16000000);
    c.SelectRotation(Rotation::R180);
    c.SelectMirror(true);
    CHECK(c.settings().rotation == Rotation::R180 && c.settings().mirror);
}

void controller_controls_follow_the_camera() {
    Controller c{Settings{}};
    c.OnCaps(kCaps);
    c.SelectCamera("0");
    c.SetZoom(6);
    c.SetEv(10);
    c.SetFocusLocked(true);
    CHECK((c.SetTorch(true) == Controls{6, 10, true, true}));
    c.SelectCamera("1");  // sin linterna ni enfoque fijo, zoom hasta 4
    CHECK((c.CurrentControls() == Controls{4, 6, false, false}));
    CHECK((c.SetTorch(true) == Controls{4, 6, false, false}));
    c.SelectCamera("0");
    CHECK(!c.CurrentControls().torch);  // no se enciende sola

    Settings saved;
    saved.zoom = 3;
    saved.ev = 2;
    Controller restored{saved};
    restored.OnCaps(kCaps);
    CHECK((restored.CurrentControls() == Controls{3, 2, false, false}));
}

}  // namespace

int main() {
    defaults_when_missing_or_garbage();
    round_trip();
    partial_file_keeps_the_rest();
    bitrates();
    choose_start();
    controller_first_connection();
    controller_choices();
    controller_controls_follow_the_camera();
    return check_result();
}
