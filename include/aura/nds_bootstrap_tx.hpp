#pragma once

#include "aura_atomic_fs.h"
#include "save_swap_engine.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace aura {

/// @brief Shared transaction record for temporary `/_nds/nds-bootstrap.ini` staging & safe restore (`P1-04`).
struct NdsBootstrapTxRecord {
    uint32_t schemaVersion = 1;
    std::string txId;
    bool originalExisted = false;
    std::string originalSha256;
    std::string stagedSha256;
};

inline bool ComputeFileSha256Hex(const std::string& path, std::string& outHex) {
    outHex.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    swap_detail::Sha256 sha;
    unsigned char buf[2048];
    for (;;) {
        size_t n = std::fread(buf, 1, sizeof(buf), f);
        if (n > 0) sha.Update(buf, n);
        if (n < sizeof(buf)) {
            if (std::ferror(f)) {
                std::fclose(f);
                return false;
            }
            break;
        }
    }
    if (std::fclose(f) != 0) return false;
    auto digest = sha.Final();
    static constexpr char kHex[] = "0123456789abcdef";
    outHex.reserve(64);
    for (uint8_t b : digest) {
        outHex.push_back(kHex[(b >> 4) & 0xFu]);
        outHex.push_back(kHex[b & 0xFu]);
    }
    return true;
}

inline std::string ComputeBufferSha256Hex(const void* data, size_t len) {
    swap_detail::Sha256 sha;
    if (data && len > 0) sha.Update(data, len);
    auto digest = sha.Final();
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(64);
    for (uint8_t b : digest) {
        hex.push_back(kHex[(b >> 4) & 0xFu]);
        hex.push_back(kHex[b & 0xFu]);
    }
    return hex;
}

inline bool ParseNdsBootstrapTxJson(std::string_view json, NdsBootstrapTxRecord& out) {
    size_t pos = detail::SkipWs(json, 0);
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    NdsBootstrapTxRecord tx;
    tx.schemaVersion = 0;
    bool sawOrigExisted = false;
    bool sawClose = false;
    while (pos < json.size()) {
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == '}') { ++pos; sawClose = true; break; }
        if (json[pos] == ',') { ++pos; continue; }
        const size_t before = pos;
        std::string key;
        if (!detail::ParseJsonString(json, pos, key)) return false;
        pos = detail::SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        pos = detail::SkipWs(json, pos);
        if (key == "schemaVersion") {
            int iv = -1;
            if (!detail::ParseJsonInt(json, pos, iv) || iv < 0) return false;
            tx.schemaVersion = static_cast<uint32_t>(iv);
        } else if (key == "originalExisted") {
            if (json.substr(pos, 4) == "true") { tx.originalExisted = true; pos += 4; }
            else if (json.substr(pos, 5) == "false") { tx.originalExisted = false; pos += 5; }
            else return false;
            sawOrigExisted = true;
        } else if (pos < json.size() && json[pos] == '"') {
            std::string sv;
            if (!detail::ParseJsonString(json, pos, sv)) return false;
            if (key == "txId") tx.txId = sv;
            else if (key == "originalSha256") tx.originalSha256 = swap_detail::ToLowerAscii(sv);
            else if (key == "stagedSha256") tx.stagedSha256 = swap_detail::ToLowerAscii(sv);
        } else {
            return false;
        }
        if (pos <= before) return false;
    }
    if (!sawClose) return false;
    pos = detail::SkipWs(json, pos);
    if (pos != json.size()) return false;
    if (tx.schemaVersion != 1 || !sawOrigExisted || tx.txId.empty()) return false;
    if (tx.originalExisted && !swap_detail::IsCanonicalHexN(tx.originalSha256, 64)) return false;
    if (!tx.originalExisted && !tx.originalSha256.empty()) return false;
    if (!swap_detail::IsCanonicalHexN(tx.stagedSha256, 64)) return false;
    out = std::move(tx);
    return true;
}

