#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "check.h"
#include "common/protocol.h"

using namespace wcu;
using Bytes = std::vector<uint8_t>;

namespace {

Bytes Vector(const char* name) {
    std::ifstream file(std::string(WCU_VECTORS) + "/" + name + ".hex");
    Bytes bytes;
    std::string pair;
    while (file >> pair) bytes.push_back(uint8_t(std::stoul(pair, nullptr, 16)));
    return bytes;
}

Message Decode(const Bytes& bytes) {
    MessageReader reader;
    CHECK(reader.Feed(bytes));
    auto message = reader.Next();
    CHECK(message.has_value());
    CHECK(!reader.Next().has_value());
    return message.value_or(Message{});
}

const Hello kHello{1, 1};
const StartRequest kStart{"1", 1920, 1080, 30, 16000000};
const Controls kControls{2.0f, -2, true, false};
const Caps kCaps{{CameraInfo{"0", 0, 1.0f, 8.0f, -12, 12, 0.5f, false, true,
                             {Mode{1920, 1080, 30}, Mode{1280, 720, 60}}}}};
const VideoConfig kConfig{1280, 720, 30, {0, 0, 0, 1, 0x67}};
const VideoFrame kFrame{1000000, true, {0, 0, 0, 1, 0x65}};
const Status kStatus{3, "sin"};

template <class T>
void Vectored(const char* name, const T& value, MsgType type) {
    const Bytes expected = Vector(name);
    CHECK(!expected.empty());
    CHECK(Encode(ToMessage(value)) == expected);
    const Message message = Decode(expected);
    CHECK(message.type == type);
    const auto parsed = Parse<T>(message);
    CHECK(parsed.has_value());
    CHECK(parsed && *parsed == value);
}

void vectors() {
    Vectored("hello_phone", kHello, MsgType::Hello);
    Vectored("start", kStart, MsgType::Start);
    Vectored("controls", kControls, MsgType::Controls);
    Vectored("caps", kCaps, MsgType::Caps);
    Vectored("config", kConfig, MsgType::Config);
    Vectored("frame", kFrame, MsgType::Frame);
    Vectored("status", kStatus, MsgType::Status);
    CHECK(Encode({MsgType::Stop, {}}) == Bytes{0, 0, 0, 0, 4});
    CHECK(Encode({MsgType::Keyframe, {}}) == Bytes{0, 0, 0, 0, 6});
}

void byte_by_byte() {
    const Bytes bytes = Vector("start");
    MessageReader reader;
    for (size_t i = 0; i + 1 < bytes.size(); ++i) {
        CHECK(reader.Feed({&bytes[i], 1}));
        CHECK(!reader.Next().has_value());
    }
    CHECK(reader.Feed({&bytes.back(), 1}));
    auto message = reader.Next();
    CHECK(message && Parse<StartRequest>(*message) == kStart);
    CHECK(!reader.Next().has_value());
}

void two_in_one() {
    Bytes both = Vector("hello_phone");
    const Bytes second = Vector("controls");
    both.insert(both.end(), second.begin(), second.end());
    MessageReader reader;
    CHECK(reader.Feed(both));
    auto first = reader.Next();
    auto next = reader.Next();
    CHECK(first && first->type == MsgType::Hello);
    CHECK(next && next->type == MsgType::Controls);
    CHECK(!reader.Next().has_value());
}

void oversize() {
    MessageReader reader;
    CHECK(!reader.Feed(Bytes{0x01, 0x00, 0x80, 0x00, 0x08}));
    CHECK(!reader.Next().has_value());
    CHECK(!reader.Feed(Vector("start")));  // la conexion ya no sirve

    MessageReader huge;
    CHECK(!huge.Feed(Bytes{0xFF, 0xFF, 0xFF, 0xFF}));

    // El maximo exacto es valido.
    MessageReader limit;
    CHECK(limit.Feed(Bytes{0x00, 0x00, 0x80, 0x00, 0x08}));

    // Lo valido anterior a la cabecera corrupta se entrega.
    Bytes mixed = Vector("start");
    mixed.insert(mixed.end(), {0xFF, 0xFF, 0xFF, 0xFF, 0x08});
    MessageReader partial;
    CHECK(!partial.Feed(mixed));
    CHECK(partial.Next().has_value());
    CHECK(!partial.Next().has_value());
}

template <class T>
void Truncated(const T& value, size_t keep) {
    Message message = ToMessage(value);
    message.payload.resize(keep);
    CHECK(!Parse<T>(message).has_value());
}

template <class T>
void TruncatedAtEveryByte(const T& value) {
    const size_t size = ToMessage(value).payload.size();
    for (size_t keep = 0; keep < size; ++keep) Truncated(value, keep);
}

void truncated() {
    TruncatedAtEveryByte(kHello);
    TruncatedAtEveryByte(kStart);
    TruncatedAtEveryByte(kControls);
    TruncatedAtEveryByte(kCaps);
    TruncatedAtEveryByte(kStatus);
    for (size_t keep = 0; keep < 5; ++keep) Truncated(kConfig, keep);
    for (size_t keep = 0; keep < 9; ++keep) Truncated(kFrame, keep);

    // Tipo equivocado.
    CHECK(!Parse<StartRequest>(ToMessage(kHello)).has_value());

    // Un tipo desconocido se ignora.
    Bytes unknown = {2, 0, 0, 0, 200, 1, 2};
    const Bytes known = Vector("hello_phone");
    unknown.insert(unknown.end(), known.begin(), known.end());
    CHECK(Decode(unknown).type == MsgType::Hello);
}

void long_text_fits_in_one_byte_length() {
    Status status{1, std::string(300, 'a')};
    auto parsed = Parse<Status>(ToMessage(status));
    CHECK(parsed && parsed->text.size() == 255);
    // No se corta un caracter UTF-8 por la mitad.
    std::string text(254, 'a');
    text += "\xC3\xB1";  // ene
    parsed = Parse<Status>(ToMessage(Status{1, text}));
    CHECK(parsed && parsed->text.size() == 254);
}

}  // namespace

int main() {
    vectors();
    byte_by_byte();
    two_in_one();
    oversize();
    truncated();
    long_text_fits_in_one_byte_length();
    return check_result();
}
