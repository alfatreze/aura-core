#pragma once

#include "aura_atomic_fs.h"
#include "profiles.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace aura {

namespace swap_detail {

class Sha256 {
public:
    Sha256() { Init(); }

    void Init() {
        _state[0] = 0x6a09e667u;
        _state[1] = 0xbb67ae85u;
        _state[2] = 0x3c6ef372u;
        _state[3] = 0xa54ff53au;
        _state[4] = 0x510e527fu;
        _state[5] = 0x9b05688cu;
        _state[6] = 0x1f83d9abu;
        _state[7] = 0x5be0cd19u;
        _bitLen = 0;
        _bufLen = 0;
    }

    void Update(const void* data, size_t len) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            _buf[_bufLen++] = p[i];
            if (_bufLen == 64) {
                Transform(_buf);
                _bitLen += 512ULL;
                _bufLen = 0;
            }
        }
    }

    std::array<uint8_t, 32> Final() {
        size_t idx = _bufLen;
        uint64_t totalBits = _bitLen + static_cast<uint64_t>(_bufLen) * 8ULL;
        if (_bufLen < 56) {
            _buf[idx++] = 0x80;
            while (idx < 56) _buf[idx++] = 0x00;
        } else {
            _buf[idx++] = 0x80;
            while (idx < 64) _buf[idx++] = 0x00;
            Transform(_buf);
            std::memset(_buf, 0, 56);
        }
        for (int i = 0; i < 8; ++i) {
            _buf[56 + i] = static_cast<uint8_t>((totalBits >> ((7 - i) * 8)) & 0xFFu);
        }
        Transform(_buf);
        std::array<uint8_t, 32> out{};
        for (size_t i = 0; i < 8; ++i) {
            out[i * 4 + 0] = static_cast<uint8_t>((_state[i] >> 24) & 0xFFu);
            out[i * 4 + 1] = static_cast<uint8_t>((_state[i] >> 16) & 0xFFu);
            out[i * 4 + 2] = static_cast<uint8_t>((_state[i] >> 8) & 0xFFu);
            out[i * 4 + 3] = static_cast<uint8_t>(_state[i] & 0xFFu);
        }
        return out;
    }

