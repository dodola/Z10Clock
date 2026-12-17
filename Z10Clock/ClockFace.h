#pragma once

#include <time.h>

#include "ClockSettings.h"
#include "ThemeSchedule.h"

namespace ClockFace {

void begin(const ClockSettings& settings);
void rotate(bool flipDisplay);
void showWaiting(bool connected);
void showSetup(const char* ssid, const char* password);
void showTime(const tm& local, const ClockSettings& settings, bool connected, bool forceFull,
              ThemeSchedule::Theme theme);

}  // namespace ClockFace
