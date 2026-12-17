#pragma once

#include <Arduino.h>

struct ClockSettings {
    char ssid[33] = {};
    char password[65] = {};
    char ntpServer[64] = "pool.ntp.org";
    int16_t utcOffsetMinutes = 480;
    bool twelveHour = false;
    bool flipDisplay = false;
};

enum class StorageState : uint8_t {
    Ready,
    Unavailable,
};

StorageState mountClockStorage();
bool loadClockSettings(ClockSettings& settings);
bool saveClockSettings(const ClockSettings& settings);

bool settingsAreValid(const ClockSettings& settings);
bool sameNetwork(const ClockSettings& left, const ClockSettings& right);
