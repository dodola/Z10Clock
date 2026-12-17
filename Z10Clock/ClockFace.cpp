#include "ClockFace.h"
#include "Board.h"
#include "DialArt.h"

#include <GxEPD2_BW.h>
#include <SPI.h>

namespace {

using Panel = GxEPD2_290_T5;
GxEPD2_BW<Panel, Panel::HEIGHT> screen(
    Panel(Board::DisplayCs, Board::DisplayDc, Board::DisplayReset, Board::DisplayBusy));

static_assert(Panel::HEIGHT == 296 && Panel::WIDTH == 128, "Dial requires 296 x 128 landscape");
static_assert(DialArt::BackdropWidth == Panel::HEIGHT && DialArt::BackdropHeight == Panel::WIDTH,
              "The background must cover the complete landscape frame");
static_assert(sizeof(DialArt::Layouts) / sizeof(DialArt::Layouts[0]) == ThemeSchedule::Count,
              "Each theme needs one layout");
constexpr int16_t SceneX = 296 - DialArt::WaitingWidth;
ThemeSchedule::Theme previousTheme = ThemeSchedule::Count;
uint8_t partialFrames = 0;

void centered(const char* text, int16_t y, uint8_t scale, int16_t width = 296)
{
    int16_t x1, y1;
    uint16_t textWidth, height;
    screen.setTextSize(scale);
    screen.getTextBounds(text, 0, y, &x1, &y1, &textWidth, &height);
    screen.setCursor((width - textWidth) / 2 - x1, y);
    screen.print(text);
}

void clearCanvas()
{
    screen.fillScreen(GxEPD_WHITE);
    screen.setTextColor(GxEPD_BLACK);
    screen.setTextWrap(false);
}

void flush(bool full)
{
    screen.display(!full);
    if (!full) {
        screen.powerOff();
    }
    partialFrames = full ? 0 : partialFrames + 1;
}

void drawTime(const DialArt::Layout& layout, uint8_t hour, uint8_t minute)
{
    using namespace DialArt;
    const int digits[] = {hour / 10, hour % 10, minute / 10, minute % 10};
    for (int i = 0; i < 4; ++i) {
        const int n = digits[i];
        const int x = layout.x[i], y = layout.top;
        switch (layout.font) {
        case 1:
            screen.drawBitmap(x, y, Flip[n], FlipWidth, FlipHeight, GxEPD_WHITE);
            break;
        case 2:
            screen.drawBitmap(x, y, Compact[n], CompactWidth, CompactHeight, GxEPD_BLACK);
            break;
        case 3:
            screen.drawBitmap(x, y, Soft[n], SoftWidth, SoftHeight, GxEPD_BLACK);
            break;
        case 4:
            screen.drawBitmap(x, y, Rail[n], RailWidth, RailHeight, GxEPD_BLACK);
            break;
        default:
            screen.drawBitmap(x, y, Large[n], LargeWidth, LargeHeight, GxEPD_BLACK);
            break;
        }
    }
}

void drawHand(const uint8_t* endpoints, unsigned index, int radius)
{
    // Endpoint lookup avoids doing trigonometry on each frame.
    const int dx = int(pgm_read_byte(endpoints + index * 2)) - 62;
    const int dy = int(pgm_read_byte(endpoints + index * 2 + 1)) - 63;
    const int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    for (int i = 0; i <= steps; ++i) {
        const int x = 62 + dx * i / steps;
        const int y = 63 + dy * i / steps;
        screen.fillRect(x - radius, y - radius, 2 * radius + 1, 2 * radius + 1, GxEPD_BLACK);
    }
}

void drawHands(const tm& local)
{
    drawHand(DialArt::HourHand, (local.tm_hour % 12) * 60 + local.tm_min, 3);
    drawHand(DialArt::MinuteHand, local.tm_min, 1);
    for (int y = -6; y <= 6; ++y) {
        for (int x = -6; x <= 6; ++x) {
            const int r2 = x * x + y * y;
            if (r2 <= 36) screen.drawPixel(62 + x, 63 + y, r2 <= 4 ? GxEPD_WHITE : GxEPD_BLACK);
        }
    }
}

void drawDate(const DialArt::Layout& layout, const tm& local, bool connected)
{
    using namespace DialArt;
    const int year = local.tm_year + 1900;
    const int month = local.tm_mon + 1;
    const int day = local.tm_mday;
    const int digits[] = {year / 1000 % 10, year / 100 % 10, year / 10 % 10, year % 10,
                          month / 10, month % 10, day / 10, day % 10};
    int16_t x = layout.dateX;
    const int16_t top = layout.footerY + 3;
    for (unsigned i = 0; i < 8; ++i) {
        if (i == 4 || i == 6) {
            screen.drawBitmap(x, top, Dot[0], DotWidth, DotHeight, GxEPD_BLACK);
            x += DotWidth + 1;
        }
        screen.drawBitmap(x, top, DateDigit[digits[i]], DateDigitWidth, DateDigitHeight, GxEPD_BLACK);
        x += DateDigitWidth + 1;
    }
    screen.drawBitmap(layout.weekdayX, layout.footerY, Weekday[local.tm_wday], WeekdayWidth, WeekdayHeight, GxEPD_BLACK);
    screen.drawBitmap(layout.radioX, layout.radioY, Wifi[connected], WifiWidth, WifiHeight, GxEPD_BLACK);
}

}  // namespace

