// Activador, fuente y flujo de la camara virtual. Estructura y atributos portados de
// VCamSample (c) Simon Mourier, licencia MIT; ver NOTICE.
#include "vcam/source.h"

#include <initguid.h>

#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfvirtualcamera.h>
#include <propvarutil.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "vcam/attributes.h"
#include "vcam/formats.h"
#include "vcam/frame_source.h"

// C++/WinRT no responde por las interfaces base de las interfaces COM clasicas.
namespace winrt {
template <>
inline bool is_guid_of<IMFMediaSourceEx>(guid const& id) noexcept {
    return is_guid_of<IMFMediaSourceEx, IMFMediaSource, IMFMediaEventGenerator>(id);
}
template <>
inline bool is_guid_of<IMFMediaStream2>(guid const& id) noexcept {
    return is_guid_of<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>(id);
}
template <>
inline bool is_guid_of<wcu::AttributesBase<IMFActivate>>(guid const& id) noexcept {
    return is_guid_of<IMFActivate, IMFAttributes>(id);
}
}  // namespace winrt

#define RETURN_IF_FAILED(expression)  \
    do {                              \
        const HRESULT hr_ = (expression); \
        if (FAILED(hr_)) return hr_;  \
    } while (0)

namespace wcu {
namespace {

HRESULT MakeMediaType(const VideoFormat& format, IMFMediaType** result) {
    winrt::com_ptr<IMFMediaType> type;
    RETURN_IF_FAILED(MFCreateMediaType(type.put()));
    const UINT32 bytes = format.width * format.height * 3 / 2;
    RETURN_IF_FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    RETURN_IF_FAILED(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12));
    RETURN_IF_FAILED(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
    RETURN_IF_FAILED(type->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE));
    RETURN_IF_FAILED(MFSetAttributeSize(type.get(), MF_MT_FRAME_SIZE, format.width, format.height));
    RETURN_IF_FAILED(type->SetUINT32(MF_MT_DEFAULT_STRIDE, format.width));
    RETURN_IF_FAILED(MFSetAttributeRatio(type.get(), MF_MT_FRAME_RATE, format.fps, 1));
    RETURN_IF_FAILED(MFSetAttributeRatio(type.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
    RETURN_IF_FAILED(type->SetUINT32(
        MF_MT_AVG_BITRATE, UINT32(std::min<uint64_t>(uint64_t(bytes) * 8 * format.fps, UINT32_MAX))));
    *result = type.detach();
    return S_OK;
}

// Entrega los fotogramas pedidos a ritmo constante desde un hilo propio.
class Pacer {
public:
    ~Pacer() { Stop(); }

    void Start(std::wstring busPath, VideoFormat format,
               winrt::com_ptr<IMFVideoSampleAllocator> allocator,
               winrt::com_ptr<IMFMediaEventQueue> events) {
        Stop();
        running_ = true;
        thread_ = std::thread([this, busPath = std::move(busPath), format,
                               allocator = std::move(allocator), events = std::move(events)] {
            Run(busPath, format, allocator.get(), events.get());
        });
    }

    void Request(IUnknown* token) {
        winrt::com_ptr<IUnknown> held;
        held.copy_from(token);
        {
            std::lock_guard lock(mutex_);
            pending_.push_back(std::move(held));
        }
        wake_.notify_one();
    }

    void Stop() {
        {
            std::lock_guard lock(mutex_);
            running_ = false;
        }
        wake_.notify_one();
        if (thread_.joinable()) thread_.join();
        pending_.clear();
    }

private:
    void Run(const std::wstring& busPath, VideoFormat format, IMFVideoSampleAllocator* allocator,
             IMFMediaEventQueue* events) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HANDLE timer = CreateWaitableTimerExW(
            nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        FrameSource source(busPath);
        const LONGLONG interval = 10'000'000 / format.fps;  // unidades de 100 ns
        LONGLONG next = MFGetSystemTime();

        for (;;) {
            winrt::com_ptr<IUnknown> token;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock, [this] { return !running_ || !pending_.empty(); });
                if (!running_) break;
                token = std::move(pending_.front());
                pending_.pop_front();
            }

            LONGLONG now = MFGetSystemTime();
            if (next < now - interval) next = now;
            if (next > now) {
                LARGE_INTEGER due;
                due.QuadPart = -(next - now);
                if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
                    WaitForSingleObject(timer, 1000);
                else
                    Sleep(DWORD((next - now) / 10'000));
            }
            next += interval;

            const HRESULT hr = Deliver(source, format, interval, allocator, events, token.get());
            if (FAILED(hr) && hr != MF_E_SAMPLEALLOCATOR_EMPTY) {
                events->QueueEventParamVar(MEError, GUID_NULL, hr, nullptr);
            } else if (hr == MF_E_SAMPLEALLOCATOR_EMPTY) {
                // La aplicacion aun no devolvio muestras: se reintenta el pedido.
                std::lock_guard lock(mutex_);
                pending_.push_front(std::move(token));
            }
        }
        if (timer) CloseHandle(timer);
        if (SUCCEEDED(com)) CoUninitialize();
    }

    static HRESULT Deliver(FrameSource& source, VideoFormat format, LONGLONG duration,
                           IMFVideoSampleAllocator* allocator, IMFMediaEventQueue* events,
                           IUnknown* token) {
        winrt::com_ptr<IMFSample> sample;
        RETURN_IF_FAILED(allocator->AllocateSample(sample.put()));
        winrt::com_ptr<IMFMediaBuffer> buffer;
        RETURN_IF_FAILED(sample->GetBufferByIndex(0, buffer.put()));
        auto buffer2d = buffer.try_as<IMF2DBuffer2>();
        if (!buffer2d) return E_NOINTERFACE;

        BYTE* scanline = nullptr;
        BYTE* start = nullptr;
        LONG pitch = 0;
        DWORD length = 0;
        RETURN_IF_FAILED(buffer2d->Lock2DSize(MF2DBuffer_LockFlags_Write, &scanline, &pitch,
                                              &start, &length));
        source.Render(format.width, format.height, GetTickCount64(), scanline,
                      scanline + ptrdiff_t(pitch) * format.height, pitch);
        RETURN_IF_FAILED(buffer2d->Unlock2D());
        RETURN_IF_FAILED(buffer->SetCurrentLength(format.width * format.height * 3 / 2));

        RETURN_IF_FAILED(sample->SetSampleTime(MFGetSystemTime()));
        RETURN_IF_FAILED(sample->SetSampleDuration(duration));
        if (token) RETURN_IF_FAILED(sample->SetUnknown(MFSampleExtension_Token, token));
        return events->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, sample.get());
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<winrt::com_ptr<IUnknown>> pending_;
    bool running_ = false;
    std::thread thread_;
};

struct MediaStream : winrt::implements<MediaStream, AttributesBase<IMFAttributes>,
                                       IMFMediaStream2, IKsControl> {
    HRESULT Initialize(IMFMediaSource* source, std::wstring busPath, BusLimits limits) {
        source_.copy_from(source);
        busPath_ = std::move(busPath);

        RETURN_IF_FAILED(SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, PINNAME_VIDEO_CAPTURE));
        RETURN_IF_FAILED(SetUINT32(MF_DEVICESTREAM_STREAM_ID, 0));
        RETURN_IF_FAILED(SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1));
        RETURN_IF_FAILED(SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES,
                                   MFFrameSourceTypes_Color));
        RETURN_IF_FAILED(MFCreateEventQueue(events_.put()));

