#include "ClockPortal.h"
#include "WifiProfile.h"

#include <ESP8266WiFi.h>
#include <cstdlib>
#include <cstring>

namespace {

const IPAddress PortalIp(192, 168, 4, 1);
const IPAddress PortalMask(255, 255, 255, 0);
constexpr char PasswordAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr char HtmlMime[] = "text/html; charset=utf-8";

const char PageHead[] PROGMEM = R"HTML(
<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Z10 时钟设置</title>
<style>
:root{color-scheme:light dark;font:16px/1.5 system-ui,sans-serif}
body{max-width:32rem;margin:0 auto;padding:1.2rem}
h1{font-size:1.6rem}fieldset{padding:1rem;margin:.8rem 0;border:1px solid #888}
label{display:block;margin:.55rem 0}input,select,button{font:inherit;padding:.45rem}
input:not([type=checkbox]),select{box-sizing:border-box;display:block;width:100%}
button{cursor:pointer;margin:.4rem 0}small{display:block}.inline{margin-top:.85rem}
</style><main>
)HTML";

void appendEscaped(String& output, const char* input)
{
    for (const char* c = input; *c; ++c) {
        switch (*c) {
        case '&': output += F("&amp;"); break;
        case '<': output += F("&lt;"); break;
        case '>': output += F("&gt;"); break;
        case '"': output += F("&quot;"); break;
        case '\'': output += F("&#39;"); break;
        default: output += *c; break;
        }
    }
}

template<size_t length>
bool copyInput(const String& value, char (&output)[length])
{
    if (value.length() >= length || std::memchr(value.c_str(), '\0', value.length())) {
        return false;
    }
    std::memset(output, 0, length);
    std::memcpy(output, value.c_str(), value.length());
    return true;
}

bool parseOffset(String value, int16_t& offset)
{
    value.trim();
    if (value.length() == 0 || value.length() > 5) {
        return false;
    }
    char* end;
    const long minutes = std::strtol(value.c_str(), &end, 10);
    if (*end || minutes < -720 || minutes > 840) {
        return false;
    }
    offset = int16_t(minutes);
    return true;
}

}  // namespace

ClockPortal::ClockPortal(const ClockSettings& settings, ApplySettings apply)
    : server_(PortalIp, 80), settings_(settings), apply_(apply)
{
}

void ClockPortal::configure(bool canSave)
{
    canSave_ = canSave;
    server_.on("/", HTTP_GET, [this] { showSettings(); });
    server_.on("/save", HTTP_POST, [this] { submitSettings(); });
    server_.on("/close", HTTP_POST, [this] { requestClose(); });
    server_.onNotFound([this] { respond(404, F("页面不存在"), F("请返回时钟设置。")); });
}

bool ClockPortal::start()
{
    if (active_) {
        return true;
    }
    snprintf(ssid_, sizeof(ssid_), "Z10-Clock-%06lX", static_cast<unsigned long>(ESP.getChipId()));
    for (size_t i = 0; i < sizeof(password_) - 1; ++i) {
        password_[i] = PasswordAlphabet[ESP.random() % (sizeof(PasswordAlphabet) - 1)];
    }
    snprintf(token_, sizeof(token_), "%08lx%08lx", static_cast<unsigned long>(ESP.random()),
             static_cast<unsigned long>(ESP.random()));

    if (!WiFi.mode(WIFI_AP_STA) || !WiFi.softAPConfig(PortalIp, PortalIp, PortalMask) ||
        !WiFi.softAP(ssid_, password_, 1, false, 2)) {
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        return false;
    }
    closeRequested_ = false;
    server_.begin();
    active_ = true;
    return true;
}

void ClockPortal::stop()
{
    if (!active_) {
        return;
    }
    server_.close();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    active_ = false;
    closeRequested_ = false;
}

void ClockPortal::service()
{
    if (active_) {
        server_.handleClient();
    }
}

bool ClockPortal::takeCloseRequest()
{
    const bool requested = closeRequested_;
    closeRequested_ = false;
    return requested;
}

bool ClockPortal::validToken() const
{
    return server_.hasArg("token") && server_.arg("token").equals(token_);
}

