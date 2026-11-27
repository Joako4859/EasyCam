// Fotogramas pendientes de decodificar. Si la PC se atrasa se descarta todo y se espera un
// fotograma clave, para que el retraso no se acumule (misma regla que en el celular).
#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>

#include "common/protocol.h"

namespace wcu {

class FrameQueue {
public:
    explicit FrameQueue(size_t maxPending = 3) : maxPending_(maxPending) {}

    bool Push(VideoFrame frame);  // true: hay que pedir un fotograma clave
    std::optional<VideoFrame> Pop();
    void Clear();
    uint64_t Dropped() const;

private:
    const size_t maxPending_;
    mutable std::mutex mutex_;
    std::deque<VideoFrame> pending_;
    bool waitingForKey_ = false;
    uint64_t dropped_ = 0;
};

}  // namespace wcu
