#pragma once

#include <ESP8266WebServer.h>

#include "ClockSettings.h"

class ClockPortal {
public:
    using ApplySettings = bool (*)(const ClockSettings&);

    ClockPortal(const ClockSettings& settings, ApplySettings apply);
    void configure(bool canSave);
    bool start();
    void stop();
    void service();
    bool active() const { return active_; }
    bool takeCloseRequest();
    const char* ssid() const { return ssid_; }
    const char* password() const { return password_; }

private:
    ESP8266WebServer server_;
    const ClockSettings& settings_;
    ApplySettings apply_;
    char ssid_[24] = {};
    char password_[11] = {};
    char token_[17] = {};
    bool active_ = false;
    bool canSave_ = false;
    bool closeRequested_ = false;

    void showSettings();
    void submitSettings();
    void requestClose();
    bool validToken() const;
    void respond(int status, const __FlashStringHelper* title, const __FlashStringHelper* message);
};