        std::vector<winrt::com_ptr<IMFMediaType>> types;
        std::vector<IMFMediaType*> raw;
        for (const VideoFormat& format : ListFormats(limits)) {
            winrt::com_ptr<IMFMediaType> type;
            RETURN_IF_FAILED(MakeMediaType(format, type.put()));
            raw.push_back(type.get());
            types.push_back(std::move(type));
        }
        RETURN_IF_FAILED(MFCreateStreamDescriptor(0, DWORD(raw.size()), raw.data(),
                                                  descriptor_.put()));
        winrt::com_ptr<IMFMediaTypeHandler> handler;
        RETURN_IF_FAILED(descriptor_->GetMediaTypeHandler(handler.put()));
        return handler->SetCurrentMediaType(raw[0]);
    }

    HRESULT SetAllocator(IUnknown* allocator) {
        std::lock_guard lock(lock_);
        allocator_ = nullptr;
        RETURN_IF_FAILED(allocator->QueryInterface(__uuidof(IMFVideoSampleAllocatorEx),
                                                   allocator_.put_void()));
        if (d3d_) RETURN_IF_FAILED(allocator_->SetDirectXManager(d3d_.get()));
        return S_OK;
    }

    HRESULT SetD3DManager(IUnknown* manager) {
        std::lock_guard lock(lock_);
        d3d_.copy_from(manager);
        if (allocator_) RETURN_IF_FAILED(allocator_->SetDirectXManager(manager));
        return S_OK;
    }