private:
    uint32_t _state[8]{};
    uint64_t _bitLen = 0;
    uint8_t _buf[64]{};
    size_t _bufLen = 0;

    static constexpr uint32_t RotR(uint32_t v, uint32_t b) { return (v >> b) | (v << (32 - b)); }

    void Transform(const uint8_t block[64]) {
        static constexpr uint32_t kK[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
        };
        uint32_t m[64]{};
        for (int i = 0; i < 16; ++i) {
            m[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = RotR(m[i - 15], 7) ^ RotR(m[i - 15], 18) ^ (m[i - 15] >> 3);
            uint32_t s1 = RotR(m[i - 2], 17) ^ RotR(m[i - 2], 19) ^ (m[i - 2] >> 10);
            m[i] = m[i - 16] + s0 + m[i - 7] + s1;
        }
        uint32_t a = _state[0], b = _state[1], c = _state[2], d = _state[3];
        uint32_t e = _state[4], f = _state[5], g = _state[6], h = _state[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = RotR(e, 6) ^ RotR(e, 11) ^ RotR(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + kK[i] + m[i];
            uint32_t S0 = RotR(a, 2) ^ RotR(a, 13) ^ RotR(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        _state[0] += a; _state[1] += b; _state[2] += c; _state[3] += d;
        _state[4] += e; _state[5] += f; _state[6] += g; _state[7] += h;
    }
};

inline void EnsureDirTree(const std::string& path) {
    if (path.empty()) return;
    std::string cur;
    size_t start = 0;
    if (path.rfind("sdmc:/", 0) == 0) {
        cur = "sdmc:";
        start = 5;
    } else if (path[0] == '/') {
        cur = "/";
        start = 1;
    }
    while (start < path.size()) {
        size_t slash = path.find('/', start);
        std::string part = (slash == std::string::npos) ? path.substr(start) : path.substr(start, slash - start);
        if (!part.empty()) {
            if (!cur.empty() && cur.back() != '/') cur.push_back('/');
            cur += part;
            mkdir(cur.c_str(), 0777);
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
}

inline bool DirExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline bool RemoveDirRecursive(const std::string& path) {
    DIR* dir = opendir(path.c_str());
    if (!dir) return true;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
        std::string child = path + "/" + ent->d_name;
        struct stat st{};
        if (stat(child.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            RemoveDirRecursive(child);
        } else {
            std::remove(child.c_str());
        }
    }
    closedir(dir);
    return rmdir(path.c_str()) == 0;
}

inline std::string ReadTextFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    std::string out;
    char buf[1024];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out.append(buf, n);
        if (out.size() >= 128u * 1024u) break;
    }
    std::fclose(f);
    return out;
}

}  // namespace swap_detail

struct SaveFileEntry {
    std::string relPath;  // Leading '/', e.g. "/main.dat" or "/subdir/save.bin"
    std::vector<uint8_t> data;
};

struct ActiveSaveOwnerRecord {
    std::string titleIdHex;
    std::string ownerUid;
    std::string sha256Hex;
};

struct SwapJournalRecord {
    std::string state;  // "RESTORING"
    std::string titleIdHex;
    uint64_t titleId = 0;
    uint8_t mediaType = 1;
    std::string fromUid;
    std::string toUid;
    std::string outgoingSha256;
    std::string incomingSha256;
    uint32_t fileCount = 0;
};

enum class SwapOutcome : uint8_t {
    Swapped = 0,
    NoOpSameProfile,
    IneligibleTitle,
    DuplicateDataUnsupported,
    QuarantinedNeedsOwnerChoice,
    StepFailed,
};

struct SwapResult {
    SwapOutcome outcome = SwapOutcome::StepFailed;
    std::string titleIdHex;
    std::string outgoingUid;
    std::string incomingUid;
    std::string liveSha256Before;
    std::string incomingSha256After;
    std::string quarantineDir;
    std::string error;
};

/// @brief Abstract host interface for 3DS live USER_SAVEDATA + SecureSave operations (mockable on host).
class ISaveSwapHost {
public:
    virtual ~ISaveSwapHost() = default;
    virtual bool CheckTitleEligibleAndDuplicateData(
        uint64_t titleId, uint8_t mediaType, bool& outDuplicateData, std::string& outError) = 0;
    virtual bool ExportLiveSaveFiles(
        uint64_t titleId, uint8_t mediaType, std::vector<SaveFileEntry>& outFiles, std::string& outError) = 0;
    virtual bool WriteAndCommitLiveSaveFiles(
        uint64_t titleId, uint8_t mediaType, const std::vector<SaveFileEntry>& files, std::string& outError) = 0;
    virtual bool DeleteSdSecureValue(uint64_t titleId, std::string& outError) = 0;
};

inline std::string FormatTitleId16Hex(uint64_t titleId) {
    char buf[17]{};
    std::snprintf(buf, sizeof(buf), "%016llX", static_cast<unsigned long long>(titleId));
    return std::string(buf);
}

inline std::string ComputeSaveFingerprint(std::vector<SaveFileEntry> files) {
    std::sort(files.begin(), files.end(), [](const SaveFileEntry& a, const SaveFileEntry& b) {
        return a.relPath < b.relPath;
    });
    swap_detail::Sha256 sha;
    for (const auto& f : files) {
        sha.Update(f.relPath.data(), f.relPath.size());
        uint8_t sep = 0;
        sha.Update(&sep, 1);
        uint64_t sz = static_cast<uint64_t>(f.data.size());
        sha.Update(&sz, sizeof(sz));
        if (!f.data.empty()) {
            sha.Update(f.data.data(), f.data.size());
        }
    }
    auto digest = sha.Final();
    std::string hex;
    hex.reserve(64);
    static constexpr char kHex[] = "0123456789abcdef";
    for (uint8_t b : digest) {
        hex.push_back(kHex[(b >> 4) & 0xF]);
        hex.push_back(kHex[b & 0xF]);
    }
    return hex;
}

inline bool CollectSdSaveTree(const std::string& rootDir, const std::string& relPrefix, std::vector<SaveFileEntry>& outFiles) {
    DIR* dir = opendir(rootDir.c_str());
    if (!dir) return false;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
        if (std::strncmp(ent->d_name, "._", 2) == 0) continue;
        std::string full = rootDir + "/" + ent->d_name;
        std::string rel = relPrefix + "/" + ent->d_name;
        struct stat st{};
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            CollectSdSaveTree(full, rel, outFiles);
        } else if (S_ISREG(st.st_mode)) {
            FILE* f = std::fopen(full.c_str(), "rb");
            if (!f) continue;
            SaveFileEntry entry;
            entry.relPath = std::move(rel);
            entry.data.resize(static_cast<size_t>(st.st_size));
            if (!entry.data.empty()) {
                size_t got = std::fread(entry.data.data(), 1, entry.data.size(), f);
                entry.data.resize(got);
            }
            std::fclose(f);
            outFiles.push_back(std::move(entry));
        }
    }
    closedir(dir);
    return true;
}

