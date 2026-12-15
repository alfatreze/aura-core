#pragma once

#include "aura_atomic_fs.h"
#include "profiles.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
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

inline bool EnsureDirTree(const std::string& path) {
    if (path.empty()) return false;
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
            if (mkdir(cur.c_str(), 0777) != 0 && errno != EEXIST) {
                struct stat st{};
                if (stat(cur.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                    return false;
                }
            }
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

inline bool DirExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline bool RemoveDirRecursive(const std::string& path) {
    DIR* dir = opendir(path.c_str());
    if (!dir) {
        return errno == ENOENT;
    }
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
        std::string child = path + "/" + ent->d_name;
        struct stat st{};
        if (lstat(child.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode) && !S_ISLNK(st.st_mode)) {
            RemoveDirRecursive(child);
        } else {
            std::remove(child.c_str());
        }
    }
    closedir(dir);
    return rmdir(path.c_str()) == 0;
}

inline bool IsIgnoredHostMetadataName(const char* name) {
    if (!name) return true;
    return std::strncmp(name, "._", 2) == 0 ||
           std::strcmp(name, ".Spotlight-V100") == 0 ||
           std::strcmp(name, ".DS_Store") == 0 ||
           std::strcmp(name, ".Trashes") == 0 ||
           std::strcmp(name, ".fseventsd") == 0;
}

inline bool ReadTextFileStrict(const std::string& path, std::string& out, size_t maxBytes = 128u * 1024u) {
    out.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[1024];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        if (out.size() + n > maxBytes) {
            std::fclose(f);
            out.clear();
            return false;
        }
        out.append(buf, n);
    }
    bool ioErr = std::ferror(f) != 0;
    if (std::fclose(f) != 0 || ioErr) {
        out.clear();
        return false;
    }
    return true;
}

inline std::string ReadTextFile(const std::string& path) {
    std::string out;
    if (!ReadTextFileStrict(path, out)) return {};
    return out;
}

inline bool IsCanonicalHexN(std::string_view s, size_t n) {
    if (s.size() != n) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            return false;
        }
    }
    return true;
}

inline std::string ToUpperAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return out;
}

inline std::string ToLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return out;
}

inline bool IsStrictUid8Token(std::string_view s) {
    if (s.empty() || s.size() > 8) return false;
    for (char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
            return false;
        }
    }
    return true;
}

inline bool ParseHex16Strict(std::string_view s, uint64_t& outTid) {
    if (!IsCanonicalHexN(s, 16)) return false;
    uint64_t tid = 0;
    for (char c : s) {
        tid <<= 4;
        if (c >= '0' && c <= '9') tid |= static_cast<uint64_t>(c - '0');
        else if (c >= 'A' && c <= 'F') tid |= static_cast<uint64_t>(c - 'A' + 10);
        else tid |= static_cast<uint64_t>(c - 'a' + 10);
    }
    if (tid == 0) return false;
    outTid = tid;
    return true;
}

inline bool IsValidJournalPhase(std::string_view p) {
    return p == "PREPARING" || p == "STAGED_A" || p == "COMMITTING_B" ||
           p == "COMMITTED_B" || p == "FINALIZING";
}

enum class StrictReadStatus : uint8_t {
    Ok = 0,
    Missing,
    IoError,
    Oversize,
};

inline StrictReadStatus ReadTextFileStrictWithStatus(
    const std::string& path,
    std::string& out,
    size_t maxBytes = 4ULL * 1024ULL * 1024ULL) {

    out.clear();
    if (path.empty()) return StrictReadStatus::IoError;
    struct stat st{};
    errno = 0;
    if (stat(path.c_str(), &st) != 0) {
        return (errno == ENOENT) ? StrictReadStatus::Missing : StrictReadStatus::IoError;
    }
    if (S_ISDIR(st.st_mode)) return StrictReadStatus::IoError;
    if (st.st_size < 0 || static_cast<uint64_t>(st.st_size) > maxBytes) {
        return StrictReadStatus::Oversize;
    }
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return (errno == ENOENT) ? StrictReadStatus::Missing : StrictReadStatus::IoError;
    }
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        if (out.size() + n > maxBytes) {
            std::fclose(f);
            out.clear();
            return StrictReadStatus::Oversize;
        }
        out.append(buf, n);
    }
    bool ioErr = std::ferror(f) != 0;
    if (std::fclose(f) != 0 || ioErr) {
        out.clear();
        return StrictReadStatus::IoError;
    }
    return StrictReadStatus::Ok;
}

}  // namespace swap_detail

struct SaveFileEntry {
    std::string relPath;  // Leading '/', e.g. "/main.dat" or "/subdir"
    std::vector<uint8_t> data;
    bool isDir = false;
};

struct SaveSnapshotManifest {
    uint32_t schemaVersion = 2;
    std::string titleIdHex;
    uint32_t fileCount = 0;
    uint32_t dirCount = 0;
    uint64_t totalBytes = 0;
    std::string sha256;
};

enum class ProfileSnapshotState : uint8_t {
    Absent = 0,
    Valid,
    UnreadableOrCorrupt,
};

struct ActiveSaveOwnerRecord {
    std::string titleIdHex;
    std::string ownerUid;
    std::string sha256Hex;
};

struct SwapJournalRecord {
    uint32_t schemaVersion = 2;
    std::string state;  // Legacy compatibility label (e.g. "RESTORING")
    std::string phase;  // "PREPARING" | "STAGED_A" | "COMMITTING_B" | "COMMITTED_B" | "FINALIZING"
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
    BlockedByRecovery,
    CorruptIncomingSnapshot,
    StaleOwnerNeedsRetry,
    FreshSaveNeedsConfirmation,
};