namespace ClockFace {

void begin(const ClockSettings& settings)
{
    static_assert(Board::DisplaySck == 14 && Board::DisplayMosi == 13,
                  "This panel uses the ESP8266 default hardware SPI bus");
    screen.init(0, true, 10, false, SPI, SPISettings(Board::DisplaySpiHz, MSBFIRST, SPI_MODE0));
    rotate(settings.flipDisplay);
}

void rotate(bool flipDisplay)
{
    screen.setRotation(flipDisplay ? 3 : 1);
    partialFrames = Board::PartialFramesPerFull;
}

void showWaiting(bool connected)
{
    clearCanvas();
    screen.drawBitmap(SceneX, 0, DialArt::Waiting[0], DialArt::WaitingWidth, DialArt::WaitingHeight, GxEPD_BLACK);
    screen.drawBitmap(251, 5, DialArt::Symbol[0], DialArt::SymbolWidth, DialArt::SymbolHeight, GxEPD_BLACK);
    centered("--:--", 25, 5, SceneX);
    centered(connected ? "Syncing time" : "Joining Wi-Fi", 75, 2, SceneX);
    centered("Hold OK to open setup", 105, 1, SceneX);
    flush(true);
}

void showSetup(const char* ssid, const char* password)
{
    clearCanvas();
    centered("Clock setup", 10, 2);
    centered("Connect to Wi-Fi", 35, 1);
    centered(ssid, 48, 2);
    char credentials[32];
    snprintf(credentials, sizeof(credentials), "Key %s", password);
    centered(credentials, 74, 2);
    centered("Open http://192.168.4.1", 106, 1);
    flush(true);
}

void showTime(const tm& local, const ClockSettings& settings, bool connected, bool forceFull,
              ThemeSchedule::Theme theme)
{
    using namespace DialArt;
    clearCanvas();
    const Layout& layout = Layouts[theme];
    const bool night = local.tm_hour < 6 || local.tm_hour >= 18;
    const int plate = night ? layout.night : layout.day;
    const uint8_t hour = settings.twelveHour ? (local.tm_hour + 11) % 12 + 1 : local.tm_hour;
    screen.drawBitmap(0, 0, Backdrop[plate], BackdropWidth, BackdropHeight, GxEPD_BLACK);
    const auto* mark = settings.twelveHour ? Meridiem[local.tm_hour >= 12] : Symbol[plate];
    screen.drawBitmap(layout.markX, layout.markY, mark, SymbolWidth, SymbolHeight, GxEPD_BLACK);
    drawTime(layout, hour, local.tm_min);
    drawDate(layout, local, connected);
    if (theme == ThemeSchedule::Analog) drawHands(local);
    flush(forceFull || theme != previousTheme || partialFrames >= Board::PartialFramesPerFull);
    previousTheme = theme;
}

}  // namespace ClockFace
