// Decodificador H.264 de Windows en modo de baja latencia, por hardware si se puede.
#pragma once
#include <windows.h>
#include <unknwn.h>

#include <d3d11.h>
#include <mfidl.h>
#include <mftransform.h>
#include <winrt/base.h>

#include <memory>
#include <vector>

#include "common/framebus.h"
#include "common/protocol.h"

namespace wcu {

class H264Decoder {
public:
    // Requiere COM y Media Foundation iniciados.
    static std::unique_ptr<H264Decoder> Create();

    // Prepara una secuencia nueva; descarta lo que hubiera a medias.
    bool Configure(const VideoConfig& config);
    // Anade a out los fotogramas que salgan. false: error; hace falta Configure.
    bool Decode(const VideoFrame& frame, std::vector<Nv12Frame>& out);
    // Recupera los buferes de fotogramas ya usados para no reservar otros; vacia frames.
    void Recycle(std::vector<Nv12Frame>& frames);
    bool Hardware() const { return hardware_; }

private:
    H264Decoder() = default;
    bool Open(const VideoConfig& config, bool useHardware);
    bool SelectOutput();
    bool Drain(std::vector<Nv12Frame>& out);
    bool Copy(IMFSample* sample, Nv12Frame& frame);

    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<IMFDXGIDeviceManager> manager_;
    winrt::com_ptr<IMFTransform> transform_;
    std::vector<uint8_t> pendingCsd_;
    std::vector<std::vector<uint8_t>> spare_;
    uint32_t codedWidth_ = 0, codedHeight_ = 0;
    uint32_t left_ = 0, top_ = 0, width_ = 0, height_ = 0;  // zona visible
    bool hardware_ = false;
    bool hardwareFailed_ = false;
};

}  // namespace wcu