enum class RecoverOutcome : uint8_t {
    Clean = 0,
    FinalizedForward,
    RolledBack,
    BlockedNeedsIntervention,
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

inline uint64_t ComputeSaveTreeBytes(const std::vector<SaveFileEntry>& files) {
    uint64_t total = 0;
    for (const auto& f : files) {
        if (!f.isDir) {
            total += static_cast<uint64_t>(f.data.size());
        }
    }
    return total;
}

inline std::string ComputeSaveFingerprint(const std::vector<SaveFileEntry>& files) {
    std::vector<const SaveFileEntry*> ordered;
    ordered.reserve(files.size());
    for (const auto& f : files) {
        ordered.push_back(&f);
    }
    std::sort(ordered.begin(), ordered.end(), [](const SaveFileEntry* a, const SaveFileEntry* b) {
        if (a->relPath != b->relPath) return a->relPath < b->relPath;
        return static_cast<int>(a->isDir) < static_cast<int>(b->isDir);
    });
    swap_detail::Sha256 sha;
    for (const SaveFileEntry* fp : ordered) {
        const auto& f = *fp;
        if (f.isDir) {
            const uint8_t tag = 'D';
            sha.Update(&tag, 1);
            sha.Update(f.relPath.data(), f.relPath.size());
            const uint8_t sep = 0;
            sha.Update(&sep, 1);
        } else {
            const uint8_t tag = 'F';
            sha.Update(&tag, 1);
            sha.Update(f.relPath.data(), f.relPath.size());
            const uint8_t sep = 0;
            sha.Update(&sep, 1);
            uint64_t sz = static_cast<uint64_t>(f.data.size());
            uint8_t le[8]{};
            for (int i = 0; i < 8; ++i) {
                le[i] = static_cast<uint8_t>((sz >> (i * 8)) & 0xFFu);
            }
            sha.Update(le, 8);
            if (!f.data.empty()) {
                sha.Update(f.data.data(), f.data.size());
            }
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

inline std::string ComputeLegacyUntaggedFingerprint(const std::vector<SaveFileEntry>& files) {
    std::vector<const SaveFileEntry*> ordered;
    ordered.reserve(files.size());
    for (const auto& f : files) {
        if (!f.isDir) ordered.push_back(&f);
    }
    std::sort(ordered.begin(), ordered.end(), [](const SaveFileEntry* a, const SaveFileEntry* b) {
        return a->relPath < b->relPath;
    });
    swap_detail::Sha256 sha;
    for (const SaveFileEntry* fp : ordered) {
        const auto& f = *fp;
        sha.Update(f.relPath.data(), f.relPath.size());
        const uint8_t sep = 0;
        sha.Update(&sep, 1);
        uint64_t sz = static_cast<uint64_t>(f.data.size());
        uint8_t le[8]{};
        for (int i = 0; i < 8; ++i) {
            le[i] = static_cast<uint8_t>((sz >> (i * 8)) & 0xFFu);
        }
        sha.Update(le, 8);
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

inline bool CollectSdSaveTree(
    const std::string& rootDir,
    const std::string& relPrefix,
    std::vector<SaveFileEntry>& outFiles,
    std::string* outError = nullptr,
    int depth = 0,
    uint64_t maxTotalBytes = 64ULL * 1024ULL * 1024ULL,
    uint64_t* runningTotalBytes = nullptr) {

    uint64_t localTotalBytes = 0;
    if (!runningTotalBytes) {
        runningTotalBytes = &localTotalBytes;
    }

    auto fail = [&](std::string msg) -> bool {
        if (outError) *outError = std::move(msg);
        return false;
    };

    if (depth > 12) {
        return fail("Save tree exceeds maximum depth (12)");
    }

    struct stat rootSt{};
    if (lstat(rootDir.c_str(), &rootSt) != 0) {
        return fail("Failed stat on save directory: " + rootDir);
    }
    if (S_ISLNK(rootSt.st_mode) || !S_ISDIR(rootSt.st_mode)) {
        return fail("Save tree path is not a regular directory: " + rootDir);
    }

    DIR* dir = opendir(rootDir.c_str());
    if (!dir) {
        return fail("Failed opening save directory: " + rootDir);
    }

    uint32_t nonIgnoredChildren = 0;
    struct dirent* ent = nullptr;
    for (;;) {
        errno = 0;
        ent = readdir(dir);
        if (!ent) {
            if (errno != 0) {
                closedir(dir);
                return fail("Directory enumeration error in: " + rootDir);
            }
            break;
        }
        if (std::strcmp(ent->d_name, ".") == 0 || std::strcmp(ent->d_name, "..") == 0) continue;
        if (swap_detail::IsIgnoredHostMetadataName(ent->d_name)) continue;

        ++nonIgnoredChildren;
        std::string full = rootDir + "/" + ent->d_name;
        std::string rel = relPrefix + "/" + ent->d_name;

        struct stat st{};
        if (lstat(full.c_str(), &st) != 0) {
            closedir(dir);
            return fail("Failed lstat on save entry: " + full);
        }
        if (S_ISLNK(st.st_mode)) {
            closedir(dir);
            return fail("Symlink rejected in save tree: " + full);
        }

        if (S_ISDIR(st.st_mode)) {
            if (!CollectSdSaveTree(full, rel, outFiles, outError, depth + 1, maxTotalBytes, runningTotalBytes)) {
                closedir(dir);
                return false;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (st.st_size < 0 || static_cast<uint64_t>(st.st_size) > (128ULL * 1024ULL * 1024ULL)) {
                closedir(dir);
                return fail("Unreasonable save file size at: " + full);
            }
            const uint64_t uSize = static_cast<uint64_t>(st.st_size);
            if (maxTotalBytes > 0 && (*runningTotalBytes + uSize > maxTotalBytes || uSize > maxTotalBytes)) {
                closedir(dir);
                return fail("Save tree exceeds memory budget before allocation");
            }
            *runningTotalBytes += uSize;
            const size_t expectedSize = static_cast<size_t>(uSize);
            FILE* f = std::fopen(full.c_str(), "rb");
            if (!f) {
                closedir(dir);
                return fail("Failed opening save file: " + full);
            }
            SaveFileEntry entry;
            entry.relPath = std::move(rel);
            entry.isDir = false;
            entry.data.resize(expectedSize);

            size_t totalRead = 0;
            while (totalRead < expectedSize) {
                size_t got = std::fread(entry.data.data() + totalRead, 1, expectedSize - totalRead, f);
                if (got == 0) {
                    std::fclose(f);
                    closedir(dir);
                    return fail("Short read while reading save file: " + full);
                }
                totalRead += got;
            }
            unsigned char extra = 0;
            if (std::fread(&extra, 1, 1, f) != 0 || std::ferror(f)) {
                std::fclose(f);
                closedir(dir);
                return fail("Trailing bytes or read error on save file: " + full);
            }
            if (std::fclose(f) != 0) {
                closedir(dir);
                return fail("Close error reading save file: " + full);
            }
            outFiles.push_back(std::move(entry));
        } else {
            closedir(dir);
            return fail("Unsupported special file type in save tree: " + full);
        }
    }
    closedir(dir);

    if (!relPrefix.empty() && nonIgnoredChildren == 0) {
        SaveFileEntry emptyDir;
        emptyDir.relPath = relPrefix;
        emptyDir.isDir = true;
        outFiles.push_back(std::move(emptyDir));
    }
    return true;
}

/// @brief Writes a save tree inside a fresh staged root directory directly (without sibling .part/.bak collisions, `P2-08`).
inline bool WriteSdSaveTree(const std::string& rootDir, const std::vector<SaveFileEntry>& files) {
    if (!swap_detail::EnsureDirTree(rootDir)) return false;
    for (const auto& f : files) {
        std::string rel = f.relPath;
        if (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
        if (rel.empty() || rel.find("..") != std::string::npos) return false;
        std::string dst = rootDir + "/" + rel;
        if (f.isDir) {
            if (!swap_detail::EnsureDirTree(dst)) return false;
            continue;
        }
        size_t slash = dst.find_last_of('/');
        if (slash != std::string::npos) {
            if (!swap_detail::EnsureDirTree(dst.substr(0, slash))) return false;
        }
        FILE* fp = std::fopen(dst.c_str(), "wb");
        if (!fp) return false;
        bool ok = true;
        if (!f.data.empty() && std::fwrite(f.data.data(), 1, f.data.size(), fp) != f.data.size()) {
            ok = false;
        }
        if (ok && !aura_fs_sync_file(fp)) ok = false;
        if (std::fclose(fp) != 0) ok = false;
        if (!ok) return false;
        aura_fs_sync_parent_dir(dst.c_str());
    }
    return true;
}

inline SaveSnapshotManifest BuildSnapshotManifest(
    const std::string& titleIdHex,
    const std::vector<SaveFileEntry>& files,
    const std::string& sha256Hex) {
    SaveSnapshotManifest m;
    m.schemaVersion = 2;
    m.titleIdHex = swap_detail::ToUpperAscii(titleIdHex);
    m.sha256 = swap_detail::ToLowerAscii(sha256Hex);
    for (const auto& f : files) {
        if (f.isDir) {
            ++m.dirCount;
        } else {
            ++m.fileCount;
            m.totalBytes += static_cast<uint64_t>(f.data.size());
        }
    }
    return m;
}

inline bool WriteSnapshotManifest(const std::string& path, const SaveSnapshotManifest& m) {
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos && !swap_detail::EnsureDirTree(path.substr(0, slash))) {
        return false;
    }
    char buf[512];
    int n = std::snprintf(
        buf, sizeof(buf),
        "{\n"
        "  \"schemaVersion\": 2,\n"
        "  \"titleIdHex\": \"%s\",\n"
        "  \"fileCount\": %u,\n"
        "  \"dirCount\": %u,\n"
        "  \"totalBytes\": %llu,\n"
        "  \"sha256\": \"%s\"\n"
        "}\n",
        m.titleIdHex.c_str(),
        static_cast<unsigned>(m.fileCount),
        static_cast<unsigned>(m.dirCount),
        static_cast<unsigned long long>(m.totalBytes),
        m.sha256.c_str());
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) return false;
    return aura_atomic_write_bytes(path.c_str(), buf, static_cast<size_t>(n));
}

inline bool ParseSnapshotManifest(const std::string& json, SaveSnapshotManifest& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    SaveSnapshotManifest m;
    m.schemaVersion = 0;
    bool hasFileCount = false;
    bool hasDirCount = false;
    bool hasTotalBytes = false;
    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; break; }
        if (json[pos] == ',') { ++pos; continue; }
        std::string k;
        if (!detail::ParseJsonString(json, pos, k)) return false;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);
        if (k == "schemaVersion" || k == "fileCount" || k == "dirCount" || k == "totalBytes") {
            if (pos >= json.size() || json[pos] < '0' || json[pos] > '9') return false;
            uint64_t uv = 0;
            while (pos < json.size() && json[pos] >= '0' && json[pos] <= '9') {
                uv = uv * 10ULL + static_cast<uint64_t>(json[pos] - '0');
                ++pos;
            }
            if (k == "schemaVersion") m.schemaVersion = static_cast<uint32_t>(uv);
            else if (k == "fileCount") { m.fileCount = static_cast<uint32_t>(uv); hasFileCount = true; }
            else if (k == "dirCount") { m.dirCount = static_cast<uint32_t>(uv); hasDirCount = true; }
            else { m.totalBytes = uv; hasTotalBytes = true; }
        } else if (pos < json.size() && json[pos] == '"') {
            std::string sv;
            if (!detail::ParseJsonString(json, pos, sv)) return false;
            if (k == "titleIdHex") m.titleIdHex = swap_detail::ToUpperAscii(sv);
            else if (k == "sha256") m.sha256 = swap_detail::ToLowerAscii(sv);
        } else {
            if (!detail::SkipJsonValue(json, pos)) return false;
        }
    }
    if (m.schemaVersion != 2 || !swap_detail::IsCanonicalHexN(m.titleIdHex, 16) ||
        !swap_detail::IsCanonicalHexN(m.sha256, 64) ||
        !hasFileCount || !hasDirCount || !hasTotalBytes) {
        return false;
    }
    out = std::move(m);
    return true;
}

inline bool ParseActiveSaveOwnersStrict(
    const std::string& json,
    std::vector<ActiveSaveOwnerRecord>& out,
    uint32_t* outDigestVersion = nullptr) {

    out.clear();
    if (outDigestVersion) *outDigestVersion = 2;
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    bool sawClose = false;
    bool sawSchema = false;
    bool sawTitles = false;
    int64_t schemaVer = -1;
    int64_t digestVer = -1;
    std::vector<std::string> seenTopKeys;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; sawClose = true; break; }
        if (json[pos] == ',') { ++pos; continue; }
        const size_t outerBefore = pos;
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        if (std::find(seenTopKeys.begin(), seenTopKeys.end(), key) != seenTopKeys.end()) return false;
        seenTopKeys.push_back(key);
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);
        if (key == "schemaVersion") {
            if (!detail::ParseJsonInt64(json, pos, schemaVer) || (schemaVer != 1 && schemaVer != 2)) return false;
            sawSchema = true;
        } else if (key == "digestVersion") {
            if (!detail::ParseJsonInt64(json, pos, digestVer) || (digestVer != 1 && digestVer != 2)) return false;
        } else if (key == "titles") {
            sawTitles = true;
            if (pos >= json.size() || json[pos] != '[') return false;
            ++pos;
            while (pos < json.size()) {
                pos = detail::SkipWs(json, pos);
                if (pos >= json.size()) return false;
                if (json[pos] == ']') { ++pos; break; }
                if (json[pos] == ',') { ++pos; continue; }
                const size_t arrBefore = pos;
                if (json[pos] != '{') return false;
                ++pos;
                ActiveSaveOwnerRecord rec;
                bool sawTid = false, sawUid = false, sawSha = false;
                std::vector<std::string> seenRecKeys;
                while (pos < json.size()) {
                    pos = detail::SkipWs(json, pos);
                    if (pos >= json.size()) return false;
                    if (json[pos] == '}') { ++pos; break; }
                    if (json[pos] == ',') { ++pos; continue; }
                    const size_t recBefore = pos;
                    std::string rk;
                    if (!detail::ParseJsonString(json, pos, rk)) return false;
                    if (std::find(seenRecKeys.begin(), seenRecKeys.end(), rk) != seenRecKeys.end()) return false;
                    seenRecKeys.push_back(rk);
                    pos = detail::SkipWs(json, pos);
                    if (pos >= json.size() || json[pos] != ':') return false;
                    ++pos;
                    std::string rv;
                    if (!detail::ParseJsonString(json, pos, rv)) return false;
                    if (rk == "titleIdHex") {
                        rec.titleIdHex = swap_detail::ToUpperAscii(rv);
                        sawTid = true;
                    } else if (rk == "ownerUid") {
                        if (!swap_detail::IsStrictUid8Token(rv)) return false;
                        rec.ownerUid = swap_detail::ToLowerAscii(rv);
                        sawUid = true;
                    } else if (rk == "sha256" || rk == "sha256Hex") {
                        rec.sha256Hex = swap_detail::ToLowerAscii(rv);
                        sawSha = true;
                    } else {
                        return false;
                    }
                    if (pos <= recBefore) return false;
                }
                if (!sawTid || !sawUid || !sawSha ||
                    !swap_detail::IsCanonicalHexN(rec.titleIdHex, 16) ||
                    !swap_detail::IsCanonicalHexN(rec.sha256Hex, 64)) {
                    return false;
                }
                out.push_back(std::move(rec));
                if (pos <= arrBefore) return false;
            }
        } else {
            return false;
        }
        if (pos <= outerBefore) return false;
    }
    if (!sawClose || !sawSchema || !sawTitles) return false;
    pos = detail::SkipWs(json, pos);
    if (pos != json.size()) return false;
    if (outDigestVersion) {
        if (digestVer == 1 || digestVer == 2) *outDigestVersion = static_cast<uint32_t>(digestVer);
        else *outDigestVersion = (schemaVer == 1) ? 1u : 2u;
    }
    return true;
}

