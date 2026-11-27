#include <cstdlib>
#include <cstdio>
#include <vector>

#include "app/decoder.h"
#include "check.h"
#include "tests/h264_encoder.h"

using namespace wcu;

namespace {

std::vector<Nv12Frame> DecodeAll(H264Decoder& decoder, const test::Encoded& stream) {
    std::vector<Nv12Frame> out;
    CHECK(decoder.Configure(stream.config));
    for (const VideoFrame& frame : stream.frames) CHECK(decoder.Decode(frame, out));
    return out;
}

bool Near(uint8_t value, int expected) { return std::abs(int(value) - expected) <= 4; }

void Check(const std::vector<Nv12Frame>& out, uint32_t width, uint32_t height) {
    CHECK(out.size() >= 9);
    for (const Nv12Frame& frame : out) {
        CHECK(frame.width == width && frame.height == height);
        CHECK(frame.data.size() == size_t(width) * height * 3 / 2);
        if (frame.data.size() != size_t(width) * height * 3 / 2) return;
        CHECK(Near(frame.data[size_t(height / 2) * width + width / 2], 120));
        // Ultima fila: sin franjas verdes por el recorte de 1088 a 1080.
        for (uint32_t x = 0; x < width; x += 97) {
            CHECK(Near(frame.data[size_t(height - 1) * width + x], 120));
            CHECK(Near(frame.data[frame.data.size() - width + (x & ~1u)], 128));
        }
    }
}

void hd(H264Decoder& decoder) {
    Check(DecodeAll(decoder, test::EncodeSolid(1280, 720, 10, 120)), 1280, 720);
}

void full_hd_crop(H264Decoder& decoder) {
    Check(DecodeAll(decoder, test::EncodeSolid(1920, 1080, 10, 120)), 1920, 1080);
}

void uhd(H264Decoder& decoder) {
    Check(DecodeAll(decoder, test::EncodeSolid(3840, 2160, 10, 120)), 3840, 2160);
}

// El celular manda CONFIG vacio si los SPS/PPS van dentro de los fotogramas clave.
void config_without_csd(H264Decoder& decoder) {
    auto stream = test::EncodeSolid(1280, 720, 10, 120);
    if (!stream.frames.empty()) {
        auto& first = stream.frames[0].data;
        first.insert(first.begin(), stream.config.csd.begin(), stream.config.csd.end());
    }
    stream.config.csd.clear();
    Check(DecodeAll(decoder, stream), 1280, 720);
}

void garbage(H264Decoder& decoder) {
    const auto stream = test::EncodeSolid(1280, 720, 10, 120);
    CHECK(decoder.Configure(stream.config));
    std::vector<Nv12Frame> out;
    std::srand(7);
    for (int i = 0; i < 20; ++i) {
        VideoFrame noise{i, i % 5 == 0, std::vector<uint8_t>(4000)};
        for (uint8_t& b : noise.data) b = uint8_t(std::rand());
        decoder.Decode(noise, out);
    }
    decoder.Decode(VideoFrame{99, true, {}}, out);  // vacio
    CHECK(decoder.Configure(stream.config));
    out.clear();
    for (const VideoFrame& frame : stream.frames) decoder.Decode(frame, out);
    CHECK(!out.empty());
}

// Un buffer de 4K son 12 MB: se reutiliza en lugar de reservar uno por fotograma.
void reuses_recycled_buffers(H264Decoder& decoder) {
    const auto stream = test::EncodeSolid(1280, 720, 10, 120);
    CHECK(decoder.Configure(stream.config));
    std::vector<Nv12Frame> out;
    size_t next = 0;
    while (out.empty() && next < stream.frames.size()) decoder.Decode(stream.frames[next++], out);
    CHECK(!out.empty());
    if (out.empty()) return;
    const uint8_t* buffer = out[0].data.data();
    decoder.Recycle(out);
    CHECK(out.empty());
    while (out.empty() && next < stream.frames.size()) decoder.Decode(stream.frames[next++], out);
    CHECK(!out.empty() && out[0].data.data() == buffer);
    CHECK(!out.empty() && std::abs(int(out[0].data[360 * 1280 + 640]) - 120) <= 4);
}

void unconfigured() {
    auto decoder = H264Decoder::Create();
    CHECK(decoder != nullptr);
    if (!decoder) return;
    std::vector<Nv12Frame> out;
    CHECK(!decoder->Decode(VideoFrame{0, true, {1, 2, 3}}, out));
    CHECK(!decoder->Configure(VideoConfig{0, 0, 30, {}}));
}

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    try {
        unconfigured();
        if (auto decoder = H264Decoder::Create()) {
            hd(*decoder);
            full_hd_crop(*decoder);  // reconfigura el mismo objeto
            uhd(*decoder);
            config_without_csd(*decoder);
            garbage(*decoder);
            reuses_recycled_buffers(*decoder);
            std::printf("decodificacion por hardware: %s\n", decoder->Hardware() ? "si" : "no");
        } else {
            CHECK(false);
        }
    } catch (const winrt::hresult_error& e) {
        std::printf("excepcion 0x%08X\n", uint32_t(e.code()));
        CHECK(false);
    }
    MFShutdown();
    CoUninitialize();
    return check_result();
}
