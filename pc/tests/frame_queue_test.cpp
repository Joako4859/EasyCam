#include <vector>

#include "app/frame_queue.h"
#include "check.h"

using namespace wcu;

namespace {

VideoFrame Delta(int64_t pts) { return {pts, false, {1}}; }
VideoFrame Key(int64_t pts) { return {pts, true, {2}}; }

std::vector<int64_t> Drain(FrameQueue& queue) {
    std::vector<int64_t> order;
    while (auto frame = queue.Pop()) order.push_back(frame->ptsUs);
    return order;
}

void keeps_order() {
    FrameQueue queue;
    CHECK(!queue.Push(Key(1)));
    CHECK(!queue.Push(Delta(2)));
    CHECK(Drain(queue) == std::vector<int64_t>{1, 2});
    CHECK(queue.Dropped() == 0);
}

void overflow_drops_everything_and_asks_once() {
    FrameQueue queue;
    for (int i = 1; i <= 3; ++i) CHECK(!queue.Push(Delta(i)));
    CHECK(queue.Push(Delta(4)));
    CHECK(!queue.Pop().has_value());
    CHECK(queue.Dropped() == 4);
    CHECK(!queue.Push(Delta(5)));
    CHECK(!queue.Pop().has_value());
    CHECK(queue.Dropped() == 5);
    CHECK(!queue.Push(Key(6)));
    CHECK(!queue.Push(Delta(7)));
    CHECK(Drain(queue) == std::vector<int64_t>{6, 7});
}

void keyframe_replaces_a_full_queue() {
    FrameQueue queue;
    for (int i = 1; i <= 3; ++i) queue.Push(Delta(i));
    CHECK(!queue.Push(Key(4)));
    CHECK(Drain(queue) == std::vector<int64_t>{4});
    CHECK(queue.Dropped() == 3);
}

void clear_forgets_the_wait() {
    FrameQueue queue;
    for (int i = 1; i <= 4; ++i) queue.Push(Delta(i));
    queue.Clear();
    CHECK(!queue.Push(Delta(5)));
    CHECK(Drain(queue) == std::vector<int64_t>{5});
}

}  // namespace

int main() {
    keeps_order();
    overflow_drops_everything_and_asks_once();
    keyframe_replaces_a_full_queue();
    clear_forgets_the_wait();
    return check_result();
}