inline std::vector<ActiveSaveOwnerRecord> ParseActiveSaveOwners(const std::string& json) {
    std::vector<ActiveSaveOwnerRecord> out;
    if (!ParseActiveSaveOwnersStrict(json, out)) {
        out.clear();
    }
    return out;
}

inline bool ValidateActiveSaveOwnersFile(const char* path, void* ctx) {
    (void)ctx;
    if (!path || path[0] == '\0') return false;
    std::string raw;
    if (swap_detail::ReadTextFileStrictWithStatus(path, raw, 4ULL * 1024ULL * 1024ULL) !=
        swap_detail::StrictReadStatus::Ok) {
        return false;
    }
    std::vector<ActiveSaveOwnerRecord> parsed;
    return ParseActiveSaveOwnersStrict(raw, parsed);
}

inline bool LoadActiveSaveOwnersStrict(
    const std::string& path,
    std::vector<ActiveSaveOwnerRecord>& out,
    std::string& outError,
    uint32_t* outDigestVersion = nullptr) {

    out.clear();
    outError.clear();
    if (outDigestVersion) *outDigestVersion = 2;
    if (aura_recover_atomic_file_validated(path.c_str(), ValidateActiveSaveOwnersFile, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        outError = "active_save_owner.json is corrupt or unreadable";
        return false;
    }
    std::string raw;
    const swap_detail::StrictReadStatus st =
        swap_detail::ReadTextFileStrictWithStatus(path, raw, 4ULL * 1024ULL * 1024ULL);
    if (st == swap_detail::StrictReadStatus::Missing) {
        return true;
    }
    if (st == swap_detail::StrictReadStatus::Oversize) {
        outError = "active_save_owner.json exceeds reader limit";
        return false;
    }
    if (st != swap_detail::StrictReadStatus::Ok) {
        outError = "Failed reading active_save_owner.json";
        return false;
    }
    if (!ParseActiveSaveOwnersStrict(raw, out, outDigestVersion)) {
        out.clear();
        outError = "active_save_owner.json failed schema validation";
        return false;
    }
    return true;
}

inline bool SaveActiveSaveOwners(const std::string& path, const std::vector<ActiveSaveOwnerRecord>& recs) {
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos && !swap_detail::EnsureDirTree(path.substr(0, slash))) return false;
    std::string out = "{\n  \"schemaVersion\": 2,\n  \"digestVersion\": 2,\n  \"titles\": [\n";
    for (size_t i = 0; i < recs.size(); ++i) {
        if (!swap_detail::IsCanonicalHexN(recs[i].titleIdHex, 16) ||
            !swap_detail::IsStrictUid8Token(recs[i].ownerUid) ||
            !swap_detail::IsCanonicalHexN(recs[i].sha256Hex, 64)) {
            return false;
        }
        out += "    { \"titleIdHex\": \"" + swap_detail::ToUpperAscii(recs[i].titleIdHex) +
               "\", \"ownerUid\": \"" + swap_detail::ToLowerAscii(recs[i].ownerUid) +
               "\", \"sha256\": \"" + swap_detail::ToLowerAscii(recs[i].sha256Hex) + "\" }";
        if (i + 1 < recs.size()) out += ",";
        out += "\n";
    }
    out += "  ]\n}\n";

    std::string partPath = path + ".part";
    FILE* fp = std::fopen(partPath.c_str(), "wb");
    if (!fp) return false;
    bool ok = (std::fwrite(out.data(), 1, out.size(), fp) == out.size());
    if (ok && !aura_fs_sync_file(fp)) ok = false;
    if (std::fclose(fp) != 0) ok = false;
    if (!ok) {
        std::remove(partPath.c_str());
        return false;
    }
    aura_fs_sync_parent_dir(partPath.c_str());
    AuraByteSpan span{out.data(), out.size()};
    if (!aura_atomic_replace_file_ex(
            partPath.c_str(),
            path.c_str(),
            aura_validate_exact_bytes,
            &span,
            ValidateActiveSaveOwnersFile,
            nullptr)) {
        std::remove(partPath.c_str());
        return false;
    }

    // Verify full owner map round-trip readback (every record, not just 1 title, `R2-05`).
    std::string verifyRaw;
    if (swap_detail::ReadTextFileStrictWithStatus(path, verifyRaw, 4ULL * 1024ULL * 1024ULL) !=
        swap_detail::StrictReadStatus::Ok) {
        return false;
    }
    std::vector<ActiveSaveOwnerRecord> verifyRecs;
    if (!ParseActiveSaveOwnersStrict(verifyRaw, verifyRecs) || verifyRecs.size() != recs.size()) {
        return false;
    }
    for (size_t i = 0; i < recs.size(); ++i) {
        if (verifyRecs[i].titleIdHex != swap_detail::ToUpperAscii(recs[i].titleIdHex) ||
            verifyRecs[i].ownerUid != swap_detail::ToLowerAscii(recs[i].ownerUid) ||
            verifyRecs[i].sha256Hex != swap_detail::ToLowerAscii(recs[i].sha256Hex)) {
            return false;
        }
    }
    return true;
}

inline bool ParseSwapJournal(const std::string& json, SwapJournalRecord& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    SwapJournalRecord j;
    j.schemaVersion = 0;
    j.mediaType = 0;
    std::string rawFrom;
    std::string rawTo;
    bool hasSchema = false;
    bool hasMediaType = false;
    bool hasFileCount = false;
    bool hasPhase = false;
    bool hasState = false;
    bool hasTitleId = false;
    bool hasFrom = false;
    bool hasTo = false;
    bool hasOutSha = false;
    bool hasInSha = false;
    bool sawCloseBrace = false;
    std::vector<std::string> seenKeys;

    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; sawCloseBrace = true; break; }
        if (json[pos] == ',') { ++pos; continue; }
        const size_t beforePos = pos;
        std::string k;
        if (!detail::ParseJsonString(json, pos, k)) return false;
        if (std::find(seenKeys.begin(), seenKeys.end(), k) != seenKeys.end()) return false;
        seenKeys.push_back(k);
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);
        if (k == "schemaVersion" || k == "mediaType" || k == "fileCount") {
            int64_t iv = -1;
            if (!detail::ParseJsonInt64(json, pos, iv) || iv < 0) return false;
            if (k == "schemaVersion") {
                if (iv != 1 && iv != 2) return false;
                j.schemaVersion = static_cast<uint32_t>(iv);
                hasSchema = true;
            } else if (k == "mediaType") {
                if (iv != 1) return false;
                j.mediaType = 1;
                hasMediaType = true;
            } else {
                if (iv > 1000000LL) return false;
                j.fileCount = static_cast<uint32_t>(iv);
                hasFileCount = true;
            }
        } else if (pos < json.size() && json[pos] == '"') {
            std::string sv;
            if (!detail::ParseJsonString(json, pos, sv)) return false;
            if (k == "state") { j.state = sv; hasState = true; }
            else if (k == "phase") { j.phase = sv; hasPhase = true; }
            else if (k == "titleIdHex") { j.titleIdHex = sv; hasTitleId = true; }
            else if (k == "fromUid") { rawFrom = sv; hasFrom = true; }
            else if (k == "toUid") { rawTo = sv; hasTo = true; }
            else if (k == "outgoingSha256") { j.outgoingSha256 = sv; hasOutSha = true; }
            else if (k == "incomingSha256") { j.incomingSha256 = sv; hasInSha = true; }
            else return false;
        } else {
            return false;
        }
        if (pos <= beforePos) return false;
    }

    pos = detail::SkipWs(json, pos);
    if (!sawCloseBrace || pos != json.size()) return false;
    if (!hasSchema || !hasMediaType || j.mediaType != 1 || !hasTitleId || !hasFrom || !hasTo || !hasOutSha || !hasInSha) {
        return false;
    }
    if (j.schemaVersion == 2) {
        if (!hasPhase || !hasFileCount || !swap_detail::IsValidJournalPhase(j.phase)) return false;
        if (hasState && j.state != "RESTORING") return false;
    } else {
        // v1 interrupted swap migration: require RESTORING + either valid phase or conservative COMMITTING_B.
        if (!hasState || j.state != "RESTORING") return false;
        if (hasPhase) {
            if (!swap_detail::IsValidJournalPhase(j.phase)) return false;
        } else {
            j.phase = "COMMITTING_B";
        }
    }
    if (!swap_detail::ParseHex16Strict(j.titleIdHex, j.titleId)) return false;
    j.titleIdHex = FormatTitleId16Hex(j.titleId);

    if (!swap_detail::IsStrictUid8Token(rawFrom) || !swap_detail::IsStrictUid8Token(rawTo)) return false;
    j.fromUid = swap_detail::ToLowerAscii(rawFrom);
    j.toUid = swap_detail::ToLowerAscii(rawTo);
    if (j.fromUid == j.toUid) return false;

    if (!swap_detail::IsCanonicalHexN(j.outgoingSha256, 64) ||
        !swap_detail::IsCanonicalHexN(j.incomingSha256, 64)) {
        return false;
    }
    j.outgoingSha256 = swap_detail::ToLowerAscii(j.outgoingSha256);
    j.incomingSha256 = swap_detail::ToLowerAscii(j.incomingSha256);

    out = std::move(j);
    return true;
}