void ClockPortal::showSettings()
{
    String page;
    if (!page.reserve(4000)) {
        server_.send(503, "text/plain", "Try again");
        return;
    }
    page += FPSTR(PageHead);
    page += F("<h1>Z10 时钟设置</h1>");
    if (!canSave_) {
        page += F("<p>文件系统暂不可用。本页设置在本次开机期间有效。</p>");
    }
    page += F("<p>路由器连接状态：");
    page += WiFi.status() == WL_CONNECTED ? F("已连接") : F("未连接");
    page += F("</p><form action='/save' method='post'><input type='hidden' name='token' value='");
    page += token_;
    page += F("'>");
    if (WifiProfile::Fixed) {
        page += F("<p>Wi-Fi 已固定在固件中，更换网络需重新编译。</p>");
    } else {
        page += F("<fieldset><legend>Wi-Fi</legend><label>网络名称"
                  "<input name='ssid' required maxlength='32' value='");
        appendEscaped(page, settings_.ssid);
        page += F("'></label><label>密码<input name='password' type='password' maxlength='64' "
                  "autocomplete='new-password'></label><small>网络名称不变时，密码留空可保留原密码。</small>"
                  "<label class='inline'><input name='open' type='checkbox' value='1'> 此网络无需密码</label>"
                  "</fieldset>");
    }
    page += F("<fieldset><legend>时间</legend><label>UTC 偏移分钟数"
              "<input name='offset' type='number' min='-720' max='840' required value='");
    page += settings_.utcOffsetMinutes;
    page += F("'></label><small>北京时间填写 480。</small>"
              "<label>NTP 服务器<input name='ntp' required maxlength='63' value='");
    appendEscaped(page, settings_.ntpServer);
    page += F("'></label><label>时间格式<select name='format'>"
              "<option value='24'");
    if (!settings_.twelveHour) page += F(" selected");
    page += F(">24 小时制</option><option value='12'");
    if (settings_.twelveHour) page += F(" selected");
    page += F(">12 小时制</option></select></label><label>屏幕方向<select name='rotate'>"
              "<option value='1'");
    if (!settings_.flipDisplay) page += F(" selected");
    page += F(">正常</option><option value='3'");
    if (settings_.flipDisplay) page += F(" selected");
    page += F(">旋转 180 度</option></select></label></fieldset>"
              "<button>应用设置并返回时钟</button></form>"
              "<form action='/close' method='post'><input type='hidden' name='token' value='");
    page += token_;
    page += F("'><button>返回时钟</button></form></main></html>");
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(200, HtmlMime, page);
}

void ClockPortal::submitSettings()
{
    if (!validToken()) {
        respond(403, F("需要重新打开设置"), F("请返回设置页后重试。"));
        return;
    }
    ClockSettings candidate;
    String ntp = server_.arg("ntp");
    ntp.trim();
    const String format = server_.arg("format");
    const String rotate = server_.arg("rotate");
    if (!copyInput(ntp, candidate.ntpServer) ||
        !parseOffset(server_.arg("offset"), candidate.utcOffsetMinutes) ||
        (format != "12" && format != "24") || (rotate != "1" && rotate != "3")) {
        respond(400, F("设置格式错误"), F("请检查网络名称、时区和时钟选项。"));
        return;
    }
    if (WifiProfile::Fixed) {
        // Preserve any old portal profile. Never copy the compiled key to LittleFS.
        std::memcpy(candidate.ssid, settings_.ssid, sizeof(candidate.ssid));
        std::memcpy(candidate.password, settings_.password, sizeof(candidate.password));
    } else {
        const String passwordInput = server_.arg("password");
        if (!copyInput(server_.arg("ssid"), candidate.ssid)) {
            respond(400, F("网络名称无效"), F("请检查 Wi-Fi 名称。"));
            return;
        }
        if (server_.arg("open") == "1") {
            if (!passwordInput.isEmpty()) {
                respond(400, F("Wi-Fi 选项冲突"), F("选择无需密码的网络后请清空密码。"));
                return;
            }
        } else if (passwordInput.isEmpty() && std::strcmp(candidate.ssid, settings_.ssid) == 0) {
            std::memcpy(candidate.password, settings_.password, sizeof(candidate.password));
        } else if (passwordInput.isEmpty() || !copyInput(passwordInput, candidate.password)) {
            respond(400, F("需要 Wi-Fi 密码"), F("请输入有效密码，或标记无需密码的网络。"));
            return;
        }
    }
    candidate.twelveHour = format == "12";
    candidate.flipDisplay = rotate == "3";
    if (!settingsAreValid(candidate)) {
        respond(400, F("设置格式错误"), WifiProfile::Fixed ? F("请检查 NTP 服务器。") :
                F("请检查 Wi-Fi 密码和 NTP 服务器。"));
        return;
    }
    if (!apply_(candidate)) {
        respond(500, F("保存失败"), F("设备没有应用此次修改。请返回设置页重试。"));
        return;
    }
    respond(200, F("正在应用设置"), WifiProfile::Fixed ? F("设备即将返回时钟。") :
            F("连接成功后设备会回到时钟。若连接失败，可以返回此页修改。"));
}

void ClockPortal::requestClose()
{
    if (!validToken()) {
        respond(403, F("需要重新打开设置"), F("请返回设置页后重试。"));
        return;
    }
    closeRequested_ = true;
    respond(200, F("正在返回时钟"), F("设备即将关闭配网 Wi-Fi。"));
}

void ClockPortal::respond(int status, const __FlashStringHelper* title,
                          const __FlashStringHelper* message)
{
    String page;
    page.reserve(1200);
    page += FPSTR(PageHead);
    page += F("<h1>");
    page += title;
    page += F("</h1><p>");
    page += message;
    page += F("</p><a href='/'>返回设置</a></main></html>");
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(status, HtmlMime, page);
}