    // type == null: usa el formato actual del descriptor.
    HRESULT Start(IMFMediaType* type) {
        std::lock_guard lock(lock_);
        if (!events_ || !allocator_ || !descriptor_) return MF_E_SHUTDOWN;

        winrt::com_ptr<IMFMediaType> chosen;
        if (type) {
            chosen.copy_from(type);
        } else {
            winrt::com_ptr<IMFMediaTypeHandler> handler;
            RETURN_IF_FAILED(descriptor_->GetMediaTypeHandler(handler.put()));
            RETURN_IF_FAILED(handler->GetCurrentMediaType(chosen.put()));
        }
        VideoFormat format{};
        UINT32 numerator = 0, denominator = 0;
        RETURN_IF_FAILED(MFGetAttributeSize(chosen.get(), MF_MT_FRAME_SIZE, &format.width,
                                            &format.height));
        RETURN_IF_FAILED(MFGetAttributeRatio(chosen.get(), MF_MT_FRAME_RATE, &numerator,
                                             &denominator));
        format.fps = denominator ? (numerator + denominator / 2) / denominator : 30;
        if (format.fps == 0) format.fps = 30;

        pacer_.Stop();
        allocator_->UninitializeSampleAllocator();
        RETURN_IF_FAILED(allocator_->InitializeSampleAllocator(10, chosen.get()));
        RETURN_IF_FAILED(events_->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, nullptr));
        pacer_.Start(busPath_, format, allocator_.as<IMFVideoSampleAllocator>(), events_);
        state_ = MF_STREAM_STATE_RUNNING;
        return S_OK;
    }

    HRESULT Stop() {
        std::lock_guard lock(lock_);
        if (!events_ || !allocator_) return MF_E_SHUTDOWN;
        pacer_.Stop();
        RETURN_IF_FAILED(allocator_->UninitializeSampleAllocator());
        RETURN_IF_FAILED(events_->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr));
        state_ = MF_STREAM_STATE_STOPPED;
        return S_OK;
    }

    void Shutdown() {
        std::lock_guard lock(lock_);
        pacer_.Stop();
        if (events_) events_->Shutdown();
        events_ = nullptr;
        descriptor_ = nullptr;
        allocator_ = nullptr;
        d3d_ = nullptr;
        source_ = nullptr;
        state_ = MF_STREAM_STATE_STOPPED;
    }

    // IMFMediaEventGenerator. GetEvent puede bloquear: se llama sin el candado.
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state) override {
        auto events = Events();
        return events ? events->BeginGetEvent(callback, state) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event) override {
        auto events = Events();
        return events ? events->EndGetEvent(result, event) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP GetEvent(DWORD flags, IMFMediaEvent** event) override {
        auto events = Events();
        return events ? events->GetEvent(flags, event) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP QueueEvent(MediaEventType type, REFGUID extended, HRESULT status,
                            const PROPVARIANT* value) override {
        auto events = Events();
        return events ? events->QueueEventParamVar(type, extended, status, value)
                      : MF_E_SHUTDOWN;
    }

    // IMFMediaStream
    STDMETHODIMP GetMediaSource(IMFMediaSource** source) override {
        if (!source) return E_POINTER;
        *source = nullptr;
        std::lock_guard lock(lock_);
        if (!source_) return MF_E_SHUTDOWN;
        source_.copy_to(source);
        return S_OK;
    }
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor** descriptor) override {
        if (!descriptor) return E_POINTER;
        *descriptor = nullptr;
        std::lock_guard lock(lock_);
        if (!descriptor_) return MF_E_SHUTDOWN;
        descriptor_.copy_to(descriptor);
        return S_OK;
    }
    STDMETHODIMP RequestSample(IUnknown* token) override {
        std::lock_guard lock(lock_);
        if (!events_) return MF_E_SHUTDOWN;
        if (state_ != MF_STREAM_STATE_RUNNING) return MF_E_INVALIDREQUEST;
        pacer_.Request(token);
        return S_OK;
    }

    // IMFMediaStream2
    STDMETHODIMP SetStreamState(MF_STREAM_STATE value) override {
        MF_STREAM_STATE current;
        RETURN_IF_FAILED(GetStreamState(&current));
        if (current == value) return S_OK;
        switch (value) {
            case MF_STREAM_STATE_PAUSED: {
                std::lock_guard lock(lock_);
                if (state_ != MF_STREAM_STATE_RUNNING) return MF_E_INVALID_STATE_TRANSITION;
                state_ = value;
                return S_OK;
            }
            case MF_STREAM_STATE_RUNNING: return Start(nullptr);
            case MF_STREAM_STATE_STOPPED: return Stop();
            default: return MF_E_INVALID_STATE_TRANSITION;
        }
    }
    STDMETHODIMP GetStreamState(MF_STREAM_STATE* value) override {
        if (!value) return E_POINTER;
        std::lock_guard lock(lock_);
        *value = state_;
        return S_OK;
    }

    // IKsControl: no se expone ninguna propiedad.
    STDMETHODIMP_(NTSTATUS) KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP_(NTSTATUS) KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP_(NTSTATUS) KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }

