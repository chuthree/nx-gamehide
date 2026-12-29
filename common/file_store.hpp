#pragma once
#include "protocol.hpp"
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include <unistd.h>

namespace hgm {
inline bool loadPolicyFile(const std::string &path, std::set<uint64_t> &out) {
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) {
        if (errno == ENOENT) { out.clear(); return true; }
        return false;
    }
    std::vector<char> data(MaxPolicyBytes);
    const size_t bytes = std::fread(data.data(), 1, data.size(), file);
    const bool readOk = !std::ferror(file);
    if (std::fclose(file) != 0 || !readOk) return false;
    std::vector<uint64_t> ids(MaxHidden);
    const size_t count = parsePolicy(data.data(), bytes, ids.data(), ids.size());
    out = std::set<uint64_t>(ids.begin(), ids.begin() + count);
    return true;
}

inline bool savePolicyFile(const std::string &path, const std::set<uint64_t> &ids) {
    if (ids.size() > MaxHidden) return false;
    std::string text;
    text.reserve(ids.size() * 17);
    char line[18];
    for (uint64_t id : ids) {
        std::snprintf(line, sizeof(line), "%016" PRIX64 "\n", id);
        text += line;
    }
    const std::string temp = path + ".tmp";
    FILE *file = std::fopen(temp.c_str(), "wb");
    if (!file) return false;
    bool ok = text.empty() || std::fwrite(text.data(), 1, text.size(), file) == text.size();
    if (std::fflush(file) != 0) ok = false;
    if (fsync(fileno(file)) != 0) ok = false;
    if (std::fclose(file) != 0) ok = false;
    if (!ok) { unlink(temp.c_str()); return false; }
    if (rename(temp.c_str(), path.c_str()) == 0) return true;
    // FAT32 does not replace an existing file on rename.
    if (unlink(path.c_str()) != 0 && errno != ENOENT) return false;
    return rename(temp.c_str(), path.c_str()) == 0;
}
}
