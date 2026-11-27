// El programa lleva el logo como icono, en todos los tamanos que usa Windows.
#include <windows.h>

#include <set>

#include "check.h"

int main() {
    HMODULE module = LoadLibraryExW(WCU_APP_EXE, nullptr, LOAD_LIBRARY_AS_DATAFILE);
    CHECK(module != nullptr);
    if (!module) return check_result();
    HRSRC found = FindResourceW(module, MAKEINTRESOURCEW(1), RT_GROUP_ICON);
    CHECK(found != nullptr);
    if (found) {
        const auto* bytes = static_cast<const BYTE*>(LockResource(LoadResource(module, found)));
        const DWORD size = SizeofResource(module, found);
        CHECK(bytes != nullptr && size >= 6);
        std::set<int> sizes;
        const int count = bytes[4] | (bytes[5] << 8);
        for (int i = 0; i < count && 6 + (i + 1) * 14 <= int(size); ++i) {
            const BYTE* entry = bytes + 6 + i * 14;
            const int width = entry[0] ? entry[0] : 256;
            const int height = entry[1] ? entry[1] : 256;
            CHECK(width == height);
            sizes.insert(width);
        }
        CHECK(sizes == std::set<int>{16, 24, 32, 48, 64, 128, 256});
    }
    FreeLibrary(module);
    return check_result();
}
