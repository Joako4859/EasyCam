#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "app/pipeline.h"
#include "check.h"
#include "tests/h264_encoder.h"

using namespace wcu;
namespace fs = std::filesystem;

namespace {

std::wstring BusPath() {
    fs::path dir = fs::temp_directory_path() /
                   ("wcu_pipeline_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    return (dir / "frames.bin").wstring();
}

// Espera a que en el bus haya un fotograma de ese tamano.
bool WaitFor(FrameBusReader& reader, uint32_t width, uint32_t height, Nv12Frame& out) {
    for (int i = 0; i < 600; ++i) {
        if (reader.ReadLatest(out, GetTickCount64(), 60000) && out.width == width &&
            out.height == height)
            return true;
        Sleep(5);
    }
    return false;
}

void Feed(Pipeline& pipeline, const test::Encoded& stream) {
    for (const VideoFrame& frame : stream.frames) {
        pipeline.OnFrame(frame);
        Sleep(33);
    }
}

void decodes_transforms_and_changes_resolution() {
    auto writer = FrameBusWriter::Create(BusPath(), {3840, 2160, 30});
    auto reader = FrameBusReader::Open(BusPath());
    CHECK(writer && reader);
    if (!writer || !reader) return;
    std::atomic<int> keyRequests{0};
    std::atomic<int> previews{0};
    Pipeline pipeline(*writer, [&] { ++keyRequests; });
    pipeline.SetPreview([&](const Nv12Frame&) { ++previews; });

    const auto hd = test::EncodeSolid(1280, 720, 10, 120);
    pipeline.OnConfig(hd.config);
    Feed(pipeline, hd);
    Nv12Frame out;
    CHECK(WaitFor(*reader, 1280, 720, out));
    CHECK(!out.data.empty() && std::abs(int(out.data[360 * 1280 + 640]) - 120) <= 4);
    CHECK(previews >= 8);
    const Stats stats = pipeline.TakeStats();
    CHECK(stats.fps > 5 && stats.mbps > 0);

    pipeline.SetTransform(Rotation::R90, true);
    pipeline.OnConfig(hd.config);
    Feed(pipeline, hd);
    CHECK(WaitFor(*reader, 720, 1280, out));

    pipeline.SetTransform(Rotation::R0, false);
    const auto full = test::EncodeSolid(1920, 1080, 10, 120);
    pipeline.OnConfig(full.config);
    Feed(pipeline, full);
    CHECK(WaitFor(*reader, 1920, 1080, out));
    CHECK(keyRequests == 0);
}

void falls_behind_then_asks_for_a_keyframe() {
    auto writer = FrameBusWriter::Create(BusPath(), {1920, 1080, 30});
    CHECK(writer.has_value());
    if (!writer) return;
    std::atomic<int> keyRequests{0};
    std::atomic<bool> stall{true};
    std::atomic<int> previews{0};
    const auto hd = test::EncodeSolid(1280, 720, 10, 120);
    {
        Pipeline pipeline(*writer, [&] { ++keyRequests; });
        pipeline.SetPreview([&](const Nv12Frame&) {
            ++previews;
            while (stall) Sleep(5);
        });
        pipeline.OnConfig(hd.config);
        pipeline.OnFrame(hd.frames[0]);
        for (int i = 0; i < 400 && previews == 0; ++i) Sleep(5);
        for (int i = 0; i < 10; ++i) pipeline.OnFrame(hd.frames[1]);
        CHECK(keyRequests == 1);
        CHECK(pipeline.TakeStats().dropped >= 4);
        stall = false;
    }
}

void broken_stream_asks_for_a_keyframe_and_recovers() {
    auto writer = FrameBusWriter::Create(BusPath(), {1920, 1080, 30});
    auto reader = FrameBusReader::Open(BusPath());
    CHECK(writer && reader);
    if (!writer || !reader) return;
    std::atomic<int> keyRequests{0};
    Pipeline pipeline(*writer, [&] { ++keyRequests; });
    // Un fotograma sin configuracion previa o sin ser clave no se decodifica.
    const auto hd = test::EncodeSolid(1280, 720, 10, 120);
    pipeline.OnFrame(hd.frames[1]);
    pipeline.OnConfig(VideoConfig{0, 0, 30, {}});  // configuracion imposible
    pipeline.OnFrame(hd.frames[0]);
    for (int i = 0; i < 200 && keyRequests == 0; ++i) Sleep(5);
    CHECK(keyRequests >= 1);
    pipeline.OnConfig(hd.config);
    Feed(pipeline, hd);
    Nv12Frame out;
    CHECK(WaitFor(*reader, 1280, 720, out));
}

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    try {
        decodes_transforms_and_changes_resolution();
        falls_behind_then_asks_for_a_keyframe();
        broken_stream_asks_for_a_keyframe_and_recovers();
    } catch (const winrt::hresult_error& e) {
        std::printf("excepcion 0x%08X\n", uint32_t(e.code()));
        CHECK(false);
    }
    MFShutdown();
    CoUninitialize();
    return check_result();
}
