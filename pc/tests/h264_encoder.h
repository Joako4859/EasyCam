// Ayudante de pruebas: codifica fotogramas lisos con el codificador H.264 de Windows.
#pragma once
#include <windows.h>
#include <unknwn.h>

#include <codecapi.h>
#include <strmif.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wmcodecdsp.h>

#include <winrt/base.h>

#include <vector>

#include "common/protocol.h"

namespace test {

struct Encoded {
    wcu::VideoConfig config;
    std::vector<wcu::VideoFrame> frames;
};

inline Encoded EncodeSolid(uint32_t width, uint32_t height, int count, uint8_t luma) {
    using winrt::check_hresult;
    winrt::com_ptr<IMFTransform> encoder;
    check_hresult(CoCreateInstance(CLSID_CMSH264EncoderMFT, nullptr, CLSCTX_INPROC_SERVER,
                                   __uuidof(IMFTransform), encoder.put_void()));
    if (auto api = encoder.try_as<ICodecAPI>()) {
        VARIANT value{};
        value.vt = VT_BOOL;
        value.boolVal = VARIANT_TRUE;
        api->SetValue(&CODECAPI_AVLowLatencyMode, &value);
        value.vt = VT_UI4;
        value.ulVal = 0;
        api->SetValue(&CODECAPI_AVEncMPVDefaultBPictureCount, &value);
    }

    auto makeType = [&](const GUID& subtype) {
        winrt::com_ptr<IMFMediaType> type;
        check_hresult(MFCreateMediaType(type.put()));
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, subtype);
        MFSetAttributeSize(type.get(), MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(type.get(), MF_MT_FRAME_RATE, 30, 1);
        type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        return type;
    };
    auto output = makeType(MFVideoFormat_H264);
    output->SetUINT32(MF_MT_AVG_BITRATE, 8'000'000);
    output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    check_hresult(encoder->SetOutputType(0, output.get(), 0));
    auto input = makeType(MFVideoFormat_NV12);
    check_hresult(encoder->SetInputType(0, input.get(), 0));

    check_hresult(encoder->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0));
    check_hresult(encoder->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0));

    Encoded result;
    result.config = {uint16_t(width), uint16_t(height), 30, {}};

    auto collect = [&] {
        for (;;) {
            MFT_OUTPUT_STREAM_INFO info{};
            check_hresult(encoder->GetOutputStreamInfo(0, &info));
            winrt::com_ptr<IMFSample> sample;
            winrt::com_ptr<IMFMediaBuffer> buffer;
            check_hresult(MFCreateSample(sample.put()));
            check_hresult(MFCreateMemoryBuffer(info.cbSize ? info.cbSize : width * height * 2,
                                               buffer.put()));
            sample->AddBuffer(buffer.get());
            MFT_OUTPUT_DATA_BUFFER data{0, sample.get(), 0, nullptr};
            DWORD status = 0;
            const HRESULT hr = encoder->ProcessOutput(0, 1, &data, &status);
            if (data.pEvents) data.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return;
            check_hresult(hr);
            winrt::com_ptr<IMFMediaBuffer> contiguous;
            check_hresult(sample->ConvertToContiguousBuffer(contiguous.put()));
            BYTE* bytes = nullptr;
            DWORD length = 0;
            check_hresult(contiguous->Lock(&bytes, nullptr, &length));
            wcu::VideoFrame frame;
            LONGLONG time = 0;
            sample->GetSampleTime(&time);
            frame.ptsUs = time / 10;
            frame.key = MFGetAttributeUINT32(sample.get(), MFSampleExtension_CleanPoint, 0) != 0;
            frame.data.assign(bytes, bytes + length);
            contiguous->Unlock();
            result.frames.push_back(std::move(frame));
        }
    };

    const uint32_t bytes = width * height * 3 / 2;
    for (int i = 0; i < count; ++i) {
        winrt::com_ptr<IMFSample> sample;
        winrt::com_ptr<IMFMediaBuffer> buffer;
        check_hresult(MFCreateSample(sample.put()));
        check_hresult(MFCreateMemoryBuffer(bytes, buffer.put()));
        BYTE* target = nullptr;
        check_hresult(buffer->Lock(&target, nullptr, nullptr));
        memset(target, luma, size_t(width) * height);
        memset(target + size_t(width) * height, 128, size_t(width) * height / 2);
        buffer->Unlock();
        buffer->SetCurrentLength(bytes);
        sample->AddBuffer(buffer.get());
        sample->SetSampleTime(i * 333333LL);
        sample->SetSampleDuration(333333);
        HRESULT hr = encoder->ProcessInput(0, sample.get(), 0);
        if (hr == MF_E_NOTACCEPTING) {
            collect();
            hr = encoder->ProcessInput(0, sample.get(), 0);
        }
        check_hresult(hr);
        collect();
    }
    check_hresult(encoder->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0));
    collect();

    winrt::com_ptr<IMFMediaType> current;
    if (SUCCEEDED(encoder->GetOutputCurrentType(0, current.put()))) {
        UINT32 size = 0;
        if (SUCCEEDED(current->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &size)) && size) {
            result.config.csd.resize(size);
            current->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, result.config.csd.data(), size, nullptr);
        }
    }
    return result;
}

}  // namespace test
