#pragma once
#include <cstddef>
#include <cstdint>

namespace hgm {
constexpr const char *Directory = "sdmc:/config/nx-gamehide";
constexpr const char *PolicyPath = "sdmc:/config/nx-gamehide/hidden_games.txt";
constexpr const char *DisablePath = "sdmc:/config/nx-gamehide/disable.flag";
constexpr const char *DebugFlagPath = "sdmc:/config/nx-gamehide/debug.flag";
constexpr const char *LogPath = "sdmc:/config/nx-gamehide/boot.log";
constexpr const char *Version = "0.1.0";
constexpr const char *ServiceName = "hgm:ctl";
constexpr size_t MaxHidden = 4096;
constexpr size_t MaxPolicyBytes = 128 * 1024;
constexpr uint32_t Protocol = 5;

enum Flags : uint32_t {
    EmergencyDisabled = 1,
    MitmUnavailable = 2,
    SdUnavailable = 4,
};

struct Status {
    uint32_t protocol;
    uint32_t flags;
    uint32_t hos_version;
    uint32_t hidden_count;
};
static_assert(sizeof(Status) == 16);

// Parse one 16-digit hexadecimal non-zero title ID per line.
// Blank lines, '#' comments, and unrecognized lines are skipped.
inline size_t parsePolicy(const char *data, size_t size, uint64_t *ids, size_t capacity = MaxHidden) {
    size_t parsed = 0;
    size_t pos = 0;
    while (pos < size && parsed < capacity) {
        size_t start = pos;
        while (pos < size && data[pos] != '\n') ++pos;
        size_t end = pos;
        if (pos < size) ++pos;
        // Strip inline comments and surrounding ASCII whitespace.
        for (size_t i = start; i < end; ++i) {
            if (data[i] == '#') { end = i; break; }
        }
        while (start < end && (data[start] == ' ' || data[start] == '\t' || data[start] == '\r')) ++start;
        while (end > start && (data[end - 1] == ' ' || data[end - 1] == '\t' || data[end - 1] == '\r')) --end;
        if (end - start != 16) continue;
        uint64_t id = 0;
        bool valid = true;
        for (size_t i = start; i < end; ++i) {
            unsigned char c = data[i];
            unsigned d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else { valid = false; break; }
            id = (id << 4) | d;
        }
        if (!valid || !id) continue;
        bool exists = false;
        for (size_t j = 0; j < parsed; ++j) {
            if (ids[j] == id) { exists = true; break; }
        }
        if (!exists) ids[parsed++] = id;
    }
    return parsed;
}
}