inline bool WriteNdsBootstrapTxJson(const std::string& path, const NdsBootstrapTxRecord& tx) {
    char buf[512];
    int n = std::snprintf(
        buf, sizeof(buf),
        "{\n"
        "  \"schemaVersion\": 1,\n"
        "  \"txId\": \"%s\",\n"
        "  \"originalExisted\": %s,\n"
        "  \"originalSha256\": \"%s\",\n"
        "  \"stagedSha256\": \"%s\"\n"
        "}\n",
        tx.txId.c_str(),
        tx.originalExisted ? "true" : "false",
        swap_detail::ToLowerAscii(tx.originalSha256).c_str(),
        swap_detail::ToLowerAscii(tx.stagedSha256).c_str());
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) return false;
    return aura_atomic_write_bytes(path.c_str(), buf, static_cast<size_t>(n));
}

inline bool StageNdsBootstrapIniTx(
    const std::string& pendingIniPath,
    const std::string& globalIniPath,
    const std::string& backupIniPath,
    const std::string& txJsonPath,
    const std::string& txId,
    std::string& outError) {

    // Never replace an unrecovered generation. Restore must be attempted first.
    if (aura_fs_probe_file(txJsonPath.c_str()) != AURA_PROBE_ABSENT ||
        aura_fs_probe_file(backupIniPath.c_str()) != AURA_PROBE_ABSENT ||
        aura_fs_probe_file(globalIniPath.c_str()) == AURA_PROBE_ERROR) {
        outError = "Check the previous nds-bootstrap transaction first";
        return false;
    }
    std::string stagedSha;
    if (!aura_validate_nonempty_file(pendingIniPath.c_str(), nullptr) ||
        !ComputeFileSha256Hex(pendingIniPath, stagedSha)) {
        outError = "Failed hashing staged nds-bootstrap.ini";
        return false;
    }

    NdsBootstrapTxRecord tx;
    tx.schemaVersion = 1;
    tx.txId = txId;
    tx.stagedSha256 = stagedSha;

    if (aura_fs_file_exists(globalIniPath.c_str())) {
        if (!ComputeFileSha256Hex(globalIniPath, tx.originalSha256)) {
            outError = "Failed hashing existing global nds-bootstrap.ini";
            return false;
        }
        tx.originalExisted = true;
        if (!aura_atomic_copy_file(globalIniPath.c_str(), backupIniPath.c_str())) {
            outError = "Failed backing up global nds-bootstrap.ini";
            return false;
        }
        std::string bakSha;
        if (!ComputeFileSha256Hex(backupIniPath, bakSha) || bakSha != tx.originalSha256) {
            outError = "Backup verification mismatch on nds-bootstrap.ini";
            return false;
        }
    } else {
        tx.originalExisted = false;
        std::remove(backupIniPath.c_str());
    }

    if (!WriteNdsBootstrapTxJson(txJsonPath, tx)) {
        // Only remove an identical redundant backup if the journal never landed.
        std::string liveSha;
        if (tx.originalExisted && aura_fs_probe_file(txJsonPath.c_str()) == AURA_PROBE_ABSENT &&
            aura_fs_probe_file((txJsonPath + ".part").c_str()) == AURA_PROBE_ABSENT &&
            ComputeFileSha256Hex(globalIniPath, liveSha) && liveSha == tx.originalSha256)
            std::remove(backupIniPath.c_str());
        outError = "Failed writing nds-bootstrap transaction record";
        return false;
    }

    if (!aura_atomic_copy_file(pendingIniPath.c_str(), globalIniPath.c_str())) {
        outError = "Failed installing staged nds-bootstrap.ini";
        return false;
    }

    std::string liveSha;
    if (!ComputeFileSha256Hex(globalIniPath, liveSha) || liveSha != tx.stagedSha256) {
        outError = "Installed nds-bootstrap.ini verification mismatch";
        return false;
    }

    std::remove(pendingIniPath.c_str());
    return true;
}

enum class BootstrapRestoreStatus : uint8_t {
    Clean = 0,
    RestoredOriginal,
    RemovedStagedOriginalAbsent,
    SkippedExternalModification,
    FailedPreserveEvidence,
};

