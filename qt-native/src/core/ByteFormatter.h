#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace disklens {

enum class SizeUnit {
    Bytes,
    KB,
    MB,
    GB,
    TB
};

struct FormattedSize {
    std::string text;
    double value = 0.0;
    SizeUnit unit = SizeUnit::Bytes;
};

constexpr uint64_t kKB = 1024ULL;
constexpr uint64_t kMB = kKB * 1024ULL;
constexpr uint64_t kGB = kMB * 1024ULL;
constexpr uint64_t kTB = kGB * 1024ULL;

/**
 * Smart magnitude formatter:
 *   < 1 KB  -> B
 *   < 1 MB  -> KB
 *   < 1 GB  -> MB
 *   < 1 TB  -> GB
 *   >= 1 TB -> TB
 */
inline FormattedSize formatSmartBytes(uint64_t bytes) {
    std::ostringstream oss;
    oss << std::fixed;

    if (bytes < kKB) {
        return {std::to_string(bytes) + " B", static_cast<double>(bytes), SizeUnit::Bytes};
    }
    if (bytes < kMB) {
        double v = static_cast<double>(bytes) / static_cast<double>(kKB);
        oss << std::setprecision(v >= 100.0 ? 0 : 1) << v << " KB";
        return {oss.str(), v, SizeUnit::KB};
    }
    if (bytes < kGB) {
        double v = static_cast<double>(bytes) / static_cast<double>(kMB);
        oss << std::setprecision(v >= 100.0 ? 1 : 2) << v << " MB";
        return {oss.str(), v, SizeUnit::MB};
    }
    if (bytes < kTB) {
        double v = static_cast<double>(bytes) / static_cast<double>(kGB);
        oss << std::setprecision(v >= 100.0 ? 1 : 2) << v << " GB";
        return {oss.str(), v, SizeUnit::GB};
    }
    double v = static_cast<double>(bytes) / static_cast<double>(kTB);
    oss << std::setprecision(2) << v << " TB";
    return {oss.str(), v, SizeUnit::TB};
}

inline std::string formatBytes(uint64_t bytes) {
    return formatSmartBytes(bytes).text;
}

inline std::string toLowerAscii(std::string_view input) {
    std::string out(input);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

/**
 * Converts a standard Windows path to the native NT \\?\ long-path namespace
 * so Win32 APIs handle paths up to 32,767 characters without MAX_PATH failures.
 */
inline std::wstring toWin32LongPath(const std::wstring& path) {
    if (path.empty()) return path;
    if (path.rfind(L"\\\\?\\", 0) == 0) return path;
    std::wstring normalized = path;
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
    if (normalized.rfind(L"\\\\", 0) == 0) {
        // UNC network path: \\server\share -> \\?\UNC\server\share
        return L"\\\\?\\UNC\\" + normalized.substr(2);
    }
    return L"\\\\?\\" + normalized;
}

inline bool isWindowsLongPath(std::string_view utf8Path) {
    return utf8Path.size() >= 260;
}

struct ValidationResult {
    bool valid = true;
    std::string error;
};

/**
 * Hardened Windows filename/project-name validator:
 * rejects empty names, path traversal (..), illegal Win32 characters,
 * trailing dots/spaces, and reserved DOS device names (CON, PRN, AUX, NUL, COM1-9, LPT1-9).
 */
inline ValidationResult validateWindowsName(std::string_view name) {
    if (name.empty()) {
        return {false, "Name cannot be empty."};
    }
    if (name.find("..") != std::string_view::npos) {
        return {false, "Path traversal ('..') is not allowed."};
    }
    constexpr std::string_view illegal = "<>:\"/\\|?*";
    for (unsigned char ch : name) {
        if (ch < 32 || illegal.find(static_cast<char>(ch)) != std::string_view::npos) {
            return {false, "Contains illegal Windows path characters (<>:\"/\\|?*)."};
        }
    }
    if (name.back() == '.' || name.back() == ' ') {
        return {false, "Windows names cannot end with a dot or space."};
    }

    std::string lower = toLowerAscii(name);
    // Strip extension before checking reserved device stem
    if (auto dot = lower.find('.'); dot != std::string::npos) {
        lower = lower.substr(0, dot);
    }
    if (lower == "con" || lower == "prn" || lower == "aux" || lower == "nul") {
        return {false, "Reserved Windows device name."};
    }
    if (lower.size() == 4 &&
        (lower.rfind("com", 0) == 0 || lower.rfind("lpt", 0) == 0) &&
        lower[3] >= '1' && lower[3] <= '9') {
        return {false, "Reserved Windows device port name."};
    }
    return {true, {}};
}

} // namespace disklens
