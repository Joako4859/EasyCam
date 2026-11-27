// La ventana del programa: vista previa, controles y estado.
#pragma once
#include <filesystem>

namespace wcu {

inline constexpr wchar_t kWindowClass[] = L"WebcamUsbWindow";

// Requiere COM y Media Foundation iniciados. Vuelve al cerrar la ventana.
int RunWindow(const std::filesystem::path& adb);

}  // namespace wcu
