#pragma once

#include <Arduino.h>

namespace Board {

constexpr int8_t DisplayCs = 15;
constexpr int8_t DisplayDc = 0;
constexpr int8_t DisplayReset = 2;
constexpr int8_t DisplayBusy = 4;
constexpr int8_t DisplaySck = 14;
constexpr int8_t DisplayMosi = 13;
constexpr int8_t SetupButton = 3;
constexpr uint32_t DisplaySpiHz = 4000000;
constexpr uint16_t SetupHoldMs = 1500;
constexpr uint8_t PartialFramesPerFull = 29;

}  // namespace Board
