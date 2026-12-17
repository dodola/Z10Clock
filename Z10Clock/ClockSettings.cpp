#include "ClockSettings.h"
#include "WifiProfile.h"

#include <LittleFS.h>
#include <flash_hal.h>
#include <cstring>

namespace {

constexpr char SettingsPath[] = "/z10-clock.cfg";
constexpr char PendingPath[] = "/z10-clock.tmp";
constexpr uint8_t Magic[] = {'Z', '1', '0', 'C', 1};
constexpr uint32_t FlashBase = 0x40200000;
constexpr uint32_t FilesystemStart = 0x200000;
constexpr uint32_t FilesystemEnd = 0x3FA000;
constexpr uint8_t TwelveHourFlag = 1;
constexpr uint8_t FlipFlag = 2;

// All fields are byte arrays to keep the saved format independent of C++ padding.
struct SettingsRecord {
    uint8_t magic[sizeof(Magic)];
    char ssid[33];
    char password[65];
    char ntpServer[64];
    uint8_t offset[2];
    uint8_t flags;
    uint8_t crc[4];
};

static_assert(sizeof(SettingsRecord) == 174, "Unexpected settings record size");

bool mounted = false;

uint32_t crc32(const uint8_t* bytes, size_t count)
{
    uint32_t state = 0xFFFFFFFF;
    for (size_t index = 0; index < count; ++index) {
        state ^= bytes[index];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            state = (state >> 1) ^ ((state & 1) ? 0xEDB88320 : 0);
        }
    }
    return ~state;
}

void writeU32(uint8_t* bytes, uint32_t value)
{
    for (uint8_t index = 0; index < 4; ++index) {
        bytes[index] = uint8_t(value >> (8 * index));
    }
}

uint32_t readU32(const uint8_t* bytes)
{
    return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) |
           (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
}

bool isTerminated(const char* value, size_t capacity)
{
    return std::memchr(value, '\0', capacity) != nullptr;
}

bool isHostname(const char* hostname)
{
    if (*hostname == '\0') {
        return false;
    }
    bool startOfLabel = true;
    bool endsWithHyphen = false;
    for (const char* letter = hostname; *letter; ++letter) {
        const char c = *letter;
        if (c == '.' && !startOfLabel && !endsWithHyphen) {
            startOfLabel = true;
            continue;
        }
        const bool alphanumeric = (c >= '0' && c <= '9') ||
                                  (c >= 'A' && c <= 'Z') ||
                                  (c >= 'a' && c <= 'z');
        if (!alphanumeric && (c != '-' || startOfLabel)) {
            return false;
        }
        startOfLabel = false;
        endsWithHyphen = c == '-';
    }
    return !startOfLabel && !endsWithHyphen;
}

bool filesystemIsErased()
{
    uint32_t words[128];
    for (uint32_t offset = FilesystemStart; offset < FilesystemEnd; offset += sizeof(words)) {
        if (!ESP.flashRead(offset, words, sizeof(words))) {
            return false;
        }
        for (uint32_t word : words) {
            if (word != 0xFFFFFFFF) {
                return false;
            }
        }
        if ((offset & 0x3FFF) == 0) {
            yield();
        }
    }
    return true;
}

SettingsRecord encode(const ClockSettings& settings)
{
    SettingsRecord record{};
    std::memcpy(record.magic, Magic, sizeof(Magic));
    std::memcpy(record.ssid, settings.ssid, sizeof(record.ssid));
    std::memcpy(record.password, settings.password, sizeof(record.password));
    std::memcpy(record.ntpServer, settings.ntpServer, sizeof(record.ntpServer));
    const uint16_t offset = uint16_t(int(settings.utcOffsetMinutes) + 720);
    record.offset[0] = uint8_t(offset);
    record.offset[1] = uint8_t(offset >> 8);
    record.flags = (settings.twelveHour ? TwelveHourFlag : 0) |
                   (settings.flipDisplay ? FlipFlag : 0);
    writeU32(record.crc, crc32(reinterpret_cast<const uint8_t*>(&record),
                                sizeof(record) - sizeof(record.crc)));
    return record;
}