inline bool WriteSdSaveTree(const std::string& rootDir, const std::vector<SaveFileEntry>& files) {
    swap_detail::EnsureDirTree(rootDir);
    for (const auto& f : files) {
        std::string rel = f.relPath;
        if (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
        if (rel.empty() || rel.find("..") != std::string::npos) continue;
        std::string dst = rootDir + "/" + rel;
        size_t slash = dst.find_last_of('/');
        if (slash != std::string::npos) {
            swap_detail::EnsureDirTree(dst.substr(0, slash));
        }
        if (!aura_atomic_write_bytes(dst.c_str(), f.data.data(), f.data.size())) {
            return false;
        }
    }
    return true;
}

inline std::vector<ActiveSaveOwnerRecord> ParseActiveSaveOwners(const std::string& json) {
    std::vector<ActiveSaveOwnerRecord> out;
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return out;
    ++pos;
    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) break;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') break;
        ++pos;
        if (key == "titles") {
            pos = detail::SkipWs(json, pos);
            if (pos >= json.size() || json[pos] != '[') break;
            ++pos;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size() || json[pos] == ']') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                if (json[pos] != '{') { detail::SkipJsonValue(json, pos); continue; }
                ++pos;
                ActiveSaveOwnerRecord rec;
                while (pos < json.size()) {
                    pos = detail::SkipWs(json, pos);
                    if (pos >= json.size()) break;
                    if (json[pos] == '}') { ++pos; break; }
                    if (json[pos] == ',') { ++pos; continue; }
                    std::string rk;
                    if (!detail::ParseJsonString(json, pos, rk)) break;
                    pos = detail::SkipWs(json, pos);
                    if (pos >= json.size() || json[pos] != ':') break;
                    ++pos;
                    std::string rv;
                    if (!detail::ParseJsonString(json, pos, rv)) break;
                    if (rk == "titleIdHex") rec.titleIdHex = rv;
                    else if (rk == "ownerUid") rec.ownerUid = SanitizeProfileUid8(rv);
                    else if (rk == "sha256" || rk == "sha256Hex") rec.sha256Hex = rv;
                }
                if (!rec.titleIdHex.empty() && !rec.ownerUid.empty()) {
                    out.push_back(std::move(rec));
                }
            }
        } else {
            detail::SkipJsonValue(json, pos);
        }
    }
    return out;
}

inline bool SaveActiveSaveOwners(const std::string& path, const std::vector<ActiveSaveOwnerRecord>& recs) {
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos) swap_detail::EnsureDirTree(path.substr(0, slash));
    std::string out = "{\n  \"schemaVersion\": 1,\n  \"titles\": [\n";
    for (size_t i = 0; i < recs.size(); ++i) {
        out += "    { \"titleIdHex\": \"" + recs[i].titleIdHex + "\", \"ownerUid\": \"" +
               SanitizeProfileUid8(recs[i].ownerUid) + "\", \"sha256\": \"" + recs[i].sha256Hex + "\" }";
        if (i + 1 < recs.size()) out += ",";
        out += "\n";
    }
    out += "  ]\n}\n";
    return aura_atomic_write_bytes(path.c_str(), out.data(), out.size());
}

