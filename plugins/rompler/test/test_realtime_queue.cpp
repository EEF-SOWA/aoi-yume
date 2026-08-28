#include <catch2/catch_test_macros.hpp>

#include "RealtimeQueue.h"

namespace
{
struct Event
{
    int note;
    int velocity;
    bool noteOn;

    bool operator== (const Event&) const = default;
};
} // namespace

TEST_CASE ("SPSC queue preserves FIFO event delivery", "[rt][queue]")
{
    aod::SpscQueue<Event, 4> queue;
    const Event noteOn { 60, 100, true };
    const Event noteOff { 60, 0, false };
    Event event {};

    REQUIRE (queue.tryPush (noteOn));
    REQUIRE (queue.tryPush (noteOff));
    REQUIRE (queue.tryPop (event));
    REQUIRE (event == noteOn);
    REQUIRE (queue.tryPop (event));
    REQUIRE (event == noteOff);
    REQUIRE_FALSE (queue.tryPop (event));
}

TEST_CASE ("SPSC queue reserves one slot to signal full", "[rt][queue]")
{
    aod::SpscQueue<int, 3> queue;
    int value = 0;

    REQUIRE (queue.tryPush (1));
    REQUIRE (queue.tryPush (2));
    REQUIRE_FALSE (queue.tryPush (3));
    REQUIRE (queue.tryPop (value));
    REQUIRE (value == 1);
    REQUIRE (queue.tryPop (value));
    REQUIRE (value == 2);
    REQUIRE_FALSE (queue.tryPop (value));
}

TEST_CASE ("SPSC queue reuses slots after wraparound", "[rt][queue]")
{
    aod::SpscQueue<int, 3> queue;
    int value = 0;

    REQUIRE (queue.tryPush (1));
    REQUIRE (queue.tryPush (2));
    REQUIRE (queue.tryPop (value));
    REQUIRE (value == 1);
    REQUIRE (queue.tryPush (3));
    REQUIRE (queue.tryPop (value));
    REQUIRE (value == 2);
    REQUIRE (queue.tryPop (value));
    REQUIRE (value == 3);
}

static_assert (alignof (aod::SpscQueue<int, 3>) >= 128);
