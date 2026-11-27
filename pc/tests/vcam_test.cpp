// Prueba la fuente de la camara virtual dentro del proceso, sin registrarla.
#include <windows.h>
#include <unknwn.h>

#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfvirtualcamera.h>

#include <winrt/base.h>

#include <algorithm>
#include <filesystem>
#include <vector>

#include "check.h"
#include "common/framebus.h"
#include "common/image.h"
#include "vcam/formats.h"
#include "vcam/frame_source.h"
#include "vcam/source.h"

using namespace wcu;
namespace fs = std::filesystem;

namespace {

fs::path TempFile(const char* name) {
    fs::path dir = fs::temp_directory_path() / ("wcu_vcam_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    fs::path file = dir / name;
    fs::remove(file);
    return file;
}

Nv12Frame Solid(uint32_t w, uint32_t h, uint8_t value) {
    Nv12Frame f;
    f.width = w;
    f.height = h;
    f.data.assign(size_t(w) * h * 3 / 2, value);
    return f;
}

bool Same(const VideoFormat& f, uint32_t w, uint32_t h, uint32_t fps) {
    return f.width == w && f.height == h && f.fps == fps;
}

void formats() {
    auto basic = ListFormats({1920, 1080, 30});
    CHECK(basic.size() == 3);
    if (basic.size() == 3) {
        CHECK(Same(basic[0], 1920, 1080, 30));
        CHECK(Same(basic[1], 1280, 720, 30));
        CHECK(Same(basic[2], 640, 480, 30));
    }
    auto full = ListFormats({3840, 2160, 60});
    CHECK(full.size() == 10);
    if (full.size() == 10) {
        CHECK(Same(full[0], 1920, 1080, 30));
        CHECK(Same(full[3], 2560, 1440, 30));
        CHECK(Same(full[4], 3840, 2160, 30));
        CHECK(Same(full[5], 1920, 1080, 60));
        CHECK(Same(full[9], 3840, 2160, 60));
    }
    CHECK(ListFormats({2560, 1440, 30}).size() == 4);
    CHECK(ListFormats({0, 0, 0}).size() == 3);
}

// Destino con relleno al final de cada fila, como entregan algunos buferes.
struct Target {
    uint32_t w, h, pitch;
    std::vector<uint8_t> bytes;
    Target(uint32_t width, uint32_t height)
        : w(width), h(height), pitch(width + 32), bytes(size_t(pitch) * height * 3 / 2, 7) {}
    void Render(FrameSource& source, uint64_t now) {
        source.Render(w, h, now, bytes.data(), bytes.data() + size_t(pitch) * h, long(pitch));
    }
    uint8_t Y(uint32_t x, uint32_t y) const { return bytes[size_t(y) * pitch + x]; }
    bool Matches(const Nv12Frame& f) const {
        for (uint32_t row = 0; row < h * 3 / 2; ++row)
            if (!std::equal(f.data.begin() + size_t(row) * w, f.data.begin() + size_t(row + 1) * w,
                            bytes.begin() + size_t(row) * pitch))
                return false;
        return true;
    }
    bool PaddingUntouched() const {
        for (uint32_t row = 0; row < h * 3 / 2; ++row)
            for (uint32_t x = w; x < pitch; ++x)
                if (bytes[size_t(row) * pitch + x] != 7) return false;
        return true;
    }
};

void frame_source() {
    auto path = TempFile("source.bin").wstring();
    FrameSource source(path);
    Nv12Frame placeholder;
    RenderPlaceholder(1280, 720, placeholder);

    Target target(1280, 720);
    target.Render(source, 1000);
    CHECK(target.Matches(placeholder));
    CHECK(target.PaddingUntouched());

    // El programa arranca despues: se reintenta abrir cada segundo.
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    CHECK(writer.has_value());
    if (!writer) return;
    Nv12Frame frame640 = Solid(640, 480, 100);
    CHECK(writer->Write(frame640.View(), 2100));
    target.Render(source, 2100);
    CHECK(target.Y(640, 360) == 100);
    CHECK(target.Y(0, 360) == 16);
    CHECK(target.PaddingUntouched());

    Nv12Frame exact = Solid(1280, 720, 55);
    CHECK(writer->Write(exact.View(), 2200));
    target.Render(source, 2200);
    CHECK(target.Matches(exact));

    // El programa muere: en menos de 2 s se ve "SIN SENAL".
    target.Render(source, 3500);
    CHECK(target.Matches(placeholder));
}

template <typename T>
bool Supports(IUnknown* object) {
    winrt::com_ptr<T> other;
    return SUCCEEDED(object->QueryInterface(__uuidof(T), other.put_void()));
}

winrt::com_ptr<IMFMediaEvent> NextEvent(IMFMediaEventGenerator* generator) {
    winrt::com_ptr<IMFMediaEvent> event;
    for (int i = 0; i < 400; ++i) {
        HRESULT hr = generator->GetEvent(MF_EVENT_FLAG_NO_WAIT, event.put());
        if (hr != MF_E_NO_EVENTS_AVAILABLE) break;
        Sleep(5);
    }
    return event;
}

MediaEventType TypeOf(const winrt::com_ptr<IMFMediaEvent>& event) {
    MediaEventType type = MEUnknown;
    if (event) event->GetType(&type);
    return type;
}

void media_source() {
    auto path = TempFile("media.bin").wstring();
    auto writer = FrameBusWriter::Create(path, {1920, 1080, 30});
    CHECK(writer.has_value());
    if (!writer) return;

    winrt::com_ptr<IMFActivate> activator = CreateActivator(path);
    CHECK(activator != nullptr);
    if (!activator) return;
    CHECK(Supports<IMFAttributes>(activator.get()));
    UINT32 associated = 0;
    CHECK(SUCCEEDED(activator->GetUINT32(MF_VIRTUALCAMERA_PROVIDE_ASSOCIATED_CAMERA_SOURCES, &associated)));

    winrt::com_ptr<IMFMediaSourceEx> source;
    CHECK(SUCCEEDED(activator->ActivateObject(__uuidof(IMFMediaSourceEx), source.put_void())));
    if (!source) return;
    CHECK(Supports<IMFMediaSource>(source.get()));
    CHECK(Supports<IMFMediaEventGenerator>(source.get()));
    CHECK(Supports<IMFAttributes>(source.get()));
    CHECK(Supports<IMFGetService>(source.get()));
    CHECK(Supports<IKsControl>(source.get()));
    CHECK(Supports<IMFSampleAllocatorControl>(source.get()));

    winrt::com_ptr<IMFAttributes> sourceAttributes;
    CHECK(SUCCEEDED(source->GetSourceAttributes(sourceAttributes.put())));
    winrt::com_ptr<IUnknown> profiles;
    CHECK(sourceAttributes && SUCCEEDED(sourceAttributes->GetUnknown(
              MF_DEVICEMFT_SENSORPROFILE_COLLECTION, __uuidof(IUnknown), profiles.put_void())));

    winrt::com_ptr<IMFAttributes> streamAttributes;
    CHECK(SUCCEEDED(source->GetStreamAttributes(0, streamAttributes.put())));
    if (streamAttributes) {
        GUID category{};
        UINT32 shared = 0;
        CHECK(SUCCEEDED(streamAttributes->GetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, &category)));
        CHECK(category == PINNAME_VIDEO_CAPTURE);
        CHECK(SUCCEEDED(streamAttributes->GetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, &shared)));
        CHECK(shared == 1);
    }