inline bool ValidateSwapJournalFile(const char* path, void* ctx) {
    (void)ctx;
    if (!path || path[0] == '\0') return false;
    std::string raw;
    if (swap_detail::ReadTextFileStrictWithStatus(path, raw, 256u * 1024u) !=
        swap_detail::StrictReadStatus::Ok) {
        return false;
    }
    SwapJournalRecord j;
    return ParseSwapJournal(raw, j);
}

inline bool WriteSwapJournal(const std::string& path, const SwapJournalRecord& j) {
    if (!swap_detail::IsValidJournalPhase(j.phase) ||
        !swap_detail::IsStrictUid8Token(j.fromUid) ||
        !swap_detail::IsStrictUid8Token(j.toUid) ||
        j.fromUid == j.toUid ||
        j.mediaType != 1 ||
        !swap_detail::IsCanonicalHexN(j.titleIdHex, 16) ||
        !swap_detail::IsCanonicalHexN(j.outgoingSha256, 64) ||
        !swap_detail::IsCanonicalHexN(j.incomingSha256, 64)) {
        return false;
    }
    size_t slash = path.find_last_of('/');
    if (slash != std::string::npos && !swap_detail::EnsureDirTree(path.substr(0, slash))) return false;
    char buf[1024];
    int n = std::snprintf(
        buf, sizeof(buf),
        "{\n"
        "  \"schemaVersion\": 2,\n"
        "  \"state\": \"%s\",\n"
        "  \"phase\": \"%s\",\n"
        "  \"titleIdHex\": \"%s\",\n"
        "  \"mediaType\": %u,\n"
        "  \"fromUid\": \"%s\",\n"
        "  \"toUid\": \"%s\",\n"
        "  \"outgoingSha256\": \"%s\",\n"
        "  \"incomingSha256\": \"%s\",\n"
        "  \"fileCount\": %u\n"
        "}\n",
        j.state.empty() ? "RESTORING" : j.state.c_str(),
        j.phase.c_str(),
        swap_detail::ToUpperAscii(j.titleIdHex).c_str(),
        static_cast<unsigned>(j.mediaType),
        swap_detail::ToLowerAscii(j.fromUid).c_str(),
        swap_detail::ToLowerAscii(j.toUid).c_str(),
        swap_detail::ToLowerAscii(j.outgoingSha256).c_str(),
        swap_detail::ToLowerAscii(j.incomingSha256).c_str(),
        static_cast<unsigned>(j.fileCount));
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) return false;
    return aura_atomic_write_bytes(path.c_str(), buf, static_cast<size_t>(n));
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
inline std::string Profile3dsTitleMetaFile(const std::string& sdRoot, const std::string& uid8, const std::string& tidHex) {
    return Profile3dsTitleSaveDir(sdRoot, uid8, tidHex) + ".meta.json";
}

/// @brief Stages and atomically writes a save snapshot directory + companion v2 manifest sidecar.
inline bool WriteSnapshotWithManifestAtomic(
    const std::string& targetDir,
    const std::string& metaPath,
    const std::string& titleIdHex,
    const std::vector<SaveFileEntry>& files,
    const std::string& expectedSha,
    std::string& outError) {

    const std::string stageDir = targetDir + ".incoming";
    const std::string stageMeta = stageDir + ".meta.json";
    const std::string bakDir = targetDir + ".bak";
    const std::string bakMeta = bakDir + ".meta.json";

    swap_detail::RemoveDirRecursive(stageDir);
    std::remove(stageMeta.c_str());

    if (!WriteSdSaveTree(stageDir, files)) {
        swap_detail::RemoveDirRecursive(stageDir);
        outError = "Failed staging save tree";
        return false;
    }

    std::vector<SaveFileEntry> readback;
    std::string readErr;
    if (!CollectSdSaveTree(stageDir, "", readback, &readErr) ||
        ComputeSaveFingerprint(readback) != expectedSha) {
        swap_detail::RemoveDirRecursive(stageDir);
        outError = "Snapshot readback verification mismatch" + (readErr.empty() ? "" : (": " + readErr));
        return false;
    }

    SaveSnapshotManifest manifest = BuildSnapshotManifest(titleIdHex, readback, expectedSha);
    if (!WriteSnapshotManifest(stageMeta, manifest)) {
        swap_detail::RemoveDirRecursive(stageDir);
        std::remove(stageMeta.c_str());
        outError = "Failed writing snapshot manifest sidecar";
        return false;
    }

    swap_detail::RemoveDirRecursive(bakDir);
    std::remove(bakMeta.c_str());

    struct stat dstSt{};
    const bool hadDst = (lstat(targetDir.c_str(), &dstSt) == 0);
    if (hadDst) {
        if (std::rename(targetDir.c_str(), bakDir.c_str()) != 0) {
            swap_detail::RemoveDirRecursive(stageDir);
            std::remove(stageMeta.c_str());
            outError = "Failed rotating previous snapshot to .bak";
            return false;
        }
        if (aura_fs_file_exists(metaPath.c_str())) {
            if (std::rename(metaPath.c_str(), bakMeta.c_str()) != 0) {
                if (hadDst && swap_detail::DirExists(bakDir)) {
                    std::rename(bakDir.c_str(), targetDir.c_str());
                }
                swap_detail::RemoveDirRecursive(stageDir);
                std::remove(stageMeta.c_str());
                outError = "Failed rotating previous snapshot manifest to .bak";
                return false;
            }
        }
    }

    if (std::rename(stageDir.c_str(), targetDir.c_str()) != 0) {
        if (hadDst && swap_detail::DirExists(bakDir)) {
            std::rename(bakDir.c_str(), targetDir.c_str());
            if (aura_fs_file_exists(bakMeta.c_str())) std::rename(bakMeta.c_str(), metaPath.c_str());
        }
        swap_detail::RemoveDirRecursive(stageDir);
        std::remove(stageMeta.c_str());
        outError = "Failed activating staged snapshot directory";
        return false;
    }

    if (std::rename(stageMeta.c_str(), metaPath.c_str()) != 0) {
        if (!WriteSnapshotManifest(metaPath, manifest)) {
            swap_detail::RemoveDirRecursive(targetDir);
            if (hadDst && swap_detail::DirExists(bakDir)) {
                std::rename(bakDir.c_str(), targetDir.c_str());
                if (aura_fs_file_exists(bakMeta.c_str())) std::rename(bakMeta.c_str(), metaPath.c_str());
            }
            std::remove(stageMeta.c_str());
            outError = "Failed committing snapshot manifest sidecar";
            return false;
        }
        std::remove(stageMeta.c_str());
    }
    return true;
}

inline bool ValidateSnapshotManifestFile(const char* path, void* ctx) {
    (void)ctx;
    if (!path || path[0] == '\0') return false;
    std::string raw;
    if (swap_detail::ReadTextFileStrictWithStatus(path, raw, 256u * 1024u) !=
        swap_detail::StrictReadStatus::Ok) {
        return false;
    }
    SaveSnapshotManifest m;
    return ParseSnapshotManifest(raw, m);
}