inline bool ParseSwapJournal(const std::string& json, SwapJournalRecord& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    SwapJournalRecord j;
    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') break;
        if (json[pos] == ',') { ++pos; continue; }
        std::string k;
        if (!detail::ParseJsonString(json, pos, k)) return false;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);
        if (k == "mediaType" || k == "fileCount") {
            int iv = 0;
            if (!detail::ParseJsonInt(json, pos, iv)) return false;
            if (k == "mediaType") j.mediaType = static_cast<uint8_t>(std::max(0, iv));
            else j.fileCount = static_cast<uint32_t>(std::max(0, iv));
        } else {
            std::string sv;
            if (!detail::ParseJsonString(json, pos, sv)) return false;
            if (k == "state") j.state = sv;
            else if (k == "titleIdHex") {
                j.titleIdHex = sv;
                j.titleId = std::strtoull(sv.c_str(), nullptr, 16);
            } else if (k == "fromUid") j.fromUid = SanitizeProfileUid8(sv);
            else if (k == "toUid") j.toUid = SanitizeProfileUid8(sv);
            else if (k == "outgoingSha256") j.outgoingSha256 = sv;
            else if (k == "incomingSha256") j.incomingSha256 = sv;
        }
    }
    if (j.titleIdHex.empty() || j.fromUid.empty() || j.toUid.empty()) return false;
    out = std::move(j);
    return true;
}

inline bool WriteSwapJournal(const std::string& path, const SwapJournalRecord& j) {
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos) swap_detail::EnsureDirTree(path.substr(0, slash));
    char buf[1024];
    std::snprintf(
        buf, sizeof(buf),
        "{\n"
        "  \"state\": \"%s\",\n"
        "  \"titleIdHex\": \"%s\",\n"
        "  \"mediaType\": %u,\n"
        "  \"fromUid\": \"%s\",\n"
        "  \"toUid\": \"%s\",\n"
        "  \"outgoingSha256\": \"%s\",\n"
        "  \"incomingSha256\": \"%s\",\n"
        "  \"fileCount\": %u\n"
        "}\n",
        j.state.c_str(),
        j.titleIdHex.c_str(),
        static_cast<unsigned>(j.mediaType),
        j.fromUid.c_str(),
        j.toUid.c_str(),
        j.outgoingSha256.c_str(),
        j.incomingSha256.c_str(),
        static_cast<unsigned>(j.fileCount));
    return aura_atomic_write_bytes(path.c_str(), buf, std::strlen(buf));
}

inline std::string ActiveSaveOwnersFile(const std::string& sdRoot) {
    return sdRoot + ProfilePaths::ActiveSaveOwnerPath();
}
inline std::string SwapJournalFile(const std::string& sdRoot) {
    return sdRoot + ProfilePaths::SwapJournalPath();
}
inline std::string CtrLaunchSessionFile(const std::string& sdRoot) {
    return sdRoot + "/_aura/profiles/.ctr_launch_session.json";
}
inline std::string Profile3dsTitleSaveDir(const std::string& sdRoot, const std::string& uid8, const std::string& tidHex) {
    return sdRoot + ProfilePaths::Ctr3dsSavesDir(SanitizeProfileUid8(uid8)) + "/" + tidHex;
}

