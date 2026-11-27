#include "app/decoder.h"

#include <d3d11_4.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfobjects.h>
#include <wmcodecdsp.h>

#include <cstring>

namespace wcu {

std::unique_ptr<H264Decoder> H264Decoder::Create() {
    std::unique_ptr<H264Decoder> decoder(new H264Decoder());
    winrt::com_ptr<IMFTransform> probe;
    if (FAILED(CoCreateInstance(CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMFTransform), probe.put_void())))
        return nullptr;

    // Sin tarjeta compatible se decodifica por software.
    const UINT flags = D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    if (SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0,
                                    D3D11_SDK_VERSION, decoder->device_.put(), nullptr, nullptr))) {
        if (auto threads = decoder->device_.try_as<ID3D11Multithread>())
            threads->SetMultithreadProtected(TRUE);
        UINT token = 0;
        if (FAILED(MFCreateDXGIDeviceManager(&token, decoder->manager_.put())) ||
            FAILED(decoder->manager_->ResetDevice(decoder->device_.get(), token)))
            decoder->manager_ = nullptr;
    }
    return decoder;
}

bool H264Decoder::Configure(const VideoConfig& config) {
    transform_ = nullptr;
    pendingCsd_.clear();
    if (config.width == 0 || config.height == 0) return false;
    if (manager_ && !hardwareFailed_ && Open(config, true)) return true;
    return Open(config, false);
}

bool H264Decoder::Open(const VideoConfig& config, bool useHardware) {
    transform_ = nullptr;
    winrt::com_ptr<IMFTransform> transform;
    if (FAILED(CoCreateInstance(CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IMFTransform), transform.put_void())))
        return false;

    winrt::com_ptr<IMFAttributes> attributes;
    if (SUCCEEDED(transform->GetAttributes(attributes.put()))) {
        attributes->SetUINT32(MF_LOW_LATENCY, TRUE);  // CODECAPI_AVLowLatencyMode
        if (useHardware) {
            if (!MFGetAttributeUINT32(attributes.get(), MF_SA_D3D11_AWARE, 0)) return false;
        }
    } else if (useHardware) {
        return false;
    }
    if (useHardware &&
        FAILED(transform->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,
                                         reinterpret_cast<ULONG_PTR>(manager_.get()))))
        return false;

    winrt::com_ptr<IMFMediaType> input;
    if (FAILED(MFCreateMediaType(input.put()))) return false;
    input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    MFSetAttributeSize(input.get(), MF_MT_FRAME_SIZE, config.width, config.height);
    MFSetAttributeRatio(input.get(), MF_MT_FRAME_RATE, config.fps ? config.fps : 30, 1);
    input->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_MixedInterlaceOrProgressive);
    if (FAILED(transform->SetInputType(0, input.get(), 0))) return false;

    transform_ = std::move(transform);
    hardware_ = useHardware;
    if (!SelectOutput()) {
        transform_ = nullptr;
        return false;
    }
    transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    pendingCsd_ = config.csd;
    return true;
}

bool H264Decoder::SelectOutput() {
    for (DWORD index = 0;; ++index) {
        winrt::com_ptr<IMFMediaType> type;
        if (FAILED(transform_->GetOutputAvailableType(0, index, type.put()))) return false;
        GUID subtype{};
        if (FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) || subtype != MFVideoFormat_NV12)
            continue;
        if (FAILED(transform_->SetOutputType(0, type.get(), 0))) return false;
        if (FAILED(MFGetAttributeSize(type.get(), MF_MT_FRAME_SIZE, &codedWidth_, &codedHeight_)))
            return false;
        left_ = top_ = 0;
        width_ = codedWidth_;
        height_ = codedHeight_;
        // 1080p se codifica como 1088: solo se entrega la zona visible.
        MFVideoArea area{};
        if (SUCCEEDED(type->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE,
                                    reinterpret_cast<UINT8*>(&area), sizeof(area), nullptr)) &&
            area.Area.cx > 0 && area.Area.cy > 0 &&
            uint32_t(area.OffsetX.value + area.Area.cx) <= codedWidth_ &&
            uint32_t(area.OffsetY.value + area.Area.cy) <= codedHeight_) {
            left_ = uint32_t(area.OffsetX.value) & ~1u;
            top_ = uint32_t(area.OffsetY.value) & ~1u;
            width_ = uint32_t(area.Area.cx);
            height_ = uint32_t(area.Area.cy);
        }
        width_ &= ~1u;
        height_ &= ~1u;
        return width_ != 0 && height_ != 0;
    }
}

