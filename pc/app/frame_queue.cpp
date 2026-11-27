#include "app/frame_queue.h"

namespace wcu {

bool FrameQueue::Push(VideoFrame frame) {
    std::lock_guard lock(mutex_);
    if (frame.key) {
        if (pending_.size() >= maxPending_) {
            dropped_ += pending_.size();
            pending_.clear();
        }
        waitingForKey_ = false;
    } else if (waitingForKey_) {
        ++dropped_;
        return false;
    } else if (pending_.size() >= maxPending_) {
        dropped_ += pending_.size() + 1;
        pending_.clear();
        waitingForKey_ = true;
        return true;
    }
    pending_.push_back(std::move(frame));
    return false;
}

std::optional<VideoFrame> FrameQueue::Pop() {
    std::lock_guard lock(mutex_);
    if (pending_.empty()) return std::nullopt;
    VideoFrame frame = std::move(pending_.front());
    pending_.pop_front();
    return frame;
}

void FrameQueue::Clear() {
    std::lock_guard lock(mutex_);
    pending_.clear();
    waitingForKey_ = false;
}

uint64_t FrameQueue::Dropped() const {
    std::lock_guard lock(mutex_);
    return dropped_;
}

}  // namespace wcu