/// @brief Records that an installed SD 3DS title was launched from Aura under uid8.
inline bool RecordAuraCtrLaunchSession(const std::string& sdRoot, uint64_t titleId, const std::string& uidRaw) {
    if (titleId == 0) return false;
    const std::string uid8 = SanitizeProfileUid8(uidRaw);
    const std::string tidHex = FormatTitleId16Hex(titleId);
    swap_detail::EnsureDirTree(sdRoot + "/_aura/profiles");
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "{\"titleId\":\"%s\",\"uid\":\"%s\",\"mediaType\":1}\n",
                  tidHex.c_str(), uid8.c_str());
    return aura_atomic_write_bytes(CtrLaunchSessionFile(sdRoot).c_str(), buf, std::strlen(buf));
}

/// @brief On Aura boot, trusts live save changes made during an Aura-launched 3DS play session.
inline bool ConsumeAndTrustPendingCtrLaunchSession(const std::string& sdRoot, ISaveSwapHost& host) {
    const std::string sPath = CtrLaunchSessionFile(sdRoot);
    aura_recover_atomic_file(sPath.c_str());
    const std::string raw = swap_detail::ReadTextFile(sPath);
    if (raw.empty()) return false;

    std::string tidHex;
    std::string uid8;
    size_t pos = detail::SkipWs(raw, 0);
    if (pos < raw.size() && raw[pos] == '{') {
        ++pos;
        while (pos < raw.size()) {
            pos = detail::SkipWs(raw, pos);
            if (pos >= raw.size() || raw[pos] == '}') break;
            if (raw[pos] == ',') { ++pos; continue; }
            std::string k;
            if (!detail::ParseJsonString(raw, pos, k)) break;
            pos = detail::SkipWs(raw, pos);
            if (pos >= raw.size() || raw[pos] != ':') break;
            ++pos;
            pos = detail::SkipWs(raw, pos);
            std::string val;
            if (pos < raw.size() && raw[pos] == '"' && detail::ParseJsonString(raw, pos, val)) {
                if (k == "titleId") tidHex = val;
                else if (k == "uid") uid8 = val;
            } else {
                detail::SkipJsonValue(raw, pos);
            }
        }
    }
    uid8 = SanitizeProfileUid8(uid8);
    std::remove(sPath.c_str());
    if (tidHex.size() != 16 || uid8.empty()) return false;

    uint64_t titleId = 0;
    for (char c : tidHex) {
        titleId <<= 4;
        if (c >= '0' && c <= '9') titleId |= static_cast<uint64_t>(c - '0');
        else if (c >= 'A' && c <= 'F') titleId |= static_cast<uint64_t>(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') titleId |= static_cast<uint64_t>(c - 'a' + 10);
        else return false;
    }

    bool dup = false;
    std::string err;
    std::vector<SaveFileEntry> liveFiles;
    if (!host.CheckTitleEligibleAndDuplicateData(titleId, 1, dup, err) || !dup) return false;
    if (!host.ExportLiveSaveFiles(titleId, 1, liveFiles, err)) return false;

    const std::string sha = ComputeSaveFingerprint(liveFiles);
    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    auto owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ownersPath));
    bool found = false;
    for (auto& r : owners) {
        if (r.titleIdHex == tidHex) {
            if (r.ownerUid != uid8) return false;
            r.sha256Hex = sha;
            found = true;
            break;
        }
    }
    if (!found) owners.push_back({tidHex, uid8, sha});
    return SaveActiveSaveOwners(ownersPath, owners);
}