inline BootstrapRestoreStatus RestoreNdsBootstrapIniTx(
    const std::string& globalIniPath,
    const std::string& backupIniPath,
    const std::string& txJsonPath) {

    // A user may intentionally have an empty INI. A partial write, however,
    // must not take precedence over a complete, recoverable generation.
    auto iniValidator = [](const char* path, void*) -> bool {
        const std::string_view name(path);
        if (name.size() >= 5 && name.substr(name.size()-5) == ".part")
            return aura_validate_nonempty_file(path, nullptr);
        return aura_fs_probe_file(path) == AURA_PROBE_REGULAR;
    };
    if (aura_recover_atomic_file_validated(globalIniPath.c_str(), iniValidator, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    if (aura_recover_atomic_file_validated(backupIniPath.c_str(), iniValidator, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    if (aura_recover_atomic_file_validated(txJsonPath.c_str(), aura_validate_json_object_file, nullptr) ==
        AURA_RECOVER_BLOCKED_CORRUPT) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }

    const AuraProbeStatus txProbe = aura_fs_probe_file(txJsonPath.c_str());
    if (txProbe == AURA_PROBE_ERROR) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    if (txProbe == AURA_PROBE_ABSENT) {
        const auto backup = aura_fs_probe_file(backupIniPath.c_str());
        if (backup == AURA_PROBE_ABSENT) return BootstrapRestoreStatus::Clean;
        // Crash between backup and journal publication. Never discard an
        // unmatched backup or guess which copy was intended.
        std::string original, live;
        if (backup != AURA_PROBE_REGULAR ||
            !ComputeFileSha256Hex(backupIniPath, original) ||
            !ComputeFileSha256Hex(globalIniPath, live) || original != live ||
            std::remove(backupIniPath.c_str()) != 0)
            return BootstrapRestoreStatus::FailedPreserveEvidence;
        return BootstrapRestoreStatus::Clean;
    }

    std::string raw;
    NdsBootstrapTxRecord tx;
    if (!swap_detail::ReadTextFileStrict(txJsonPath, raw) || !ParseNdsBootstrapTxJson(raw, tx)) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }

    const AuraProbeStatus liveProbe = aura_fs_probe_file(globalIniPath.c_str());
    if (liveProbe == AURA_PROBE_ERROR) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    const bool liveExists = (liveProbe == AURA_PROBE_REGULAR);
    if (liveExists) {
        std::string liveSha;
        if (!ComputeFileSha256Hex(globalIniPath, liveSha)) {
            return BootstrapRestoreStatus::FailedPreserveEvidence;
        }
        if (liveSha != tx.stagedSha256) {
            // Another shell or user edited global nds-bootstrap.ini afterwards — NEVER overwrite their edits!
            if (aura_fs_probe_file(backupIniPath.c_str()) == AURA_PROBE_REGULAR &&
                std::remove(backupIniPath.c_str()) != 0) {
                return BootstrapRestoreStatus::FailedPreserveEvidence;
            }
            if (std::remove(txJsonPath.c_str()) != 0) {
                return BootstrapRestoreStatus::FailedPreserveEvidence;
            }
            return BootstrapRestoreStatus::SkippedExternalModification;
        }
    }

    if (tx.originalExisted) {
        std::string bakSha;
        if (!ComputeFileSha256Hex(backupIniPath, bakSha) || bakSha != tx.originalSha256) {
            return BootstrapRestoreStatus::FailedPreserveEvidence;
        }
        if (!aura_atomic_copy_file(backupIniPath.c_str(), globalIniPath.c_str())) {
            return BootstrapRestoreStatus::FailedPreserveEvidence;
        }
        if (std::remove(backupIniPath.c_str()) != 0 || std::remove(txJsonPath.c_str()) != 0) {
            return BootstrapRestoreStatus::FailedPreserveEvidence;
        }
        return BootstrapRestoreStatus::RestoredOriginal;
    }

    if (liveExists && std::remove(globalIniPath.c_str()) != 0) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    if (aura_fs_probe_file(backupIniPath.c_str()) == AURA_PROBE_REGULAR &&
        std::remove(backupIniPath.c_str()) != 0) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    if (std::remove(txJsonPath.c_str()) != 0) {
        return BootstrapRestoreStatus::FailedPreserveEvidence;
    }
    return BootstrapRestoreStatus::RemovedStagedOriginalAbsent;
}

}  // namespace aura
