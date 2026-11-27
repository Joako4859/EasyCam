// En segundo plano Windows aplica ahorro de energia y la decodificacion pasaba de 9 ms a
// 62 ms por fotograma: llegaban 30 fps y se mostraban 15.
#include <algorithm>
#include <cstdio>
#include <vector>

#include "app/decoder.h"
#include "app/performance.h"
#include "common/image.h"
#include "check.h"
#include "tests/h264_encoder.h"

using namespace wcu;

namespace {

constexpr ULONG kThrottles = PROCESS_POWER_THROTTLING_EXECUTION_SPEED |
                             PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;

// Pone el proceso como Windows deja a uno en segundo plano.
void SimulateBackground() {
    PROCESS_POWER_THROTTLING_STATE state{PROCESS_POWER_THROTTLING_CURRENT_VERSION, kThrottles,
                                         kThrottles};
    CHECK(SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state,
                                sizeof(state)));
}

void opts_out_of_throttling() {
    SimulateBackground();
    CHECK(KeepRealtimePerformance());
    PROCESS_POWER_THROTTLING_STATE state{PROCESS_POWER_THROTTLING_CURRENT_VERSION};
    CHECK(GetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state,
                                sizeof(state)));
    CHECK((state.ControlMask & kThrottles) == kThrottles);
    CHECK((state.StateMask & kThrottles) == 0);
}

void decodes_in_real_time() {
    const auto stream = test::EncodeSolid(1920, 1080, 60, 120);
    SimulateBackground();
    KeepRealtimePerformance();
    auto decoder = H264Decoder::Create();
    CHECK(decoder && decoder->Configure(stream.config));
    if (!decoder) return;
    LARGE_INTEGER frequency, begin, end;
    QueryPerformanceFrequency(&frequency);
    std::vector<double> times;
    std::vector<Nv12Frame> out;
    for (const VideoFrame& frame : stream.frames) {
        out.clear();
        QueryPerformanceCounter(&begin);
        CHECK(decoder->Decode(frame, out));
        QueryPerformanceCounter(&end);
        times.push_back((end.QuadPart - begin.QuadPart) * 1000.0 / frequency.QuadPart);
        Sleep(33);
    }
    std::sort(times.begin(), times.end());
    const double median = times[times.size() / 2];
    std::printf("decodificar 1080p, mediana %.1f ms\n", median);
    CHECK(median < 25.0);  // a 30 fps hay 33 ms por fotograma
}

// En 4K, girar o reflejar tardaba 14 a 18 ms por fotograma: sumado a decodificar y copiar
// no cabia en los 33 ms y se descartaban fotogramas.
void transforms_4k_in_time() {
    KeepRealtimePerformance();
    Nv12Frame source, out;
    RenderTestPattern(3840, 2160, 3, source);
    LARGE_INTEGER frequency, begin, end;
    QueryPerformanceFrequency(&frequency);
    struct Case { const char* name; Rotation rotation; bool mirror; double limit; };
    const Case cases[] = {{"espejo", Rotation::R0, true, 7}, {"180", Rotation::R180, false, 7},
                          {"90", Rotation::R90, false, 13}, {"270 espejo", Rotation::R270, true, 13}};
    for (const Case& c : cases) {
        std::vector<double> times;
        for (int i = 0; i < 21; ++i) {
            QueryPerformanceCounter(&begin);
            Transform(source.View(), c.rotation, c.mirror, out);
            QueryPerformanceCounter(&end);
            times.push_back((end.QuadPart - begin.QuadPart) * 1000.0 / frequency.QuadPart);
        }
        std::sort(times.begin(), times.end());
        // El minimo mide el coste propio sin lo que reste otro programa abierto.
        std::printf("4K %s: mediana %.1f ms\n", c.name, times[times.size() / 2]);
        CHECK(times.front() < c.limit);
    }
}

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    opts_out_of_throttling();
    decodes_in_real_time();
    transforms_4k_in_time();
    MFShutdown();
    CoUninitialize();
    return check_result();
}
