#include <ESP8266WiFi.h>
#include <time.h>
#include <cstring>

#include "Board.h"
#include "ClockFace.h"
#include "ClockPortal.h"
#include "ClockSettings.h"
#include "WifiProfile.h"

namespace {

constexpr uint32_t ConnectionTimeoutMs = 25000;
constexpr uint32_t ApplyDelayMs = 350;
constexpr uint32_t PortalExitDelayMs = 450;
constexpr uint32_t PortalSuccessDelayMs = 5000;
constexpr time_t EarliestClockTime = 1577836800;  // 2020-01-01 in UTC.
constexpr char FallbackNtp[] = "time.cloudflare.com";
constexpr char DefaultNtp[] = "pool.ntp.org";

enum class Screen : uint8_t {
    Startup,
    Connecting,
    Syncing,
    Setup,
    Clock,
};

bool acceptSettings(const ClockSettings& next);

ClockSettings settings;
ClockPortal portal(settings, acceptSettings);
Screen screen = Screen::Startup;
time_t lastMinute = -1;
bool storageAvailable = false;
bool connectedLastLoop = false;
bool connectedSinceLastConfiguration = false;
bool closeOnConnect = false;
bool closeRequested = false;
bool applyPending = false;
bool editedNetwork = false;
bool editedNtp = false;
bool portalManuallyClosed = false;
bool buttonDown = false;
bool buttonHandled = false;
uint32_t connectionStart = 0;
uint32_t applyAt = 0;
uint32_t closeAt = 0;
uint32_t portalConnectedAt = 0;
uint32_t buttonDownAt = 0;

bool elapsed(uint32_t since, uint32_t duration, uint32_t now)
{
    return uint32_t(now - since) >= duration;
}

void configureSntp()
{
    const char* second = std::strcmp(settings.ntpServer, FallbackNtp) == 0 ?
                         DefaultNtp : FallbackNtp;
    // Keep the system clock in UTC; only the display applies the user's offset.
    configTime(0, 0, settings.ntpServer, second);
}

void beginStation()
{
    connectedLastLoop = false;
    connectedSinceLastConfiguration = false;
    portalConnectedAt = 0;
    connectionStart = millis();
    WiFi.disconnect(false, false);
    const char* ssid = WifiProfile::Fixed ? WifiProfile::Ssid : settings.ssid;
    const char* password = WifiProfile::Fixed ? WifiProfile::Password : settings.password;
    if (ssid[0]) {
        WiFi.begin(ssid, password[0] ? password : nullptr);
    }
}

bool openPortal()
{
    if (!portal.start()) {
        Serial.println(F("[Z10] Setup Wi-Fi unavailable"));
        return false;
    }
    screen = Screen::Startup;
    Serial.println(F("[Z10] Setup Wi-Fi started"));
    return true;
}

bool acceptSettings(const ClockSettings& next)
{
    if (storageAvailable && !saveClockSettings(next)) {
        return false;
    }
    editedNetwork = !WifiProfile::Fixed &&
                    (editedNetwork || !sameNetwork(settings, next) || WiFi.status() != WL_CONNECTED);
    editedNtp = editedNtp || std::strcmp(settings.ntpServer, next.ntpServer) != 0;
    settings = next;
    applyPending = true;
    applyAt = millis();
    closeRequested = false;
    return true;
}

void applyPendingSettings(uint32_t now)
{
    if (!applyPending || !elapsed(applyAt, ApplyDelayMs, now)) {
        return;
    }
    applyPending = false;
    portalManuallyClosed = false;
    closeOnConnect = !WifiProfile::Fixed;
    if (WifiProfile::Fixed) {
        closeRequested = true;
        closeAt = now;
    }
    portalConnectedAt = 0;
    if (editedNetwork) {
        beginStation();
    } else if (editedNtp && WiFi.status() == WL_CONNECTED) {
        configureSntp();
    }
    editedNetwork = false;
    editedNtp = false;
}

void checkSetupButton(uint32_t now)
{
    const bool pressed = digitalRead(Board::SetupButton) == LOW;
    if (!pressed) {
        buttonDown = false;
        buttonHandled = false;
        return;
    }
    if (!buttonDown) {
        buttonDown = true;
        buttonDownAt = now;
    }
    if (!buttonHandled && elapsed(buttonDownAt, Board::SetupHoldMs, now)) {
        buttonHandled = true;
        if (!portal.active()) {
            openPortal();
        }
    }
}

void checkConnection(bool connected, uint32_t now)
{
    if (connected && !connectedLastLoop) {
        connectedSinceLastConfiguration = true;
        configureSntp();
        Serial.println(F("[Z10] Wi-Fi connected; synchronizing time"));
    }
    if (WifiProfile::Fixed && !connected && connectedLastLoop) {
        connectionStart = now;
    }
    connectedLastLoop = connected;

    if (WifiProfile::Fixed) {
        // Allow the SDK to reconnect first. Never replace the clock with an automatic AP.
        if (!connected && elapsed(connectionStart, ConnectionTimeoutMs, now)) {
            beginStation();
        }
        return;
    }

    if (!connected && !connectedSinceLastConfiguration && !portal.active() &&
        !portalManuallyClosed && elapsed(connectionStart, ConnectionTimeoutMs, now)) {
        // On an AP initialization failure, leave time between attempts.
        connectionStart = now;
        openPortal();
    }
}

void checkPortalExit(bool connected, uint32_t now)
{
    if (portal.takeCloseRequest()) {
        closeRequested = true;
        closeAt = now;
    }
    if (closeOnConnect && connected) {
        if (!portalConnectedAt) {
            portalConnectedAt = now;
        }
    } else {
        portalConnectedAt = 0;
    }

    const bool userClose = closeRequested && elapsed(closeAt, PortalExitDelayMs, now);
    const bool afterConnection = portalConnectedAt && elapsed(portalConnectedAt, PortalSuccessDelayMs, now);
    if (portal.active() && (userClose || afterConnection)) {
        portal.stop();
        closeRequested = false;
        closeOnConnect = false;
        portalConnectedAt = 0;
        portalManuallyClosed = true;
        ClockFace::rotate(settings.flipDisplay);
        screen = Screen::Startup;
    }
}

void updateScreen(bool connected)
{
    if (portal.active()) {
        if (screen != Screen::Setup) {
            ClockFace::showSetup(portal.ssid(), portal.password());
            screen = Screen::Setup;
        }
        return;
    }

    const time_t utc = time(nullptr);
    if (utc < EarliestClockTime) {
        const Screen next = connected ? Screen::Syncing : Screen::Connecting;
        if (screen != next) {
            ClockFace::showWaiting(connected);
            screen = next;
        }
        return;
    }

    const time_t local = utc + time_t(settings.utcOffsetMinutes) * 60;
    const time_t minute = local / 60;
    if (screen == Screen::Clock && lastMinute == minute) {
        return;
    }

    tm fields{};
    if (gmtime_r(&local, &fields)) {
        const auto theme = ThemeSchedule::forHour(uint32_t(local / 3600), ESP.getChipId());
        ClockFace::showTime(fields, settings, connected, screen != Screen::Clock, theme);
        lastMinute = minute;
        screen = Screen::Clock;
        Serial.printf("[Z10] Drawn %04d-%02d-%02d %02d:%02d theme=%u\n",
                      fields.tm_year + 1900, fields.tm_mon + 1, fields.tm_mday,
                      fields.tm_hour, fields.tm_min, unsigned(theme));
    }
}

}  // namespace

void setup()
{
    // GPIO3 is also UART RX on this board. Keep serial diagnostics TX-only.
    Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
    pinMode(Board::SetupButton, INPUT_PULLUP);
    delay(25);
    const bool setupHeldAtBoot = digitalRead(Board::SetupButton) == LOW;
    buttonHandled = setupHeldAtBoot;

    storageAvailable = mountClockStorage() == StorageState::Ready;
    loadClockSettings(settings);
    Serial.println(storageAvailable ? F("[Z10] Settings storage ready") :
                                      F("[Z10] Settings will be held in RAM"));
    ClockFace::begin(settings);

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleepMode(WIFI_MODEM_SLEEP);
    portal.configure(storageAvailable);
    beginStation();
    if (setupHeldAtBoot || (!WifiProfile::Fixed && !settings.ssid[0])) {
        openPortal();
    }
    updateScreen(WiFi.status() == WL_CONNECTED);
}

void loop()
{
    portal.service();
    const uint32_t now = millis();
    checkSetupButton(now);
    applyPendingSettings(now);
    const bool connected = WiFi.status() == WL_CONNECTED;
    checkConnection(connected, now);
    checkPortalExit(connected, now);
    updateScreen(connected);
    delay(25);
}