/// @brief Boot-time crash recovery for interrupted 3DS User SaveData swaps.
inline bool RecoverInterruptedSwap(const std::string& sdRoot, ISaveSwapHost& host, std::string& outNote) {
    std::string jPath = SwapJournalFile(sdRoot);
    aura_recover_atomic_file(jPath.c_str());
    std::string raw = swap_detail::ReadTextFile(jPath);
    if (raw.empty()) {
        outNote.clear();
        return true;
    }

    SwapJournalRecord j;
    if (!ParseSwapJournal(raw, j)) {
        std::remove(jPath.c_str());
        outNote = "Removed malformed swap journal cleanly";
        return false;
    }

    std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    aura_recover_atomic_file(ownersPath.c_str());
    auto owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ownersPath));

    std::vector<SaveFileEntry> liveFiles;
    std::string err;
    std::string liveSha;
    if (host.ExportLiveSaveFiles(j.titleId, j.mediaType, liveFiles, err)) {
        liveSha = ComputeSaveFingerprint(liveFiles);
    }

    const std::string fromDir = Profile3dsTitleSaveDir(sdRoot, j.fromUid, j.titleIdHex);
    const std::string fromBak = fromDir + ".bak";
    const std::string fromIncoming = fromDir + ".incoming";

    if (!liveSha.empty() && liveSha == j.incomingSha256) {
        // Step 4 committed before power loss in Step 5 or Step 6 -> complete forward safely!
        std::string secErr;
        host.DeleteSdSecureValue(j.titleId, secErr);
        bool found = false;
        for (auto& r : owners) {
            if (r.titleIdHex == j.titleIdHex) {
                r.ownerUid = j.toUid;
                r.sha256Hex = j.incomingSha256;
                found = true;
                break;
            }
        }
        if (!found) owners.push_back({j.titleIdHex, j.toUid, j.incomingSha256});
        SaveActiveSaveOwners(ownersPath, owners);
        swap_detail::RemoveDirRecursive(fromBak);
        swap_detail::RemoveDirRecursive(fromIncoming);
        std::remove(jPath.c_str());
        outNote = "Recovered and finalized save swap to " + j.toUid;
        return true;
    }

    // Otherwise live still holds outgoing (or pre-commit rollback): restore from .bak or commit outgoing safely.
    if (swap_detail::DirExists(fromBak) && !swap_detail::DirExists(fromDir)) {
        std::rename(fromBak.c_str(), fromDir.c_str());
    }
    if (!j.outgoingSha256.empty() && liveSha != j.outgoingSha256 && swap_detail::DirExists(fromDir)) {
        std::vector<SaveFileEntry> snap;
        if (CollectSdSaveTree(fromDir, "", snap) && ComputeSaveFingerprint(snap) == j.outgoingSha256) {
            bool dup = false;
            if (host.CheckTitleEligibleAndDuplicateData(j.titleId, j.mediaType, dup, err) && dup) {
                if (host.WriteAndCommitLiveSaveFiles(j.titleId, j.mediaType, snap, err)) {
                    std::string secErr;
                    host.DeleteSdSecureValue(j.titleId, secErr);
                }
            }
        }
    }
    swap_detail::RemoveDirRecursive(fromBak);
    swap_detail::RemoveDirRecursive(fromIncoming);
    std::remove(jPath.c_str());
    outNote = "Rolled back interrupted swap safely to " + j.fromUid;
    return true;
}

