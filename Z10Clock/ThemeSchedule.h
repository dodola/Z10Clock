#pragma once

#include <stdint.h>

namespace ThemeSchedule {

enum Theme : uint8_t {
    Landscape, Lighthouse, FlipClock, Analog, WindowCat, CityTrain, Count
};

constexpr uint32_t Step = 0x9e3779b9u;

// Deterministic shuffle: the same device and local calendar hour always
// give the same dial, even after a restart or NTP correction. No flash writes.
inline uint32_t mix(uint32_t x)
{
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}

inline Theme forHour(uint32_t localHour, uint32_t device)
{
    static_assert(Count == 6, "Keep six-hour blocks aligned to local midnight");
    const uint32_t block = localHour / Count;
    const uint32_t key = device + block * Step;
    uint32_t state = mix(key);
    Theme order[] = {Landscape, Lighthouse, FlipClock, Analog, WindowCat, CityTrain};
    for (int i = Count - 1; i > 0; --i) {
        const unsigned j = state % (i + 1);
        const Theme temp = order[i];
        order[i] = order[j];
        order[j] = temp;
        state = mix(state + Step);
    }
    // The first shuffle draw sets the last slot. Preserve that slot when
    // resolving a collision with the preceding block, including at midnight.
    if (order[0] == mix(key - Step) % Count) {
        const unsigned j = 1 + state % (Count - 2);
        const Theme temp = order[0];
        order[0] = order[j];
        order[j] = temp;
    }
    return order[localHour % Count];
}

} // namespace ThemeSchedule