    winrt::com_ptr<IMFPresentationDescriptor> presentation;
    CHECK(SUCCEEDED(source->CreatePresentationDescriptor(presentation.put())));
    if (!presentation) return;
    DWORD streams = 0;
    presentation->GetStreamDescriptorCount(&streams);
    CHECK(streams == 1);
    BOOL selected = FALSE;
    winrt::com_ptr<IMFStreamDescriptor> descriptor;
    presentation->GetStreamDescriptorByIndex(0, &selected, descriptor.put());
    winrt::com_ptr<IMFMediaTypeHandler> handler;
    descriptor->GetMediaTypeHandler(handler.put());
    DWORD typeCount = 0;
    handler->GetMediaTypeCount(&typeCount);
    CHECK(typeCount == 3);

    winrt::com_ptr<IMFMediaType> type;
    CHECK(SUCCEEDED(handler->GetMediaTypeByIndex(0, type.put())));
    if (!type) return;
    GUID subtype{};
    UINT32 w = 0, h = 0, num = 0, den = 0;
    type->GetGUID(MF_MT_SUBTYPE, &subtype);
    MFGetAttributeSize(type.get(), MF_MT_FRAME_SIZE, &w, &h);
    MFGetAttributeRatio(type.get(), MF_MT_FRAME_RATE, &num, &den);
    CHECK(subtype == MFVideoFormat_NV12 && w == 1920 && h == 1080 && num == 30 && den == 1);

    type = nullptr;
    handler->GetMediaTypeByIndex(2, type.put());  // 640x480
    CHECK(SUCCEEDED(handler->SetCurrentMediaType(type.get())));

    winrt::com_ptr<IMFVideoSampleAllocator> allocator;
    CHECK(SUCCEEDED(MFCreateVideoSampleAllocatorEx(__uuidof(IMFVideoSampleAllocator), allocator.put_void())));
    auto control = source.as<IMFSampleAllocatorControl>();
    CHECK(SUCCEEDED(control->SetDefaultAllocator(0, allocator.get())));
    DWORD inputStream = 99;
    MFSampleAllocatorUsage usage{};
    CHECK(SUCCEEDED(control->GetAllocatorUsage(0, &inputStream, &usage)));
    CHECK(usage == MFSampleAllocatorUsage_UsesProvidedAllocator);

