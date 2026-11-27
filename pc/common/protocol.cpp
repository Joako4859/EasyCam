#include "common/protocol.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace wcu {
namespace {

constexpr size_t kHeaderBytes = 5;

class Writer {
public:
    explicit Writer(MsgType type) : message_{type, {}} {}

    void Unsigned(uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) message_.payload.push_back(uint8_t(value >> (8 * i)));
    }
    void U8(uint8_t v) { Unsigned(v, 1); }
    void U16(uint16_t v) { Unsigned(v, 2); }
    void U32(uint32_t v) { Unsigned(v, 4); }
    void I32(int32_t v) { Unsigned(uint32_t(v), 4); }
    void I64(int64_t v) { Unsigned(uint64_t(v), 8); }
    void F32(float v) { U32(std::bit_cast<uint32_t>(v)); }
    void Text(const std::string& text) {
        size_t length = std::min<size_t>(text.size(), 255);
        // Sin partir un caracter UTF-8.
        while (length < text.size() && length > 0 && (uint8_t(text[length]) & 0xC0) == 0x80)
            --length;
        U8(uint8_t(length));
        message_.payload.insert(message_.payload.end(), text.begin(), text.begin() + length);
    }
    void Raw(const std::vector<uint8_t>& bytes) {
        message_.payload.insert(message_.payload.end(), bytes.begin(), bytes.end());
    }
    Message Take() { return std::move(message_); }

private:
    Message message_;
};

// Lectura con comprobacion de limites: tras el primer fallo todo devuelve cero.
class Reader {
public:
    Reader(const Message& message, MsgType expected)
        : bytes_(message.payload), ok_(message.type == expected) {}

    uint64_t Unsigned(int count) {
        if (!Need(count)) return 0;
        uint64_t value = 0;
        for (int i = 0; i < count; ++i) value |= uint64_t(bytes_[position_++]) << (8 * i);
        return value;
    }
    uint8_t U8() { return uint8_t(Unsigned(1)); }
    uint16_t U16() { return uint16_t(Unsigned(2)); }
    uint32_t U32() { return uint32_t(Unsigned(4)); }
    int32_t I32() { return int32_t(U32()); }
    int64_t I64() { return int64_t(Unsigned(8)); }
    float F32() { return std::bit_cast<float>(U32()); }
    std::string Text() {
        const size_t length = U8();
        if (!Need(length)) return {};
        std::string text(bytes_.begin() + position_, bytes_.begin() + position_ + length);
        position_ += length;
        return text;
    }
    std::vector<uint8_t> Rest() {
        if (!ok_) return {};
        std::vector<uint8_t> rest(bytes_.begin() + position_, bytes_.end());
        position_ = bytes_.size();
        return rest;
    }
    bool Ok() const { return ok_; }

    template <class T>
    std::optional<T> Finish(T value) const {
        if (!ok_ || position_ != bytes_.size()) return std::nullopt;
        return value;
    }

private:
    bool Need(size_t count) {
        if (ok_ && bytes_.size() - position_ >= count) return true;
        ok_ = false;
        return false;
    }

    const std::vector<uint8_t>& bytes_;
    size_t position_ = 0;
    bool ok_;
};

}  // namespace

std::vector<uint8_t> Encode(const Message& message) {
    std::vector<uint8_t> bytes;
    bytes.reserve(kHeaderBytes + message.payload.size());
    const uint32_t length = uint32_t(message.payload.size());
    for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(length >> (8 * i)));
    bytes.push_back(uint8_t(message.type));
    bytes.insert(bytes.end(), message.payload.begin(), message.payload.end());
    return bytes;
}

bool MessageReader::Feed(std::span<const uint8_t> bytes) {
    if (failed_) return false;
    buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());

    size_t start = 0;
    while (buffer_.size() - start >= 4) {
        uint32_t length = 0;
        for (int i = 0; i < 4; ++i) length |= uint32_t(buffer_[start + i]) << (8 * i);
        if (length > kMaxPayload) {
            failed_ = true;
            buffer_.clear();
            return false;
        }
        if (buffer_.size() - start < kHeaderBytes + length) break;
        const uint8_t type = buffer_[start + 4];
        if (type >= uint8_t(MsgType::Hello) && type <= uint8_t(MsgType::Status)) {
            const auto first = buffer_.begin() + start + kHeaderBytes;
            ready_.push_back({MsgType(type), std::vector<uint8_t>(first, first + length)});
        }
        start += kHeaderBytes + length;
    }
    buffer_.erase(buffer_.begin(), buffer_.begin() + start);
    return true;
}

std::optional<Message> MessageReader::Next() {
    if (ready_.empty()) return std::nullopt;
    Message message = std::move(ready_.front());
    ready_.pop_front();
    return message;
}

Message ToMessage(const Hello& value) {
    Writer w(MsgType::Hello);
    w.U16(value.version);
    w.U8(value.role);
    return w.Take();
}

