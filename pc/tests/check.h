// Ayudante minimo de pruebas: CHECK anota fallos y check_result da el codigo de salida.
#pragma once
#include <cstdio>

// Las pruebas comparan constantes a proposito.
#pragma warning(disable : 4127)

inline int g_check_failures = 0;

#define CHECK(...)                                                                     \
    do {                                                                               \
        if (!(__VA_ARGS__)) {                                                          \
            std::printf("%s(%d): CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
            ++g_check_failures;                                                        \
        }                                                                              \
    } while (0)

inline int check_result() {
    if (g_check_failures != 0) {
        std::printf("%d failure(s)\n", g_check_failures);
        return 1;
    }
    return 0;
}