private:
    winrt::com_ptr<IMFMediaEventQueue> Events() {
        std::lock_guard lock(lock_);
        return events_;
    }

    std::recursive_mutex lock_;
    MF_STREAM_STATE state_ = MF_STREAM_STATE_STOPPED;
    std::wstring busPath_;
    winrt::com_ptr<IMFMediaSource> source_;
    winrt::com_ptr<IMFMediaEventQueue> events_;
    winrt::com_ptr<IMFStreamDescriptor> descriptor_;
    winrt::com_ptr<IMFVideoSampleAllocatorEx> allocator_;
    winrt::com_ptr<IUnknown> d3d_;
    Pacer pacer_;
};

struct MediaSource : winrt::implements<MediaSource, AttributesBase<IMFAttributes>,
                                       IMFMediaSourceEx, IMFGetService, IKsControl,
                                       IMFSampleAllocatorControl> {
    HRESULT Initialize(IMFAttributes* attributes, const std::wstring& busPath) {
        if (attributes) RETURN_IF_FAILED(attributes->CopyAllItems(attributes_.get()));

        winrt::com_ptr<IMFSensorProfileCollection> collection;
        RETURN_IF_FAILED(MFCreateSensorProfileCollection(collection.put()));
        winrt::com_ptr<IMFSensorProfile> profile;
        RETURN_IF_FAILED(MFCreateSensorProfile(KSCAMERAPROFILE_Legacy, 0, nullptr, profile.put()));
        RETURN_IF_FAILED(profile->AddProfileFilter(0, L"((RES==;FRT<=30,1;SUT==))"));
        RETURN_IF_FAILED(collection->AddProfile(profile.get()));
        profile = nullptr;
        RETURN_IF_FAILED(
            MFCreateSensorProfile(KSCAMERAPROFILE_HighFrameRate, 0, nullptr, profile.put()));
        RETURN_IF_FAILED(profile->AddProfileFilter(0, L"((RES==;FRT>=60,1;SUT==))"));
        RETURN_IF_FAILED(collection->AddProfile(profile.get()));
        RETURN_IF_FAILED(SetUnknown(MF_DEVICEMFT_SENSORPROFILE_COLLECTION, collection.get()));

        FrameSource limits(busPath);
        stream_ = winrt::make_self<MediaStream>();
        RETURN_IF_FAILED(stream_->Initialize(this, busPath, limits.Limits(GetTickCount64())));

        winrt::com_ptr<IMFStreamDescriptor> descriptor;
        RETURN_IF_FAILED(stream_->GetStreamDescriptor(descriptor.put()));
        IMFStreamDescriptor* raw = descriptor.get();
        RETURN_IF_FAILED(MFCreatePresentationDescriptor(1, &raw, presentation_.put()));
        return MFCreateEventQueue(events_.put());
    }

    // IMFMediaEventGenerator
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state) override {
        auto events = Events();
        return events ? events->BeginGetEvent(callback, state) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event) override {
        auto events = Events();
        return events ? events->EndGetEvent(result, event) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP GetEvent(DWORD flags, IMFMediaEvent** event) override {
        auto events = Events();
        return events ? events->GetEvent(flags, event) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP QueueEvent(MediaEventType type, REFGUID extended, HRESULT status,
                            const PROPVARIANT* value) override {
        auto events = Events();
        return events ? events->QueueEventParamVar(type, extended, status, value)
                      : MF_E_SHUTDOWN;
    }

    // IMFMediaSource
    STDMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor** result) override {
        if (!result) return E_POINTER;
        *result = nullptr;
        std::lock_guard lock(lock_);
        return presentation_ ? presentation_->Clone(result) : MF_E_SHUTDOWN;
    }
    STDMETHODIMP GetCharacteristics(DWORD* characteristics) override {
        if (!characteristics) return E_POINTER;
        *characteristics = MFMEDIASOURCE_IS_LIVE;
        return S_OK;
    }
    STDMETHODIMP Pause() override { return MF_E_INVALID_STATE_TRANSITION; }
    STDMETHODIMP Shutdown() override {
        std::lock_guard lock(lock_);
        if (!events_) return MF_E_SHUTDOWN;
        events_->Shutdown();
        events_ = nullptr;
        if (stream_) stream_->Shutdown();
        presentation_ = nullptr;
        return S_OK;
    }
    STDMETHODIMP Start(IMFPresentationDescriptor* requested, const GUID* timeFormat,
                       const PROPVARIANT* position) override {
        if (!requested || !position) return E_POINTER;
        if (timeFormat && *timeFormat != GUID_NULL) return E_INVALIDARG;
        std::lock_guard lock(lock_);
        if (!events_ || !presentation_) return MF_E_SHUTDOWN;

        DWORD count = 0;
        RETURN_IF_FAILED(requested->GetStreamDescriptorCount(&count));
        if (count != 1) return E_INVALIDARG;
        BOOL selected = FALSE;
        winrt::com_ptr<IMFStreamDescriptor> descriptor;
        RETURN_IF_FAILED(requested->GetStreamDescriptorByIndex(0, &selected, descriptor.put()));

        BOOL wasSelected = FALSE;
        winrt::com_ptr<IMFStreamDescriptor> own;
        RETURN_IF_FAILED(presentation_->GetStreamDescriptorByIndex(0, &wasSelected, own.put()));
        MF_STREAM_STATE state;
        RETURN_IF_FAILED(stream_->GetStreamState(&state));
        wasSelected = state != MF_STREAM_STATE_STOPPED;

        if (selected) {
            RETURN_IF_FAILED(presentation_->SelectStream(0));
            winrt::com_ptr<IUnknown> unknown = stream_.as<IUnknown>();
            RETURN_IF_FAILED(events_->QueueEventParamUnk(
                wasSelected ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK, unknown.get()));
            winrt::com_ptr<IMFMediaTypeHandler> handler;
            winrt::com_ptr<IMFMediaType> type;
            RETURN_IF_FAILED(descriptor->GetMediaTypeHandler(handler.put()));
            RETURN_IF_FAILED(handler->GetCurrentMediaType(type.put()));
            RETURN_IF_FAILED(stream_->Start(type.get()));
        } else if (wasSelected) {
            RETURN_IF_FAILED(presentation_->DeselectStream(0));
            RETURN_IF_FAILED(stream_->Stop());
        }

        PROPVARIANT time;
        RETURN_IF_FAILED(InitPropVariantFromInt64(MFGetSystemTime(), &time));
        const HRESULT hr = events_->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, &time);
        PropVariantClear(&time);
        return hr;
    }
    STDMETHODIMP Stop() override {
        std::lock_guard lock(lock_);
        if (!events_ || !presentation_) return MF_E_SHUTDOWN;
        MF_STREAM_STATE state;
        RETURN_IF_FAILED(stream_->GetStreamState(&state));
        if (state != MF_STREAM_STATE_STOPPED) RETURN_IF_FAILED(stream_->Stop());
        RETURN_IF_FAILED(presentation_->DeselectStream(0));
        PROPVARIANT time;
        RETURN_IF_FAILED(InitPropVariantFromInt64(MFGetSystemTime(), &time));
        const HRESULT hr = events_->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, &time);
        PropVariantClear(&time);
        return hr;
    }

    // IMFMediaSourceEx
    STDMETHODIMP GetSourceAttributes(IMFAttributes** attributes) override {
        if (!attributes) return E_POINTER;
        return QueryInterface(__uuidof(IMFAttributes), reinterpret_cast<void**>(attributes));
    }
    STDMETHODIMP GetStreamAttributes(DWORD stream, IMFAttributes** attributes) override {
        if (!attributes) return E_POINTER;
        *attributes = nullptr;
        std::lock_guard lock(lock_);
        if (stream != 0 || !stream_) return E_FAIL;
        return stream_->QueryInterface(__uuidof(IMFAttributes),
                                       reinterpret_cast<void**>(attributes));
    }
    STDMETHODIMP SetD3DManager(IUnknown* manager) override {
        if (!manager) return E_POINTER;
        std::lock_guard lock(lock_);
        return stream_ ? stream_->SetD3DManager(manager) : MF_E_SHUTDOWN;
    }

    // IMFGetService
    STDMETHODIMP GetService(REFGUID, REFIID, LPVOID*) override { return MF_E_UNSUPPORTED_SERVICE; }

    // IMFSampleAllocatorControl
    STDMETHODIMP SetDefaultAllocator(DWORD stream, IUnknown* allocator) override {
        if (!allocator) return E_POINTER;
        std::lock_guard lock(lock_);
        if (stream != 0 || !stream_) return E_FAIL;
        return stream_->SetAllocator(allocator);
    }
    STDMETHODIMP GetAllocatorUsage(DWORD stream, DWORD* input,
                                   MFSampleAllocatorUsage* usage) override {
        if (!input || !usage) return E_POINTER;
        if (stream != 0) return E_FAIL;
        *input = stream;
        *usage = MFSampleAllocatorUsage_UsesProvidedAllocator;
        return S_OK;
    }

    // IKsControl
    STDMETHODIMP_(NTSTATUS) KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP_(NTSTATUS) KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }
    STDMETHODIMP_(NTSTATUS) KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override {
        return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
    }