Message ToMessage(const Caps& value) {
    Writer w(MsgType::Caps);
    w.U8(uint8_t(value.cameras.size()));
    for (const CameraInfo& camera : value.cameras) {
        w.Text(camera.id);
        w.U8(camera.facing);
        w.F32(camera.zoomMin);
        w.F32(camera.zoomMax);
        w.I32(camera.evMin);
        w.I32(camera.evMax);
        w.F32(camera.evStep);
        w.U8(uint8_t((camera.torch ? 1 : 0) | (camera.focusLock ? 2 : 0)));
        w.U16(uint16_t(camera.modes.size()));
        for (const Mode& mode : camera.modes) {
            w.U16(mode.width);
            w.U16(mode.height);
            w.U8(mode.fps);
        }
    }
    return w.Take();
}

Message ToMessage(const StartRequest& value) {
    Writer w(MsgType::Start);
    w.Text(value.cameraId);
    w.U16(value.width);
    w.U16(value.height);
    w.U8(value.fps);
    w.U32(value.bitrate);
    return w.Take();
}

Message ToMessage(const Controls& value) {
    Writer w(MsgType::Controls);
    w.F32(value.zoom);
    w.I32(value.ev);
    w.U8(value.focusLocked ? 1 : 0);
    w.U8(value.torch ? 1 : 0);
    return w.Take();
}

Message ToMessage(const VideoConfig& value) {
    Writer w(MsgType::Config);
    w.U16(value.width);
    w.U16(value.height);
    w.U8(value.fps);
    w.Raw(value.csd);
    return w.Take();
}

Message ToMessage(const VideoFrame& value) {
    Writer w(MsgType::Frame);
    w.I64(value.ptsUs);
    w.U8(value.key ? 1 : 0);
    w.Raw(value.data);
    return w.Take();
}

Message ToMessage(const Status& value) {
    Writer w(MsgType::Status);
    w.U8(value.code);
    w.Text(value.text);
    return w.Take();
}

template <>
std::optional<Hello> Parse<Hello>(const Message& message) {
    Reader r(message, MsgType::Hello);
    Hello value;
    value.version = r.U16();
    value.role = r.U8();
    return r.Finish(value);
}

template <>
std::optional<Caps> Parse<Caps>(const Message& message) {
    Reader r(message, MsgType::Caps);
    Caps caps;
    const uint8_t cameras = r.U8();
    for (uint8_t i = 0; i < cameras && r.Ok(); ++i) {
        CameraInfo camera;
        camera.id = r.Text();
        camera.facing = r.U8();
        camera.zoomMin = r.F32();
        camera.zoomMax = r.F32();
        camera.evMin = r.I32();
        camera.evMax = r.I32();
        camera.evStep = r.F32();
        const uint8_t flags = r.U8();
        camera.torch = (flags & 1) != 0;
        camera.focusLock = (flags & 2) != 0;
        const uint16_t modes = r.U16();
        for (uint16_t m = 0; m < modes && r.Ok(); ++m) {
            Mode mode;
            mode.width = r.U16();
            mode.height = r.U16();
            mode.fps = r.U8();
            camera.modes.push_back(mode);
        }
        caps.cameras.push_back(std::move(camera));
    }
    return r.Finish(std::move(caps));
}

template <>
std::optional<StartRequest> Parse<StartRequest>(const Message& message) {
    Reader r(message, MsgType::Start);
    StartRequest value;
    value.cameraId = r.Text();
    value.width = r.U16();
    value.height = r.U16();
    value.fps = r.U8();
    value.bitrate = r.U32();
    return r.Finish(std::move(value));
}

template <>
std::optional<Controls> Parse<Controls>(const Message& message) {
    Reader r(message, MsgType::Controls);
    Controls value;
    value.zoom = r.F32();
    value.ev = r.I32();
    value.focusLocked = r.U8() != 0;
    value.torch = r.U8() != 0;
    return r.Finish(value);
}

template <>
std::optional<VideoConfig> Parse<VideoConfig>(const Message& message) {
    Reader r(message, MsgType::Config);
    VideoConfig value;
    value.width = r.U16();
    value.height = r.U16();
    value.fps = r.U8();
    value.csd = r.Rest();
    return r.Finish(std::move(value));
}

template <>
std::optional<VideoFrame> Parse<VideoFrame>(const Message& message) {
    Reader r(message, MsgType::Frame);
    VideoFrame value;
    value.ptsUs = r.I64();
    value.key = (r.U8() & 1) != 0;
    value.data = r.Rest();
    return r.Finish(std::move(value));
}

template <>
std::optional<Status> Parse<Status>(const Message& message) {
    Reader r(message, MsgType::Status);
    Status value;
    value.code = r.U8();
    value.text = r.Text();
    return r.Finish(std::move(value));
}

}  // namespace wcu