inline ProfileSnapshotState LoadProfileSnapshotStrict(
    const std::string& sdRoot,
    const std::string& uid8,
    const std::string& tidHex,
    std::vector<SaveFileEntry>& outFiles,
    std::string& outSha256,
    std::string& outError,
    uint64_t maxTotalBytes = 64ULL * 1024ULL * 1024ULL,
    bool requireManifest = true) {

    outFiles.clear();
    outSha256.clear();
    outError.clear();

    const std::string targetDir = Profile3dsTitleSaveDir(sdRoot, uid8, tidHex);
    const std::string metaPath = Profile3dsTitleMetaFile(sdRoot, uid8, tidHex);

    AuraAtomicRecoverStatus metaRec = aura_recover_atomic_file_validated(
        metaPath.c_str(), ValidateSnapshotManifestFile, nullptr);
    if (metaRec == AURA_RECOVER_BLOCKED_CORRUPT) {
        outError = "Snapshot manifest is corrupt";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }

    struct stat dirSt{};
    errno = 0;
    const int dirRc = lstat(targetDir.c_str(), &dirSt);
    const int dirErr = errno;
    if (dirRc != 0 && dirErr != ENOENT) {
        outError = "Incoming save directory inaccessible";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }
    const bool dirExists = (dirRc == 0);

    struct stat metaSt{};
    errno = 0;
    const int metaRc = lstat(metaPath.c_str(), &metaSt);
    const int metaErr = errno;
    if (metaRc != 0 && metaErr != ENOENT) {
        outError = "Snapshot manifest inaccessible";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }
    const bool metaExists = (metaRc == 0);

    if (!dirExists && !metaExists) {
        outSha256 = ComputeSaveFingerprint(outFiles);
        return ProfileSnapshotState::Absent;
    }

    if (!dirExists && metaExists) {
        outError = "Snapshot manifest exists without save directory";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }

    if (S_ISLNK(dirSt.st_mode) || !S_ISDIR(dirSt.st_mode)) {
        outError = "Snapshot path is not a regular directory";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }

    if (requireManifest && !metaExists) {
        outError = "Snapshot directory missing .meta.json manifest";
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }

    std::string collectErr;
    if (!CollectSdSaveTree(targetDir, "", outFiles, &collectErr, 0, maxTotalBytes, nullptr)) {
        outFiles.clear();
        outError = collectErr.empty() ? "Failed reading incoming save tree" : collectErr;
        return ProfileSnapshotState::UnreadableOrCorrupt;
    }

    outSha256 = ComputeSaveFingerprint(outFiles);

    if (metaExists) {
        SaveSnapshotManifest m;
        std::string metaRaw;
        if (swap_detail::ReadTextFileStrictWithStatus(metaPath, metaRaw, 256u * 1024u) !=
                swap_detail::StrictReadStatus::Ok ||
            !ParseSnapshotManifest(metaRaw, m)) {
            outFiles.clear();
            outError = "Corrupt snapshot manifest JSON";
            return ProfileSnapshotState::UnreadableOrCorrupt;
        }
        uint32_t fc = 0, dc = 0;
        uint64_t bytes = 0;
        for (const auto& f : outFiles) {
            if (f.isDir) ++dc;
            else {
                ++fc;
                bytes += static_cast<uint64_t>(f.data.size());
            }
        }
        if (m.titleIdHex != swap_detail::ToUpperAscii(tidHex) ||
            m.fileCount != fc ||
            m.dirCount != dc ||
            m.totalBytes != bytes ||
            m.sha256 != outSha256) {
            outFiles.clear();
            outError = "Incoming save tree failed manifest verification (truncated or modified)";
            return ProfileSnapshotState::UnreadableOrCorrupt;
        }
    }

    return ProfileSnapshotState::Valid;
}

/// @brief Records that an installed SD 3DS title launch was prepared (or armed) under uid8.
inline bool RecordAuraCtrLaunchSession(
    const std::string& sdRoot,
    uint64_t titleId,
    const std::string& uidRaw,
    const std::string& previousSha256,
    uint64_t launchedAtUtc,
    bool armed) {
    if (titleId == 0) return false;
    const std::string uid8 = SanitizeProfileUid8(uidRaw);
    const std::string tidHex = FormatTitleId16Hex(titleId);
    const std::string prevHex = swap_detail::IsCanonicalHexN(previousSha256, 64)
        ? swap_detail::ToLowerAscii(previousSha256)
        : std::string();
    if (!swap_detail::EnsureDirTree(sdRoot + "/_aura/profiles")) return false;
    char buf[512];
    int n = std::snprintf(
        buf, sizeof(buf),
        "{\"schemaVersion\":2,\"titleId\":\"%s\",\"uid\":\"%s\",\"mediaType\":1,"
        "\"previousSha256\":\"%s\",\"launchedAtUtc\":%llu,\"armed\":%s}\n",
        tidHex.c_str(),
        uid8.c_str(),
        prevHex.c_str(),
        static_cast<unsigned long long>(launchedAtUtc),
        armed ? "true" : "false");
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) return false;
    return aura_atomic_write_bytes(CtrLaunchSessionFile(sdRoot).c_str(), buf, static_cast<size_t>(n));
}

inline bool RecordAuraCtrLaunchSession(const std::string& sdRoot, uint64_t titleId, const std::string& uidRaw) {
    return RecordAuraCtrLaunchSession(sdRoot, titleId, uidRaw, "", 0, true);
}