private:
    winrt::com_ptr<IMFMediaEventQueue> Events() {
        std::lock_guard lock(lock_);
        return events_;
    }

    std::recursive_mutex lock_;
    winrt::com_ptr<MediaStream> stream_;
    winrt::com_ptr<IMFMediaEventQueue> events_;
    winrt::com_ptr<IMFPresentationDescriptor> presentation_;
};

struct Activator : winrt::implements<Activator, AttributesBase<IMFActivate>> {
    HRESULT Initialize(const std::wstring& busPath) {
        RETURN_IF_FAILED(SetUINT32(MF_VIRTUALCAMERA_PROVIDE_ASSOCIATED_CAMERA_SOURCES, 1));
        RETURN_IF_FAILED(SetGUID(MFT_TRANSFORM_CLSID_Attribute, kCameraClsid));
        busPath_ = busPath;
        return S_OK;
    }

    // IMFActivate. La fuente se crea al activarse, con los atributos que Windows
    // haya puesto hasta ese momento.
    STDMETHODIMP ActivateObject(REFIID riid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        try {
            std::lock_guard lock(lock_);
            if (!source_) {
                auto source = winrt::make_self<MediaSource>();
                RETURN_IF_FAILED(source->Initialize(this, busPath_));
                source_ = std::move(source);
            }
            return source_->QueryInterface(riid, object);
        } catch (...) {
            return winrt::to_hresult();
        }
    }
    STDMETHODIMP ShutdownObject() override { return S_OK; }
    STDMETHODIMP DetachObject() override {
        std::lock_guard lock(lock_);
        source_ = nullptr;
        return S_OK;
    }

private:
    std::mutex lock_;
    std::wstring busPath_;
    winrt::com_ptr<MediaSource> source_;
};

}  // namespace

winrt::com_ptr<IMFActivate> CreateActivator(const std::wstring& busPath) {
    try {
        auto activator = winrt::make_self<Activator>();
        if (FAILED(activator->Initialize(busPath))) return nullptr;
        return activator.as<IMFActivate>();
    } catch (...) {
        return nullptr;
    }
}

}  // namespace wcu
