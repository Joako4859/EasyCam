// Protocolo entre la app del celular y el programa de la PC. Ver protocol/PROTOCOL.md.
#pragma once
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace wcu {

constexpr uint16_t kProtocolVersion = 1;
constexpr uint32_t kMaxPayload = 8 * 1024 * 1024;

enum class MsgType : uint8_t {
    Hello = 1,
    Caps = 2,
    Start = 3,
    Stop = 4,
    Controls = 5,
    Keyframe = 6,
    Config = 7,
    Frame = 8,
    Status = 9,
};

struct Message {
    MsgType type{};
    std::vector<uint8_t> payload;
    bool operator==(const Message&) const = default;
};

std::vector<uint8_t> Encode(const Message& message);

// Separa en mensajes los bytes que van llegando. Los tipos desconocidos se descartan.
class MessageReader {
public:
    // false: llego una longitud imposible; hay que cerrar la conexion.
    bool Feed(std::span<const uint8_t> bytes);
    std::optional<Message> Next();

private:
    std::vector<uint8_t> buffer_;
    std::deque<Message> ready_;
    bool failed_ = false;
};

struct Hello {
    uint16_t version = kProtocolVersion;
    uint8_t role = 0;  // 1 celular, 2 PC
    bool operator==(const Hello&) const = default;
};

struct Mode {
    uint16_t width = 0, height = 0;
    uint8_t fps = 0;
    bool operator==(const Mode&) const = default;
};

struct CameraInfo {
    std::string id;
    uint8_t facing = 0;  // 0 frontal, 1 trasera, 2 externa
    float zoomMin = 1, zoomMax = 1;
    int32_t evMin = 0, evMax = 0;
    float evStep = 0;
    bool torch = false, focusLock = false;
    std::vector<Mode> modes;
    bool operator==(const CameraInfo&) const = default;
};

struct Caps {
    std::vector<CameraInfo> cameras;
    bool operator==(const Caps&) const = default;
};

struct StartRequest {
    std::string cameraId;
    uint16_t width = 0, height = 0;
    uint8_t fps = 0;
    uint32_t bitrate = 0;
    bool operator==(const StartRequest&) const = default;
};

struct Controls {
    float zoom = 1;
    int32_t ev = 0;
    bool focusLocked = false;
    bool torch = false;
    bool operator==(const Controls&) const = default;
};

struct VideoConfig {
    uint16_t width = 0, height = 0;
    uint8_t fps = 0;
    std::vector<uint8_t> csd;  // SPS/PPS en Annex B
    bool operator==(const VideoConfig&) const = default;
};

struct VideoFrame {
    int64_t ptsUs = 0;
    bool key = false;
    std::vector<uint8_t> data;  // Annex B
    bool operator==(const VideoFrame&) const = default;
};

struct Status {
    uint8_t code = 0;  // 1 camara, 2 codificador, 3 sin mediciones
    std::string text;
    bool operator==(const Status&) const = default;
};

Message ToMessage(const Hello& value);
Message ToMessage(const Caps& value);
Message ToMessage(const StartRequest& value);
Message ToMessage(const Controls& value);
Message ToMessage(const VideoConfig& value);
Message ToMessage(const VideoFrame& value);
Message ToMessage(const Status& value);

// Vacio si el tipo no corresponde o la carga esta incompleta o sobra.
template <class T>
std::optional<T> Parse(const Message& message);
template <> std::optional<Hello> Parse<Hello>(const Message&);
template <> std::optional<Caps> Parse<Caps>(const Message&);
template <> std::optional<StartRequest> Parse<StartRequest>(const Message&);
template <> std::optional<Controls> Parse<Controls>(const Message&);
template <> std::optional<VideoConfig> Parse<VideoConfig>(const Message&);
template <> std::optional<VideoFrame> Parse<VideoFrame>(const Message&);
template <> std::optional<Status> Parse<Status>(const Message&);

}  // namespace wcu