/// @brief Executes the mandatory 6-step crash-safe Checkpoint-grade 3DS User SaveData swap.
/// @param testFailAtStep Optional test hook (1..6) simulating crash/power loss at the given step.
inline SwapResult Swap3dsSaveProfile(
    const std::string& sdRoot,
    ISaveSwapHost& host,
    uint64_t titleId,
    uint8_t mediaType,
    const std::string& fromUidRaw,
    const std::string& toUidRaw,
    const std::string& quarantineStamp = "20261215_000000",
    int testFailAtStep = 0) {

    SwapResult res;
    res.titleIdHex = FormatTitleId16Hex(titleId);
    res.outgoingUid = SanitizeProfileUid8(fromUidRaw);
    res.incomingUid = SanitizeProfileUid8(toUidRaw);

    // Strict eligibility guard: SD digital 3DS titles ONLY (never carts, ExtData, or uninitialized)
    if (titleId == 0 || mediaType != 1) {
        res.outcome = SwapOutcome::IneligibleTitle;
        res.error = "Only installed SD digital 3DS titles support save profile swapping";
        return res;
    }
    if (res.outgoingUid == res.incomingUid) {
        res.outcome = SwapOutcome::NoOpSameProfile;
        return res;
    }

    bool duplicateData = false;
    if (!host.CheckTitleEligibleAndDuplicateData(titleId, mediaType, duplicateData, res.error)) {
        res.outcome = SwapOutcome::IneligibleTitle;
        return res;
    }
    if (!duplicateData) {
        res.outcome = SwapOutcome::DuplicateDataUnsupported;
        res.error = "Title SaveData archive does not support duplicateData";
        return res;
    }

    std::string recoverNote;
    RecoverInterruptedSwap(sdRoot, host, recoverNote);

    // Step 1: Fingerprint Live Save & Quarantine Mismatch
    std::vector<SaveFileEntry> liveFiles;
    if (!host.ExportLiveSaveFiles(titleId, mediaType, liveFiles, res.error)) {
        res.outcome = SwapOutcome::IneligibleTitle;
        return res;
    }
    res.liveSha256Before = ComputeSaveFingerprint(liveFiles);

    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    auto owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ownersPath));
    for (const auto& rec : owners) {
        if (rec.titleIdHex == res.titleIdHex && rec.sha256Hex != res.liveSha256Before) {
            std::string qDir = sdRoot + ProfilePaths::QuarantineDir() + "/" + res.titleIdHex + "_" + quarantineStamp;
            if (!WriteSdSaveTree(qDir, liveFiles)) {
                res.outcome = SwapOutcome::StepFailed;
                res.error = "Failed quarantining modified HOME Menu save";
                return res;
            }
            res.quarantineDir = qDir;
            res.outcome = SwapOutcome::QuarantinedNeedsOwnerChoice;
            res.error = "Live save changed outside Aura — quarantined for owner selection";
            return res;
        }
    }
    if (testFailAtStep == 1) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 1";
        return res;
    }

    // Step 2: Verified Snapshot (.incoming) -> outgoing dir with .bak retention
    const std::string outDir = Profile3dsTitleSaveDir(sdRoot, res.outgoingUid, res.titleIdHex);
    const std::string inTmpDir = outDir + ".incoming";
    const std::string outBakDir = outDir + ".bak";
    swap_detail::RemoveDirRecursive(inTmpDir);
    if (!WriteSdSaveTree(inTmpDir, liveFiles)) {
        swap_detail::RemoveDirRecursive(inTmpDir);
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed writing verified .incoming snapshot";
        return res;
    }
    std::vector<SaveFileEntry> verifiedSnap;
    CollectSdSaveTree(inTmpDir, "", verifiedSnap);
    if (verifiedSnap.size() != liveFiles.size() || ComputeSaveFingerprint(verifiedSnap) != res.liveSha256Before) {
        swap_detail::RemoveDirRecursive(inTmpDir);
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Snapshot readback verification mismatch";
        return res;
    }

    swap_detail::RemoveDirRecursive(outBakDir);
    if (swap_detail::DirExists(outDir)) {
        if (std::rename(outDir.c_str(), outBakDir.c_str()) != 0) {
            swap_detail::RemoveDirRecursive(inTmpDir);
            res.outcome = SwapOutcome::StepFailed;
            res.error = "Failed creating outgoing save .bak";
            return res;
        }
    }
    if (std::rename(inTmpDir.c_str(), outDir.c_str()) != 0) {
        if (swap_detail::DirExists(outBakDir)) std::rename(outBakDir.c_str(), outDir.c_str());
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed committing .incoming to outgoing profile";
        return res;
    }
    if (testFailAtStep == 2) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 2";
        return res;
    }

    // Load incoming profile's saved tree (empty vector = fresh save slot for this secondary profile).
    const std::string targetDir = Profile3dsTitleSaveDir(sdRoot, res.incomingUid, res.titleIdHex);
    std::vector<SaveFileEntry> incomingFiles;
    if (swap_detail::DirExists(targetDir)) {
        CollectSdSaveTree(targetDir, "", incomingFiles);
    }
    res.incomingSha256After = ComputeSaveFingerprint(incomingFiles);

    // Step 3: Write .swap_journal.json
    SwapJournalRecord journal;
    journal.state = "RESTORING";
    journal.titleIdHex = res.titleIdHex;
    journal.titleId = titleId;
    journal.mediaType = mediaType;
    journal.fromUid = res.outgoingUid;
    journal.toUid = res.incomingUid;
    journal.outgoingSha256 = res.liveSha256Before;
    journal.incomingSha256 = res.incomingSha256After;
    journal.fileCount = static_cast<uint32_t>(incomingFiles.size());
    const std::string jPath = SwapJournalFile(sdRoot);
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed writing .swap_journal.json";
        return res;
    }
    if (testFailAtStep == 3) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 3 (journal written before live restore)";
        return res;
    }

    // Step 4: Atomic Restore & Single Commit
    bool dupStill = false;
    if (!host.CheckTitleEligibleAndDuplicateData(titleId, mediaType, dupStill, res.error) || !dupStill) {
        res.outcome = SwapOutcome::DuplicateDataUnsupported;
        return res;
    }
    if (!host.WriteAndCommitLiveSaveFiles(titleId, mediaType, incomingFiles, res.error)) {
        res.outcome = SwapOutcome::StepFailed;
        return res;
    }
    if (testFailAtStep == 4) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 4 (after commit, before secure-value delete)";
        return res;
    }

    // Step 5: Delete SD Anti-Savegame-Restore Secure Value
    if (!host.DeleteSdSecureValue(titleId, res.error)) {
        res.outcome = SwapOutcome::StepFailed;
        return res;
    }
    if (testFailAtStep == 5) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 5 (after secure-value delete, before journal cleanup)";
        return res;
    }

    // Step 6: Finalize owner record & delete .bak + .swap_journal.json
    bool updated = false;
    for (auto& rec : owners) {
        if (rec.titleIdHex == res.titleIdHex) {
            rec.ownerUid = res.incomingUid;
            rec.sha256Hex = res.incomingSha256After;
            updated = true;
            break;
        }
    }
    if (!updated) {
        owners.push_back({res.titleIdHex, res.incomingUid, res.incomingSha256After});
    }
    if (!SaveActiveSaveOwners(ownersPath, owners)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed updating active_save_owner.json";
        return res;
    }
    if (testFailAtStep == 6) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 6 (before .bak/.journal removal)";
        return res;
    }

    swap_detail::RemoveDirRecursive(outBakDir);
    std::remove(jPath.c_str());
    res.outcome = SwapOutcome::Swapped;
    return res;
}

