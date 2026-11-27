// En segundo plano Windows aplica ahorro de energia y la decodificacion pasaba de 9 ms a
// 62 ms por fotograma: llegaban 30 fps y se mostraban 15.
#include <algorithm>
#include <cstdio>
#include <vector>

#include "app/decoder.h"
#include "app/performance.h"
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

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    opts_out_of_throttling();
    decodes_in_real_time();
    MFShutdown();
    CoUninitialize();
    return check_result();
}