bool decode(const SettingsRecord& record, ClockSettings& settings)
{
    const uint32_t stored = readU32(record.crc);
    const uint32_t calculated = crc32(reinterpret_cast<const uint8_t*>(&record),
                                     sizeof(record) - sizeof(record.crc));
    if (std::memcmp(record.magic, Magic, sizeof(Magic)) != 0 || stored != calculated ||
        (record.flags & ~(TwelveHourFlag | FlipFlag)) != 0) {
        return false;
    }
    const int offset = (int(record.offset[0]) | (int(record.offset[1]) << 8)) - 720;
    if (offset < -720 || offset > 840) {
        return false;
    }
    ClockSettings candidate;
    std::memcpy(candidate.ssid, record.ssid, sizeof(candidate.ssid));
    std::memcpy(candidate.password, record.password, sizeof(candidate.password));
    std::memcpy(candidate.ntpServer, record.ntpServer, sizeof(candidate.ntpServer));
    candidate.utcOffsetMinutes = offset;
    candidate.twelveHour = (record.flags & TwelveHourFlag) != 0;
    candidate.flipDisplay = (record.flags & FlipFlag) != 0;
    if (!settingsAreValid(candidate)) {
        return false;
    }
    settings = candidate;
    return true;
}

bool readRecord(const char* path, SettingsRecord& record)
{
    File file = LittleFS.open(path, "r");
    return file && file.size() == sizeof(record) &&
           file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) == sizeof(record);
}

}  // namespace

StorageState mountClockStorage()
{
    if (FS_start != FlashBase + FilesystemStart || FS_end != FlashBase + FilesystemEnd ||
        ESP.getFlashChipRealSize() != 4U * 1024 * 1024) {
        return StorageState::Unavailable;
    }
    LittleFS.setConfig(LittleFSConfig(false));
    mounted = LittleFS.begin();
    if (!mounted && filesystemIsErased()) {
        mounted = LittleFS.format() && LittleFS.begin();
    }
    return mounted ? StorageState::Ready : StorageState::Unavailable;
}

bool settingsAreValid(const ClockSettings& settings)
{
    if (!isTerminated(settings.ssid, sizeof(settings.ssid)) ||
        !isTerminated(settings.password, sizeof(settings.password)) ||
        !isTerminated(settings.ntpServer, sizeof(settings.ntpServer))) {
        return false;
    }
    for (const char* c = settings.ssid; *c; ++c) {
        if (uint8_t(*c) < 32 || uint8_t(*c) == 127) {
            return false;
        }
    }
    const size_t passwordLength = std::strlen(settings.password);
    if (passwordLength == 64) {
        for (const char* c = settings.password; *c; ++c) {
            if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f') ||
                  (*c >= 'A' && *c <= 'F'))) {
                return false;
            }
        }
    } else if (passwordLength != 0 && passwordLength < 8) {
        return false;
    } else {
        for (const char* c = settings.password; *c; ++c) {
            if (uint8_t(*c) < 32 || uint8_t(*c) > 126) {
                return false;
            }
        }
    }
    // Fixed builds can save display/time preferences with empty network fields.
    const bool hasNetwork = settings.ssid[0] || (WifiProfile::Fixed && !settings.password[0]);
    return hasNetwork && settings.utcOffsetMinutes >= -720 &&
           settings.utcOffsetMinutes <= 840 && isHostname(settings.ntpServer);
}

bool sameNetwork(const ClockSettings& left, const ClockSettings& right)
{
    return std::strcmp(left.ssid, right.ssid) == 0 &&
           std::strcmp(left.password, right.password) == 0;
}

bool loadClockSettings(ClockSettings& settings)
{
    SettingsRecord record{};
    return mounted && readRecord(SettingsPath, record) && decode(record, settings);
}

bool saveClockSettings(const ClockSettings& settings)
{
    if (!mounted || !settingsAreValid(settings)) {
        return false;
    }
    const SettingsRecord record = encode(settings);
    SettingsRecord check{};
    if (readRecord(SettingsPath, check) && std::memcmp(&record, &check, sizeof(record)) == 0) {
        return true;
    }
    File file = LittleFS.open(PendingPath, "w");
    if (!file) {
        return false;
    }
    const size_t written = file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record));
    file.close();
    if (written == sizeof(record) && readRecord(PendingPath, check) &&
        std::memcmp(&record, &check, sizeof(record)) == 0 && LittleFS.rename(PendingPath, SettingsPath)) {
        return true;
    }
    LittleFS.remove(PendingPath);
    return false;
}