/// @brief Explicitly assigns a quarantined HOME Menu save directory to the chosen profile.
inline bool ResolveQuarantinedSave(
    const std::string& sdRoot,
    const std::string& quarantineDir,
    uint64_t titleId,
    const std::string& assignedUidRaw,
    std::string& outError) {

    if (!swap_detail::DirExists(quarantineDir)) {
        outError = "Quarantine folder not found";
        return false;
    }
    std::vector<SaveFileEntry> qFiles;
    CollectSdSaveTree(quarantineDir, "", qFiles);
    if (qFiles.empty()) {
        outError = "Quarantine folder contains no save files";
        return false;
    }
    const std::string uid8 = SanitizeProfileUid8(assignedUidRaw);
    const std::string tidHex = FormatTitleId16Hex(titleId);
    const std::string destDir = Profile3dsTitleSaveDir(sdRoot, uid8, tidHex);
    const std::string sha = ComputeSaveFingerprint(qFiles);
    if (!WriteSdSaveTree(destDir, qFiles)) {
        outError = "Failed copying quarantined save to profile";
        return false;
    }

    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    auto owners = ParseActiveSaveOwners(swap_detail::ReadTextFile(ownersPath));
    bool found = false;
    for (auto& r : owners) {
        if (r.titleIdHex == tidHex) {
            r.ownerUid = uid8;
            r.sha256Hex = sha;
            found = true;
            break;
        }
    }
    if (!found) owners.push_back({tidHex, uid8, sha});
    if (!SaveActiveSaveOwners(ownersPath, owners)) {
        outError = "Failed updating active_save_owner.json";
        return false;
    }
    swap_detail::RemoveDirRecursive(quarantineDir);
    return true;
}

}  // namespace aura
