#pragma once

#if __has_include("WifiLocal.h")
#include "WifiLocal.h"
#if !defined(Z10_FIXED_SSID) || !defined(Z10_FIXED_PASSWORD)
#error "WifiLocal.h must define Z10_FIXED_SSID and Z10_FIXED_PASSWORD"
#endif
#endif

namespace WifiProfile {

#if defined(Z10_FIXED_SSID) && defined(Z10_FIXED_PASSWORD)
constexpr bool Fixed = true;
constexpr char Ssid[] = Z10_FIXED_SSID;
constexpr char Password[] = Z10_FIXED_PASSWORD;

constexpr bool validSsid()
{
    if (sizeof(Ssid) < 2 || sizeof(Ssid) > 33) return false;
    for (unsigned i = 0; i + 1 < sizeof(Ssid); ++i) {
        const auto c = static_cast<unsigned char>(Ssid[i]);
        if (c < 32 || c == 127) return false;
    }
    return true;
}

constexpr bool validPassword()
{
    const unsigned length = sizeof(Password) - 1;
    if (length == 0) return true;  // Explicitly configured open network.
    if (length < 8 || length > 64) return false;
    for (unsigned i = 0; i < length; ++i) {
        const char c = Password[i];
        if (c < 32 || c > 126) return false;
        if (length == 64 && !(('0' <= c && c <= '9') || ('a' <= c && c <= 'f') ||
                              ('A' <= c && c <= 'F'))) return false;
    }
    return true;
}

static_assert(validSsid(), "SSID must be 1 to 32 bytes with no control characters");
static_assert(validPassword(), "Use 8-63 printable ASCII characters, 64 hex digits or an empty string");
#else
constexpr bool Fixed = false;
constexpr char Ssid[] = "";
constexpr char Password[] = "";
#endif

}  // namespace WifiProfile