bool H264Decoder::Decode(const VideoFrame& frame, std::vector<Nv12Frame>& out) {
    if (!transform_ || frame.data.empty()) return false;

    const size_t size = pendingCsd_.size() + frame.data.size();
    winrt::com_ptr<IMFSample> sample;
    winrt::com_ptr<IMFMediaBuffer> buffer;
    BYTE* target = nullptr;
    if (FAILED(MFCreateSample(sample.put())) ||
        FAILED(MFCreateMemoryBuffer(DWORD(size), buffer.put())) ||
        FAILED(buffer->Lock(&target, nullptr, nullptr)))
        return false;
    if (!pendingCsd_.empty()) std::memcpy(target, pendingCsd_.data(), pendingCsd_.size());
    std::memcpy(target + pendingCsd_.size(), frame.data.data(), frame.data.size());
    buffer->Unlock();
    buffer->SetCurrentLength(DWORD(size));
    sample->AddBuffer(buffer.get());
    sample->SetSampleTime(frame.ptsUs * 10);
    pendingCsd_.clear();

    HRESULT hr = transform_->ProcessInput(0, sample.get(), 0);
    if (hr == MF_E_NOTACCEPTING) {
        if (!Drain(out)) return false;
        hr = transform_->ProcessInput(0, sample.get(), 0);
    }
    if (FAILED(hr) || !Drain(out)) {
        if (hardware_) hardwareFailed_ = true;  // el siguiente intento va por software
        transform_ = nullptr;
        return false;
    }
    return true;
}

void H264Decoder::Recycle(std::vector<Nv12Frame>& frames) {
    for (Nv12Frame& frame : frames)
        if (spare_.size() < 4 && !frame.data.empty()) spare_.push_back(std::move(frame.data));
    frames.clear();
}

bool H264Decoder::Drain(std::vector<Nv12Frame>& out) {
    for (;;) {
        MFT_OUTPUT_STREAM_INFO info{};
        if (FAILED(transform_->GetOutputStreamInfo(0, &info))) return false;
        winrt::com_ptr<IMFSample> sample;
        if (!(info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                              MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) {
            winrt::com_ptr<IMFMediaBuffer> buffer;
            if (FAILED(MFCreateSample(sample.put())) ||
                FAILED(MFCreateAlignedMemoryBuffer(
                    info.cbSize, info.cbAlignment ? info.cbAlignment - 1 : 0, buffer.put())))
                return false;
            sample->AddBuffer(buffer.get());
        }
        MFT_OUTPUT_DATA_BUFFER data{0, sample.get(), 0, nullptr};
        DWORD status = 0;
        const HRESULT hr = transform_->ProcessOutput(0, 1, &data, &status);
        if (data.pEvents) data.pEvents->Release();
        // Si la muestra la puso el decodificador, hay que soltarla aqui.
        winrt::com_ptr<IMFSample> produced;
        if (!sample && data.pSample) produced.attach(data.pSample);

        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return true;
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
            if (!SelectOutput()) return false;
            continue;
        }
        if (FAILED(hr)) return false;
        Nv12Frame frame;
        if (!spare_.empty()) {
            frame.data = std::move(spare_.back());
            spare_.pop_back();
        }
        if (!Copy(sample ? sample.get() : produced.get(), frame)) return false;
        out.push_back(std::move(frame));
    }
}

bool H264Decoder::Copy(IMFSample* sample, Nv12Frame& frame) {
    if (!sample) return false;
    winrt::com_ptr<IMFMediaBuffer> buffer;
    if (FAILED(sample->GetBufferByIndex(0, buffer.put()))) return false;

    // Filas que separan el plano Y del UV dentro del bufer.
    uint32_t surfaceHeight = codedHeight_;
    if (auto dxgi = buffer.try_as<IMFDXGIBuffer>()) {
        winrt::com_ptr<ID3D11Texture2D> texture;
        if (SUCCEEDED(dxgi->GetResource(__uuidof(ID3D11Texture2D), texture.put_void()))) {
            D3D11_TEXTURE2D_DESC description{};
            texture->GetDesc(&description);
            surfaceHeight = description.Height;
        }
    }

    BYTE* scanline = nullptr;
    LONG pitch = 0;
    auto buffer2d = buffer.try_as<IMF2DBuffer>();
    if (buffer2d) {
        if (FAILED(buffer2d->Lock2D(&scanline, &pitch))) return false;
    } else {
        DWORD length = 0;
        if (FAILED(buffer->Lock(&scanline, nullptr, &length))) return false;
        pitch = LONG(codedWidth_);
        if (length < size_t(codedWidth_) * codedHeight_ * 3 / 2) {
            buffer->Unlock();
            return false;
        }
    }

    frame.width = width_;
    frame.height = height_;
    frame.data.resize(size_t(width_) * height_ * 3 / 2);
    uint8_t* destination = frame.data.data();
    const BYTE* y = scanline + ptrdiff_t(pitch) * top_ + left_;
    for (uint32_t row = 0; row < height_; ++row, destination += width_)
        std::memcpy(destination, y + ptrdiff_t(pitch) * row, width_);
    const BYTE* uv = scanline + ptrdiff_t(pitch) * surfaceHeight + ptrdiff_t(pitch) * (top_ / 2) + left_;
    for (uint32_t row = 0; row < height_ / 2; ++row, destination += width_)
        std::memcpy(destination, uv + ptrdiff_t(pitch) * row, width_);

    if (buffer2d)
        buffer2d->Unlock2D();
    else
        buffer->Unlock();
    return true;
}

}  // namespace wcu