    presentation->SelectStream(0);
    PROPVARIANT start;
    PropVariantInit(&start);

    // La camara se enciende y apaga varias veces mientras la app la usa.
    for (int cycle = 0; cycle < 2; ++cycle) {
        CHECK(SUCCEEDED(source->Start(presentation.get(), nullptr, &start)));
        auto added = NextEvent(source.get());
        CHECK(TypeOf(added) == MENewStream);
        if (TypeOf(added) != MENewStream) return;
        PROPVARIANT value;
        PropVariantInit(&value);
        added->GetValue(&value);
        winrt::com_ptr<IMFMediaStream2> stream;
        CHECK(value.vt == VT_UNKNOWN &&
              SUCCEEDED(value.punkVal->QueryInterface(__uuidof(IMFMediaStream2), stream.put_void())));
        PropVariantClear(&value);
        if (!stream) return;
        CHECK(Supports<IMFMediaStream>(stream.get()));
        CHECK(Supports<IMFMediaEventGenerator>(stream.get()));
        CHECK(Supports<IKsControl>(stream.get()));
        CHECK(Supports<IMFAttributes>(stream.get()));
        CHECK(TypeOf(NextEvent(source.get())) == MESourceStarted);
        CHECK(TypeOf(NextEvent(stream.get())) == MEStreamStarted);
        MF_STREAM_STATE state{};
        stream->GetStreamState(&state);
        CHECK(state == MF_STREAM_STATE_RUNNING);

        Nv12Frame frame = Solid(640, 480, 100);
        CHECK(writer->Write(frame.View(), GetTickCount64()));

        winrt::com_ptr<IMFAttributes> token;
        MFCreateAttributes(token.put(), 0);
        const ULONGLONG begin = GetTickCount64();
        for (int i = 0; i < 15; ++i) CHECK(SUCCEEDED(stream->RequestSample(token.get())));
        int delivered = 0;
        LONGLONG previous = 0;
        for (int i = 0; i < 15; ++i) {
            auto event = NextEvent(stream.get());
            if (TypeOf(event) != MEMediaSample) break;
            ++delivered;
            PROPVARIANT sampleValue;
            PropVariantInit(&sampleValue);
            event->GetValue(&sampleValue);
            winrt::com_ptr<IMFSample> sample;
            if (sampleValue.vt == VT_UNKNOWN)
                sampleValue.punkVal->QueryInterface(__uuidof(IMFSample), sample.put_void());
            PropVariantClear(&sampleValue);
            CHECK(sample != nullptr);
            if (!sample) break;
            LONGLONG time = 0, duration = 0;
            sample->GetSampleTime(&time);
            sample->GetSampleDuration(&duration);
            CHECK(time > previous);
            CHECK(duration == 333333);
            previous = time;
            winrt::com_ptr<IUnknown> echoed;
            CHECK(SUCCEEDED(sample->GetUnknown(MFSampleExtension_Token, __uuidof(IUnknown), echoed.put_void())));
            if (i == 0) {
                winrt::com_ptr<IMFMediaBuffer> buffer;
                sample->GetBufferByIndex(0, buffer.put());
                auto buffer2d = buffer.as<IMF2DBuffer>();
                BYTE* scanline = nullptr;
                LONG pitch = 0;
                CHECK(SUCCEEDED(buffer2d->Lock2D(&scanline, &pitch)));
                if (scanline) {
                    CHECK(scanline[240 * pitch + 320] == 100);
                    buffer2d->Unlock2D();
                }
            }
        }
        const ULONGLONG elapsed = GetTickCount64() - begin;
        CHECK(delivered == 15);
        // 14 intervalos de 33 ms: ni de golpe ni a camara lenta.
        CHECK(elapsed >= 400 && elapsed <= 1200);

        CHECK(SUCCEEDED(stream->RequestSample(nullptr)));  // queda pendiente al parar
        CHECK(SUCCEEDED(source->Stop()));
        stream->GetStreamState(&state);
        CHECK(state == MF_STREAM_STATE_STOPPED);
        CHECK(TypeOf(NextEvent(source.get())) == MESourceStopped);
        // La muestra pendiente puede haber salido antes de parar.
        auto last = NextEvent(stream.get());
        if (TypeOf(last) == MEMediaSample) last = NextEvent(stream.get());
        CHECK(TypeOf(last) == MEStreamStopped);

        if (cycle == 1) {
            CHECK(SUCCEEDED(source->Shutdown()));
            CHECK(stream->RequestSample(nullptr) == MF_E_SHUTDOWN);
            winrt::com_ptr<IMFPresentationDescriptor> after;
            CHECK(source->CreatePresentationDescriptor(after.put()) == MF_E_SHUTDOWN);
        }
    }
    activator->DetachObject();
}

}  // namespace

int main() {
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    CHECK(SUCCEEDED(MFStartup(MF_VERSION)));
    formats();
    frame_source();
    media_source();
    MFShutdown();
    CoUninitialize();
    return check_result();
}