inline bool ArmAuraCtrLaunchSession(const std::string& sdRoot, uint64_t titleId) {
    const std::string sPath = CtrLaunchSessionFile(sdRoot);
    std::string raw;
    if (!swap_detail::ReadTextFileStrict(sPath, raw) || raw.empty()) return false;
    std::string tidHex;
    std::string uid8;
    std::string prevSha;
    int64_t launchedAt = 0;
    size_t pos = detail::SkipWs(raw, 0);
    if (pos >= raw.size() || raw[pos] != '{') return false;
    ++pos;
    while (pos < raw.size()) {
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size() || raw[pos] == '}') break;
        if (raw[pos] == ',') { ++pos; continue; }
        std::string k;
        if (!detail::ParseJsonString(raw, pos, k)) return false;
        pos = detail::SkipWs(raw, pos);
        if (pos >= raw.size() || raw[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(raw, pos);
        if (pos < raw.size() && raw[pos] == '"') {
            std::string val;
            if (!detail::ParseJsonString(raw, pos, val)) return false;
            if (k == "titleId") tidHex = val;
            else if (k == "uid") uid8 = val;
            else if (k == "previousSha256") prevSha = val;
        } else if (k == "launchedAtUtc") {
            while (pos < raw.size() && raw[pos] >= '0' && raw[pos] <= '9') {
                launchedAt = launchedAt * 10 + (raw[pos] - '0');
                ++pos;
            }
        } else {
            if (!detail::SkipJsonValue(raw, pos)) return false;
        }
    }
    uint64_t parsedTid = 0;
    if (!swap_detail::ParseHex16Strict(tidHex, parsedTid) || parsedTid != titleId) return false;
    return RecordAuraCtrLaunchSession(sdRoot, titleId, uid8, prevSha, static_cast<uint64_t>(launchedAt), true);
}

inline void ClearAuraCtrLaunchSession(const std::string& sdRoot) {
    const std::string sPath = CtrLaunchSessionFile(sdRoot);
    std::remove(sPath.c_str());
    std::remove((sPath + ".bak").c_str());
    std::remove((sPath + ".part").c_str());
}

/// @brief On Aura boot, trusts live save changes ONLY from an armed, owner-consistent Aura launch session.
inline bool ConsumeAndTrustPendingCtrLaunchSession(const std::string& sdRoot, ISaveSwapHost& host) {
    const std::string sPath = CtrLaunchSessionFile(sdRoot);
    if (aura_recover_atomic_file_validated(sPath.c_str(), aura_validate_json_object_file, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        std::remove(sPath.c_str());
        return false;
    }
    std::string raw;
    if (!swap_detail::ReadTextFileStrict(sPath, raw) || raw.empty()) return false;

    std::string tidHex;
    std::string uid8;
    std::string previousSha;
    bool armed = false;
    size_t pos = detail::SkipWs(raw, 0);
    if (pos < raw.size() && raw[pos] == '{') {
        ++pos;
        while (pos < raw.size()) {
            pos = detail::SkipWs(raw, pos);
            if (pos >= raw.size() || raw[pos] == '}') break;
            if (raw[pos] == ',') { ++pos; continue; }
            const size_t beforePos = pos;
            std::string k;
            if (!detail::ParseJsonString(raw, pos, k)) break;
            pos = detail::SkipWs(raw, pos);
            if (pos >= raw.size() || raw[pos] != ':') break;
            ++pos;
            pos = detail::SkipWs(raw, pos);
            if (pos < raw.size() && raw[pos] == '"') {
                std::string val;
                if (!detail::ParseJsonString(raw, pos, val)) break;
                if (k == "titleId") tidHex = val;
                else if (k == "uid") uid8 = val;
                else if (k == "previousSha256") previousSha = swap_detail::ToLowerAscii(val);
            } else if (k == "armed") {
                if (raw.compare(pos, 4, "true") == 0) { armed = true; pos += 4; }
                else if (raw.compare(pos, 5, "false") == 0) { armed = false; pos += 5; }
                else break;
            } else {
                if (!detail::SkipJsonValue(raw, pos)) break;
            }
            if (pos <= beforePos) break;
        }
    }
    if (!swap_detail::IsStrictUid8Token(uid8)) {
        std::remove(sPath.c_str());
        return false;
    }
    uid8 = swap_detail::ToLowerAscii(uid8);
    if (std::remove(sPath.c_str()) != 0 && aura_fs_probe_file(sPath.c_str()) != AURA_PROBE_ABSENT) {
        return false;
    }

    if (!armed) {
        // Unarmed session means transition never occurred (e.g., failed jump); do NOT trust external modifications!
        return false;
    }

    uint64_t titleId = 0;
    if (!swap_detail::ParseHex16Strict(tidHex, titleId) || uid8.empty()) return false;
    tidHex = FormatTitleId16Hex(titleId);

    bool dup = false;
    std::string err;
    std::vector<SaveFileEntry> liveFiles;
    if (!host.CheckTitleEligibleAndDuplicateData(titleId, 1, dup, err) || !dup) return false;
    if (!host.ExportLiveSaveFiles(titleId, 1, liveFiles, err)) return false;

    const std::string sha = ComputeSaveFingerprint(liveFiles);
    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    std::vector<ActiveSaveOwnerRecord> owners;
    std::string ownerErr;
    if (!LoadActiveSaveOwnersStrict(ownersPath, owners, ownerErr)) {
        return false;
    }
    bool found = false;
    for (auto& r : owners) {
        if (r.titleIdHex == tidHex) {
            if (r.ownerUid != uid8) return false;
            if (!r.sha256Hex.empty() && r.sha256Hex != previousSha) {
                // Provenance ambiguous: live owner/digest drifted outside the prepared launch session.
                return false;
            }
            r.sha256Hex = sha;
            found = true;
            break;
        }
    }
    if (!found) owners.push_back({tidHex, uid8, sha});
    return SaveActiveSaveOwners(ownersPath, owners);
}

inline bool AtomicQuarantineSaveTree(
    const std::string& qDir,
    const std::vector<SaveFileEntry>& files) {

    const std::string stageDir = qDir + ".part";
    swap_detail::RemoveDirRecursive(stageDir);
    if (!WriteSdSaveTree(stageDir, files)) {
        swap_detail::RemoveDirRecursive(stageDir);
        return false;
    }
    const std::string expectedSha = ComputeSaveFingerprint(files);
    std::vector<SaveFileEntry> verify;
    if (!CollectSdSaveTree(stageDir, "", verify) || ComputeSaveFingerprint(verify) != expectedSha) {
        swap_detail::RemoveDirRecursive(stageDir);
        return false;
    }
    if (swap_detail::DirExists(qDir)) {
        std::vector<SaveFileEntry> existing;
        const bool sameContent = CollectSdSaveTree(qDir, "", existing) &&
                                 ComputeSaveFingerprint(existing) == expectedSha;
        swap_detail::RemoveDirRecursive(stageDir);
        return sameContent;
    }
    if (std::rename(stageDir.c_str(), qDir.c_str()) != 0) {
        swap_detail::RemoveDirRecursive(stageDir);
        return false;
    }
    return true;
}

/// @brief Boot-time crash recovery for interrupted 3DS User SaveData swaps (`P0-02`, `R2-05`, `P3-05`).
inline RecoverOutcome RecoverInterruptedSwapEx(
    const std::string& sdRoot,
    ISaveSwapHost& host,
    std::string& outNote,
    const std::string& quarantineStamp = "recovery") {

    const std::string jPath = SwapJournalFile(sdRoot);
    if (aura_recover_atomic_file_validated(jPath.c_str(), ValidateSwapJournalFile, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        outNote = "Swap journal is corrupt — blocked cleanly leaving evidence intact";
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    std::string raw;
    const swap_detail::StrictReadStatus jRead =
        swap_detail::ReadTextFileStrictWithStatus(jPath, raw, 256u * 1024u);
    if (jRead == swap_detail::StrictReadStatus::Missing) {
        outNote.clear();
        return RecoverOutcome::Clean;
    }
    if (jRead != swap_detail::StrictReadStatus::Ok || raw.empty()) {
        outNote = "Swap journal is empty or unreadable — blocked cleanly";
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    SwapJournalRecord j;
    if (!ParseSwapJournal(raw, j)) {
        // P0-04: NEVER delete malformed journals or execute recursive cleanup on untrusted identities!
        outNote = "Malformed swap journal preserved — recovery blocked";
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    std::vector<ActiveSaveOwnerRecord> owners;
    std::string ownerErr;
    if (!LoadActiveSaveOwnersStrict(ownersPath, owners, ownerErr)) {
        outNote = ownerErr.empty() ? "active_save_owner.json unreadable — recovery blocked" : ownerErr;
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    bool dup = false;
    std::string err;
    if (!host.CheckTitleEligibleAndDuplicateData(j.titleId, j.mediaType, dup, err) || !dup) {
        outNote = "Target title ineligible during recovery — evidence preserved";
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    std::vector<SaveFileEntry> liveFiles;
    if (!host.ExportLiveSaveFiles(j.titleId, j.mediaType, liveFiles, err)) {
        outNote = "Failed reading live archive during recovery — evidence preserved";
        return RecoverOutcome::BlockedNeedsIntervention;
    }
    const std::string liveSha = ComputeSaveFingerprint(liveFiles);

    // Strictly construct transaction-owned paths from validated canonical fields only
    const std::string fromDir = Profile3dsTitleSaveDir(sdRoot, j.fromUid, j.titleIdHex);
    const std::string fromMeta = Profile3dsTitleMetaFile(sdRoot, j.fromUid, j.titleIdHex);
    const std::string fromBak = fromDir + ".bak";
    const std::string fromBakMeta = fromBak + ".meta.json";
    const std::string fromIncoming = fromDir + ".incoming";
    const std::string fromIncomingMeta = fromIncoming + ".meta.json";

    const bool matchesA = (liveSha == j.outgoingSha256);
    const bool matchesB = (liveSha == j.incomingSha256);
    const bool bothEqual = (j.outgoingSha256 == j.incomingSha256);

    if (!matchesA && !matchesB) {
        // P0-02: Live save holds an external third state C -> NEVER overwrite live or drop evidence!
        const std::string qDir = sdRoot + ProfilePaths::QuarantineDir() + "/" + j.titleIdHex + "_rec" + quarantineStamp;
        if (!AtomicQuarantineSaveTree(qDir, liveFiles)) {
            outNote = "Failed quarantining unexpected live save — recovery blocked with evidence kept";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        outNote = "Live save changed externally during interrupted swap — quarantined & blocked";
        return RecoverOutcome::BlockedNeedsIntervention;
    }

    auto verifyTreeMatchesSha = [&](const std::string& dirPath) -> bool {
        if (!swap_detail::DirExists(dirPath)) return false;
        std::vector<SaveFileEntry> snap;
        return CollectSdSaveTree(dirPath, "", snap) && ComputeSaveFingerprint(snap) == j.outgoingSha256;
    };

    // Inspect {fromDir, fromIncoming, fromBak} with manifests so a second power cut never strands A-current (`P0-02`).
    auto ensureCanonicalOutgoingInFromDir = [&]() -> bool {
        if (verifyTreeMatchesSha(fromDir)) {
            if (!aura_fs_file_exists(fromMeta.c_str()) && aura_fs_file_exists(fromIncomingMeta.c_str())) {
                std::rename(fromIncomingMeta.c_str(), fromMeta.c_str());
            }
            if (!aura_fs_file_exists(fromMeta.c_str())) {
                std::vector<SaveFileEntry> snap;
                if (CollectSdSaveTree(fromDir, "", snap)) {
                    WriteSnapshotManifest(fromMeta, BuildSnapshotManifest(j.titleIdHex, snap, j.outgoingSha256));
                }
            }
            return aura_fs_file_exists(fromMeta.c_str());
        }

        auto promoteCandidateToFromDir = [&](const std::string& candDir, const std::string& candMeta) -> bool {
            if (!verifyTreeMatchesSha(candDir)) return false;
            if (swap_detail::DirExists(fromDir)) {
                if (!swap_detail::RemoveDirRecursive(fromDir)) return false;
            }
            if (std::rename(candDir.c_str(), fromDir.c_str()) != 0) return false;
            if (aura_fs_file_exists(candMeta.c_str())) {
                std::rename(candMeta.c_str(), fromMeta.c_str());
            }
            if (!aura_fs_file_exists(fromMeta.c_str())) {
                std::vector<SaveFileEntry> snap;
                if (!CollectSdSaveTree(fromDir, "", snap) ||
                    !WriteSnapshotManifest(fromMeta, BuildSnapshotManifest(j.titleIdHex, snap, j.outgoingSha256))) {
                    return false;
                }
            }
            return verifyTreeMatchesSha(fromDir);
        };

        if (promoteCandidateToFromDir(fromIncoming, fromIncomingMeta)) return true;
        if (promoteCandidateToFromDir(fromBak, fromBakMeta)) return true;
        return false;
    };

    auto cleanupArtifactsVerified = [&]() -> bool {
        if (swap_detail::DirExists(fromBak) && !swap_detail::RemoveDirRecursive(fromBak)) return false;
        if (aura_fs_probe_file(fromBakMeta.c_str()) == AURA_PROBE_REGULAR && std::remove(fromBakMeta.c_str()) != 0) return false;
        if (swap_detail::DirExists(fromIncoming) && !swap_detail::RemoveDirRecursive(fromIncoming)) return false;
        if (aura_fs_probe_file(fromIncomingMeta.c_str()) == AURA_PROBE_REGULAR && std::remove(fromIncomingMeta.c_str()) != 0) return false;
        if (std::remove(jPath.c_str()) != 0 && aura_fs_probe_file(jPath.c_str()) != AURA_PROBE_ABSENT) return false;
        std::remove((jPath + ".bak").c_str());
        std::remove((jPath + ".part").c_str());
        return true;
    };

    const bool phaseCanCommitForward =
        bothEqual ? (j.phase == "COMMITTED_B" || j.phase == "FINALIZING")
                  : (j.phase == "COMMITTING_B" || j.phase == "COMMITTED_B" || j.phase == "FINALIZING");

    const bool phaseCanRollback =
        (j.phase == "PREPARING" || j.phase == "STAGED_A" || j.phase == "COMMITTING_B");

    if (matchesB && phaseCanCommitForward) {
        // Unified forward finalization (both A != B and A == B at COMMITTED_B/FINALIZING, `P0-02`).
        if (!ensureCanonicalOutgoingInFromDir()) {
            outNote = "Outgoing snapshot A missing/corrupt during forward recovery — blocked";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        std::string secErr;
        if (!host.DeleteSdSecureValue(j.titleId, secErr)) {
            outNote = "Secure value delete failed during recovery — retrying later";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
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
        if (!SaveActiveSaveOwners(ownersPath, owners)) {
            outNote = "Failed persisting or verifying active_save_owner.json during recovery";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        if (!verifyTreeMatchesSha(fromDir)) {
            outNote = "Refused retiring backup before outgoing snapshot verified";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        if (!cleanupArtifactsVerified()) {
            outNote = "Finalized swap but cleanup incomplete — retry recovery before continuing";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        outNote = "Recovered and finalized save swap to " + j.toUid;
        return RecoverOutcome::FinalizedForward;
    }

    if (matchesA && phaseCanRollback) {
        // Safe rollback while live still holds outgoing A; promotes fromIncoming if fromDir was rotated before crash.
        const bool hasAnySnapshotDir = swap_detail::DirExists(fromDir) ||
                                       swap_detail::DirExists(fromIncoming) ||
                                       swap_detail::DirExists(fromBak);
        if ((j.phase != "PREPARING" || hasAnySnapshotDir) && !ensureCanonicalOutgoingInFromDir()) {
            outNote = "Outgoing snapshot A missing/corrupt during rollback — blocked";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        if (!cleanupArtifactsVerified()) {
            outNote = "Rollback cleanup failed — evidence preserved";
            return RecoverOutcome::BlockedNeedsIntervention;
        }
        outNote = "Rolled back interrupted swap safely to " + j.fromUid;
        return RecoverOutcome::RolledBack;
    }

    // Contradictory phase + hash (e.g., live == A during COMMITTED_B, or live == B during PREPARING when A != B)
    outNote = "Contradictory swap journal state (" + j.phase + ") — blocked cleanly";
    return RecoverOutcome::BlockedNeedsIntervention;
}

/// @brief Boolean wrapper preserving boot API: returns false when intervention is required (blocked).
inline bool RecoverInterruptedSwap(const std::string& sdRoot, ISaveSwapHost& host, std::string& outNote) {
    return RecoverInterruptedSwapEx(sdRoot, host, outNote) != RecoverOutcome::BlockedNeedsIntervention;
}

/// @brief Executes the mandatory 6-step crash-safe Checkpoint-grade 3DS User SaveData swap.
/// @param testFailAtStep Optional test hook (1..6) simulating crash/power loss at the given step.
/// @param maxSaveTreeBytes Maximum permitted save tree payload bytes (P1-08 Old 3DS heap budget).
inline SwapResult Swap3dsSaveProfile(
    const std::string& sdRoot,
    ISaveSwapHost& host,
    uint64_t titleId,
    uint8_t mediaType,
    const std::string& fromUidRaw,
    const std::string& toUidRaw,
    const std::string& quarantineStamp = "20261215_000000",
    int testFailAtStep = 0,
    uint64_t maxSaveTreeBytes = 12ULL * 1024ULL * 1024ULL,
    bool allowCreateFreshEmpty = false) {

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

    // P0-03: Run recovery FIRST before trusting caller owner UID or same-profile shortcut!
    std::string recoverNote;
    if (RecoverInterruptedSwapEx(sdRoot, host, recoverNote, quarantineStamp) == RecoverOutcome::BlockedNeedsIntervention) {
        res.outcome = SwapOutcome::BlockedByRecovery;
        res.error = recoverNote.empty() ? "Swap blocked by unresolved recovery" : recoverNote;
        return res;
    }

    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    std::vector<ActiveSaveOwnerRecord> owners;
    std::string ownerErr;
    uint32_t ownersDigestVer = 2;
    if (!LoadActiveSaveOwnersStrict(ownersPath, owners, ownerErr, &ownersDigestVer)) {
        res.outcome = SwapOutcome::BlockedByRecovery;
        res.error = ownerErr.empty() ? "active_save_owner.json is corrupt or unreadable" : ownerErr;
        return res;
    }

    for (const auto& rec : owners) {
        if (rec.titleIdHex == res.titleIdHex) {
            if (rec.ownerUid == res.incomingUid) {
                res.outgoingUid = rec.ownerUid;
                res.outcome = SwapOutcome::NoOpSameProfile;
                return res;
            }
            if (rec.ownerUid != res.outgoingUid) {
                res.outcome = SwapOutcome::StaleOwnerNeedsRetry;
                res.error = "Stale active owner argument (live owner is now " + rec.ownerUid + ")";
                return res;
            }
            break;
        }
    }

    if (res.outgoingUid == res.incomingUid) {
        res.outcome = SwapOutcome::NoOpSameProfile;
        return res;
    }

    // Step 1: Export & fingerprint Live Save + Quarantine External Mismatch
    std::vector<SaveFileEntry> liveFiles;
    if (!host.ExportLiveSaveFiles(titleId, mediaType, liveFiles, res.error)) {
        res.outcome = SwapOutcome::IneligibleTitle;
        return res;
    }
    if (maxSaveTreeBytes > 0 && ComputeSaveTreeBytes(liveFiles) > maxSaveTreeBytes) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Live save tree exceeds hardware RAM budget before rotation";
        return res;
    }
    res.liveSha256Before = ComputeSaveFingerprint(liveFiles);

    for (auto& rec : owners) {
        if (rec.titleIdHex == res.titleIdHex && rec.sha256Hex != res.liveSha256Before) {
            // R2-04: Schema-1 untagged digest compatibility check before quarantining unchanged saves.
            bool hasEmptyDir = false;
            for (const auto& lf : liveFiles) {
                if (lf.isDir) { hasEmptyDir = true; break; }
            }
            if (ownersDigestVer == 1 && !hasEmptyDir &&
                ComputeLegacyUntaggedFingerprint(liveFiles) == rec.sha256Hex) {
                rec.sha256Hex = res.liveSha256Before;
                break;
            }
            std::string qDir = sdRoot + ProfilePaths::QuarantineDir() + "/" + res.titleIdHex + "_" + quarantineStamp;
            if (!AtomicQuarantineSaveTree(qDir, liveFiles)) {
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

    // P0-01 + P1-08: Validate incoming B in a tight inner scope BEFORE any rotation or journal commit,
    // releasing incomingFiles immediately so liveFiles + incomingFiles do not double RAM usage.
    uint32_t incomingFileCount = 0;
    {
        std::vector<SaveFileEntry> incomingFiles;
        std::string incomingLoadErr;
        ProfileSnapshotState inState = LoadProfileSnapshotStrict(
            sdRoot, res.incomingUid, res.titleIdHex, incomingFiles, res.incomingSha256After, incomingLoadErr,
            maxSaveTreeBytes, true);
        if (inState == ProfileSnapshotState::UnreadableOrCorrupt) {
            res.outcome = SwapOutcome::CorruptIncomingSnapshot;
            res.error = incomingLoadErr.empty() ? "Incoming save snapshot is incomplete or unreadable" : incomingLoadErr;
            return res;
        }
        if (inState == ProfileSnapshotState::Absent && !allowCreateFreshEmpty) {
            res.outcome = SwapOutcome::FreshSaveNeedsConfirmation;
            res.error = "No snapshot exists for target profile — opt-in required before creating empty save";
            return res;
        }
        if (maxSaveTreeBytes > 0 && ComputeSaveTreeBytes(incomingFiles) > maxSaveTreeBytes) {
            res.outcome = SwapOutcome::StepFailed;
            res.error = "Incoming save snapshot exceeds hardware RAM budget before rotation";
            return res;
        }
        incomingFileCount = static_cast<uint32_t>(incomingFiles.size());
    }

    const std::string jPath = SwapJournalFile(sdRoot);
    SwapJournalRecord journal;
    journal.schemaVersion = 2;
    journal.state = "RESTORING";
    journal.phase = "PREPARING";
    journal.titleIdHex = res.titleIdHex;
    journal.titleId = titleId;
    journal.mediaType = mediaType;
    journal.fromUid = res.outgoingUid;
    journal.toUid = res.incomingUid;
    journal.outgoingSha256 = res.liveSha256Before;
    journal.incomingSha256 = res.incomingSha256After;
    journal.fileCount = incomingFileCount;
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed writing initial PREPARING journal";
        return res;
    }

    // Step 2: Verified Snapshot (.incoming) -> outgoing dir with .bak retention + .meta.json sidecar
    const std::string outDir = Profile3dsTitleSaveDir(sdRoot, res.outgoingUid, res.titleIdHex);
    const std::string outMeta = Profile3dsTitleMetaFile(sdRoot, res.outgoingUid, res.titleIdHex);
    const std::string outBakDir = outDir + ".bak";
    const std::string outBakMeta = outBakDir + ".meta.json";

    if (!WriteSnapshotWithManifestAtomic(outDir, outMeta, res.titleIdHex, liveFiles, res.liveSha256Before, res.error)) {
        return res;
    }
    // P1-08: Release liveFiles buffer before loading & committing incomingFiles.
    liveFiles.clear();
    liveFiles.shrink_to_fit();

    journal.phase = "STAGED_A";
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed updating STAGED_A journal";
        return res;
    }
    if (testFailAtStep == 2) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 2";
        return res;
    }

    // Step 3: Persist COMMITTING_B phase before mutating live archive
    journal.phase = "COMMITTING_B";
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed writing COMMITTING_B swap journal";
        return res;
    }
    if (testFailAtStep == 3) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 3 (journal written before live restore)";
        return res;
    }

    // Step 4: Atomic Restore, Single Commit & Re-Export Live Verification (sequential scopes keep peak RAM ~1x)
    bool dupStill = false;
    if (!host.CheckTitleEligibleAndDuplicateData(titleId, mediaType, dupStill, res.error) || !dupStill) {
        res.outcome = SwapOutcome::DuplicateDataUnsupported;
        return res;
    }
    {
        std::vector<SaveFileEntry> incomingFiles;
        std::string reloadSha;
        std::string reloadErr;
        ProfileSnapshotState reloadState = LoadProfileSnapshotStrict(
            sdRoot, res.incomingUid, res.titleIdHex, incomingFiles, reloadSha, reloadErr,
            maxSaveTreeBytes, true);
        if (reloadState == ProfileSnapshotState::UnreadableOrCorrupt ||
            (reloadState == ProfileSnapshotState::Absent && !allowCreateFreshEmpty) ||
            reloadSha != res.incomingSha256After) {
            res.outcome = SwapOutcome::CorruptIncomingSnapshot;
            res.error = reloadErr.empty() ? "Incoming save snapshot changed or corrupted before commit" : reloadErr;
            return res;
        }
        if (!host.WriteAndCommitLiveSaveFiles(titleId, mediaType, incomingFiles, res.error)) {
            res.outcome = SwapOutcome::StepFailed;
            return res;
        }
    }
    {
        std::vector<SaveFileEntry> reexportedLive;
        std::string verifyErr;
        if (!host.ExportLiveSaveFiles(titleId, mediaType, reexportedLive, verifyErr) ||
            ComputeSaveFingerprint(reexportedLive) != res.incomingSha256After) {
            res.outcome = SwapOutcome::StepFailed;
            res.error = "Live archive readback verification failed after commit";
            return res;
        }
    }

    journal.phase = "COMMITTED_B";
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed updating COMMITTED_B swap journal";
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
    journal.phase = "FINALIZING";
    if (!WriteSwapJournal(jPath, journal)) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Failed updating FINALIZING swap journal";
        return res;
    }
    if (testFailAtStep == 5) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 5 (after secure-value delete, before owner finalize)";
        return res;
    }

    // Step 6: Finalize owner record (with reopen verification) & delete .bak + .swap_journal.json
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
        res.error = "Failed updating or verifying active_save_owner.json";
        return res;
    }
    if (testFailAtStep == 6) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Simulated crash at Step 6 (before .bak/.journal removal)";
        return res;
    }

    bool cleanOk = true;
    if (swap_detail::DirExists(outBakDir) && !swap_detail::RemoveDirRecursive(outBakDir)) cleanOk = false;
    if (aura_fs_probe_file(outBakMeta.c_str()) == AURA_PROBE_REGULAR && std::remove(outBakMeta.c_str()) != 0) cleanOk = false;
    if (std::remove(jPath.c_str()) != 0 && aura_fs_probe_file(jPath.c_str()) != AURA_PROBE_ABSENT) cleanOk = false;
    if (!cleanOk) {
        res.outcome = SwapOutcome::StepFailed;
        res.error = "Swap committed but cleanup incomplete — retry recovery before continuing";
        return res;
    }
    res.outcome = SwapOutcome::Swapped;
    return res;
}

/// @brief Explicitly assigns a quarantined HOME Menu save directory to the chosen profile with archive preservation, verification & live check (`P0-07`, `R2-06`).
inline bool ResolveQuarantinedSaveEx(
    const std::string& sdRoot,
    ISaveSwapHost* hostOrNull,
    const std::string& quarantineDir,
    uint64_t titleId,
    const std::string& assignedUidRaw,
    bool keepPreviousArchive,
    bool allowEmpty,
    std::string& outError,
    std::string* outArchivedPrevDir = nullptr) {

    if (outArchivedPrevDir) outArchivedPrevDir->clear();
    if (!swap_detail::DirExists(quarantineDir)) {
        outError = "Quarantine folder not found";
        return false;
    }
    std::vector<SaveFileEntry> qFiles;
    std::string collectErr;
    if (!CollectSdSaveTree(quarantineDir, "", qFiles, &collectErr)) {
        outError = collectErr.empty() ? "Failed reading quarantine folder" : collectErr;
        return false;
    }
    if (qFiles.empty() && !allowEmpty) {
        outError = "Quarantine folder contains no save files";
        return false;
    }

    const std::string uid8 = SanitizeProfileUid8(assignedUidRaw);
    const std::string tidHex = FormatTitleId16Hex(titleId);
    const std::string destDir = Profile3dsTitleSaveDir(sdRoot, uid8, tidHex);
    const std::string destMeta = Profile3dsTitleMetaFile(sdRoot, uid8, tidHex);
    const std::string sha = ComputeSaveFingerprint(qFiles);

    if (hostOrNull != nullptr) {
        bool dup = false;
        std::string eligErr;
        if (!hostOrNull->CheckTitleEligibleAndDuplicateData(titleId, 1, dup, eligErr) || !dup) {
            outError = eligErr.empty() ? "Target title ineligible during quarantine resolution" : eligErr;
            return false;
        }
        std::vector<SaveFileEntry> liveFiles;
        if (!hostOrNull->ExportLiveSaveFiles(titleId, 1, liveFiles, eligErr)) {
            outError = eligErr.empty() ? "Failed verifying live save during quarantine resolution" : eligErr;
            return false;
        }
        if (ComputeSaveFingerprint(liveFiles) != sha) {
            outError = "Live save changed again since quarantine — keeping quarantine for safety";
            return false;
        }
    }

    // Preserve previous destination snapshot (if any) BEFORE replacing; FAIL CLOSED on unreadable dest (`P0-07`).
    if (keepPreviousArchive && swap_detail::DirExists(destDir)) {
        std::string prevBase = destDir + "_prev";
        std::string archivedDir = prevBase;
        uint64_t suffix = 1;
        while (swap_detail::DirExists(archivedDir) ||
               aura_fs_probe_file((archivedDir + ".meta.json").c_str()) != AURA_PROBE_ABSENT) {
            if (suffix > 100000ULL) {
                outError = "Exhausted archive generation slots for previous save";
                return false;
            }
            archivedDir = prevBase + "_" + std::to_string(suffix++);
        }
        std::vector<SaveFileEntry> prevFiles;
        std::string prevErr;
        if (!CollectSdSaveTree(destDir, "", prevFiles, &prevErr)) {
            outError = prevErr.empty() ? "Failed reading existing profile save before quarantine replace" : prevErr;
            return false;
        }
        const std::string prevSha = ComputeSaveFingerprint(prevFiles);
        if (!WriteSnapshotWithManifestAtomic(archivedDir, archivedDir + ".meta.json", tidHex, prevFiles, prevSha, outError)) {
            return false;
        }
        if (swap_detail::DirExists(archivedDir + ".bak") && !swap_detail::RemoveDirRecursive(archivedDir + ".bak")) {
            outError = "Failed cleaning archive .bak directory";
            return false;
        }
        std::remove((archivedDir + ".bak.meta.json").c_str());
        if (outArchivedPrevDir) *outArchivedPrevDir = archivedDir;
    }

    if (!WriteSnapshotWithManifestAtomic(destDir, destMeta, tidHex, qFiles, sha, outError)) {
        return false;
    }

    const std::string ownersPath = ActiveSaveOwnersFile(sdRoot);
    std::vector<ActiveSaveOwnerRecord> owners;
    if (!LoadActiveSaveOwnersStrict(ownersPath, owners, outError)) {
        return false;
    }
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
        outError = "Failed updating or verifying active_save_owner.json";
        return false;
    }

    // R2-06: Retire matching active swap journal bound to this title after archival & owner verification succeed
    // so assigning external state C does not loop into RecoverInterruptedSwapEx endlessly.
    const std::string jPath = SwapJournalFile(sdRoot);
    if (aura_fs_probe_file(jPath.c_str()) == AURA_PROBE_REGULAR) {
        std::string jRaw;
        SwapJournalRecord jRec;
        if (swap_detail::ReadTextFileStrictWithStatus(jPath, jRaw, 256u * 1024u) ==
                swap_detail::StrictReadStatus::Ok &&
            ParseSwapJournal(jRaw, jRec) &&
            jRec.titleIdHex == tidHex) {
            const std::string jFromDir = Profile3dsTitleSaveDir(sdRoot, jRec.fromUid, jRec.titleIdHex);
            const std::string jFromBak = jFromDir + ".bak";
            const std::string jFromIncoming = jFromDir + ".incoming";
            if (swap_detail::DirExists(jFromIncoming)) {
                swap_detail::RemoveDirRecursive(jFromIncoming);
                std::remove((jFromIncoming + ".meta.json").c_str());
            }
            if (swap_detail::DirExists(jFromBak)) {
                swap_detail::RemoveDirRecursive(jFromBak);
                std::remove((jFromBak + ".meta.json").c_str());
            }
            if (std::remove(jPath.c_str()) != 0 && aura_fs_probe_file(jPath.c_str()) != AURA_PROBE_ABSENT) {
                outError = "Failed retiring swap journal after quarantine assignment";
                return false;
            }
            std::remove((jPath + ".bak").c_str());
            std::remove((jPath + ".part").c_str());
        }
    }

    if (swap_detail::DirExists(destDir + ".bak") && !swap_detail::RemoveDirRecursive(destDir + ".bak")) {
        outError = "Failed cleaning snapshot .bak after quarantine assignment";
        return false;
    }
    std::remove((destDir + ".bak.meta.json").c_str());
    if (!swap_detail::RemoveDirRecursive(quarantineDir)) {
        outError = "Assigned save cleanly, but failed removing quarantine folder";
        return false;
    }
    return true;
}

/// @brief Backwards-compatible wrapper for ResolveQuarantinedSaveEx.
inline bool ResolveQuarantinedSave(
    const std::string& sdRoot,
    const std::string& quarantineDir,
    uint64_t titleId,
    const std::string& assignedUidRaw,
    std::string& outError) {
    return ResolveQuarantinedSaveEx(
        sdRoot, nullptr, quarantineDir, titleId, assignedUidRaw, true, true, outError, nullptr);
}

}  // namespace aura
