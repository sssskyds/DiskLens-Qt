#pragma once

#include "ByteFormatter.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace disklens {

enum class FileCategory {
    Code,
    BuildArtifacts,
    ContainersAndVMs,
    Media,
    Archives,
    Documents,
    DatabasesAndLogs,
    SystemAndBinaries,
    Other
};

inline std::string categoryToString(FileCategory cat) {
    switch (cat) {
        case FileCategory::Code: return "Code";
        case FileCategory::BuildArtifacts: return "Build Artifacts";
        case FileCategory::ContainersAndVMs: return "Containers & VMs";
        case FileCategory::Media: return "Media";
        case FileCategory::Archives: return "Archives";
        case FileCategory::Documents: return "Documents";
        case FileCategory::DatabasesAndLogs: return "Databases & Logs";
        case FileCategory::SystemAndBinaries: return "System & Binaries";
        case FileCategory::Other: return "Other";
    }
    return "Other";
}

inline std::string categoryHexColor(FileCategory cat) {
    switch (cat) {
        case FileCategory::Code: return "#3B82F6";
        case FileCategory::BuildArtifacts: return "#F59E0B";
        case FileCategory::ContainersAndVMs: return "#8B5CF6";
        case FileCategory::Media: return "#EC4899";
        case FileCategory::Archives: return "#14B8A6";
        case FileCategory::Documents: return "#10B981";
        case FileCategory::DatabasesAndLogs: return "#F97316";
        case FileCategory::SystemAndBinaries: return "#64748B";
        case FileCategory::Other: return "#475569";
    }
    return "#475569";
}

enum class DevArtifactKind {
    None,
    NodeModules,
    RustTarget,
    CppBuild,
    GitDir,
    PythonVenv,
    CacheDir,
    ContainerImage
};

inline FileCategory classifyExtension(std::string_view extRaw, std::string_view nameRaw = "") {
    std::string ext = toLowerAscii(extRaw);
    if (!ext.empty() && ext[0] == '.') ext.erase(ext.begin());
    std::string name = toLowerAscii(nameRaw);

    static const std::unordered_set<std::string> kCode = {
        "ts", "tsx", "js", "jsx", "cpp", "cc", "cxx", "c", "h", "hpp", "hxx",
        "rs", "go", "py", "java", "cs", "swift", "kt", "rb", "php", "json",
        "yaml", "yml", "toml", "xml", "html", "css", "scss", "sql", "sh",
        "ps1", "bat", "cmake", "qss", "ui", "qrc"
    };
    if (kCode.count(ext) || name == "makefile" || name == "dockerfile" || name == "cmakelists.txt") {
        return FileCategory::Code;
    }

    static const std::unordered_set<std::string> kBuild = {
        "o", "obj", "pdb", "ilk", "pch", "lib", "a", "rlib", "rmeta", "d", "map", "wasm", "pyc", "class"
    };
    if (kBuild.count(ext)) return FileCategory::BuildArtifacts;

    static const std::unordered_set<std::string> kVm = {
        "vhdx", "vmdk", "vdi", "qcow2", "iso", "img", "ova"
    };
    if (kVm.count(ext)) return FileCategory::ContainersAndVMs;

    static const std::unordered_set<std::string> kMedia = {
        "mp4", "mkv", "mov", "avi", "webm", "png", "jpg", "jpeg", "webp", "svg", "psd", "wav", "flac", "mp3"
    };
    if (kMedia.count(ext)) return FileCategory::Media;

    static const std::unordered_set<std::string> kArchive = {
        "zip", "7z", "tar", "gz", "zst", "xz", "rar", "tgz", "bz2"
    };
    if (kArchive.count(ext)) return FileCategory::Archives;

    static const std::unordered_set<std::string> kDocs = {
        "md", "pdf", "docx", "xlsx", "pptx", "txt", "csv", "rtf"
    };
    if (kDocs.count(ext)) return FileCategory::Documents;

    static const std::unordered_set<std::string> kDb = {
        "db", "sqlite", "sqlite3", "parquet", "log", "jsonl", "wal", "dump", "bak"
    };
    if (kDb.count(ext)) return FileCategory::DatabasesAndLogs;

    static const std::unordered_set<std::string> kBin = {
        "exe", "dll", "sys", "msi", "so", "dylib", "bin", "dat", "pak", "nupkg"
    };
    if (kBin.count(ext)) return FileCategory::SystemAndBinaries;

    return FileCategory::Other;
}

inline DevArtifactKind detectDevArtifact(std::string_view nameRaw, bool isDir) {
    std::string lower = toLowerAscii(nameRaw);
    if (isDir) {
        if (lower == "node_modules") return DevArtifactKind::NodeModules;
        if (lower == "target") return DevArtifactKind::RustTarget;
        if (lower == ".git") return DevArtifactKind::GitDir;
        if (lower == "build" || lower == "dist" || lower == "out" ||
            lower.rfind("build-", 0) == 0 || lower.rfind("cmake-build-", 0) == 0) {
            return DevArtifactKind::CppBuild;
        }
        if (lower == ".venv" || lower == "venv" || lower == "__pycache__") {
            return DevArtifactKind::PythonVenv;
        }
        if (lower == ".cache" || lower == ".next" || lower == ".nuxt") {
            return DevArtifactKind::CacheDir;
        }
    } else {
        if (lower.size() > 5 && lower.substr(lower.size() - 5) == ".vhdx") {
            return DevArtifactKind::ContainerImage;
        }
    }
    return DevArtifactKind::None;
}

struct FSNode {
    std::string name;
    std::string path;
    std::string extension;
    bool isDir = false;
    bool isHidden = false;
    bool isReadOnly = false;
    bool isReparsePoint = false;
    bool isBrokenSymlink = false;
    uint64_t size = 0;         // Direct file size or computed recursive folder size
    uint64_t fileCount = 0;    // Recursive nested file count
    uint64_t folderCount = 0;  // Recursive nested folder count
    int64_t modifiedEpochSec = 0;
    FileCategory category = FileCategory::Other;
    DevArtifactKind artifactKind = DevArtifactKind::None;
    std::string lockingProcess;
    std::string sha256;
    std::vector<std::shared_ptr<FSNode>> children;
};

inline void computeTreeMetrics(const std::shared_ptr<FSNode>& node) {
    if (!node) return;
    if (!node->isDir) {
        node->fileCount = 1;
        node->folderCount = 0;
        return;
    }

    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    uint64_t totalFolders = 0;

    for (const auto& child : node->children) {
        computeTreeMetrics(child);
        totalBytes += child->size;
        if (child->isDir) {
            totalFolders += 1 + child->folderCount;
            totalFiles += child->fileCount;
        } else {
            totalFiles += 1;
        }
    }

    node->size = totalBytes;
    node->fileCount = totalFiles;
    node->folderCount = totalFolders;
}

struct FolderUsageRow {
    std::shared_ptr<FSNode> node;
    uint64_t bytes = 0;
    FormattedSize formattedSize;
    double shareOfParentPct = 0.0;
    double barWidthPct = 0.0; // Normalized against largest sibling for clear visual bars
};

enum class FolderSortColumn {
    Name,
    Size,
    Kind,
    Modified
};

inline std::vector<FolderUsageRow> computeFolderUsage(
    const std::shared_ptr<FSNode>& folder,
    FolderSortColumn sortCol = FolderSortColumn::Size,
    bool ascending = false,
    std::string_view filterText = "") {

    std::vector<FolderUsageRow> rows;
    if (!folder) return rows;

    std::string needle = toLowerAscii(filterText);
    uint64_t parentTotal = 0;
    uint64_t maxSibling = 1;

    for (const auto& child : folder->children) {
        parentTotal += child->size;
        if (child->size > maxSibling) maxSibling = child->size;
    }
    if (parentTotal == 0) parentTotal = 1;

    rows.reserve(folder->children.size());
    for (const auto& child : folder->children) {
        if (!needle.empty()) {
            std::string lowerName = toLowerAscii(child->name);
            std::string lowerExt = toLowerAscii(child->extension);
            if (lowerName.find(needle) == std::string::npos &&
                lowerExt.find(needle) == std::string::npos) {
                continue;
            }
        }
        FolderUsageRow row;
        row.node = child;
        row.bytes = child->size;
        row.formattedSize = formatSmartBytes(child->size);
        row.shareOfParentPct = (static_cast<double>(child->size) / static_cast<double>(parentTotal)) * 100.0;
        row.barWidthPct = child->size > 0
            ? std::max(2.0, (static_cast<double>(child->size) / static_cast<double>(maxSibling)) * 100.0)
            : 0.0;
        rows.push_back(std::move(row));
    }

    std::sort(rows.begin(), rows.end(), [&](const FolderUsageRow& a, const FolderUsageRow& b) {
        if (sortCol != FolderSortColumn::Size && a.node->isDir != b.node->isDir) {
            return a.node->isDir > b.node->isDir;
        }
        int cmp = 0;
        switch (sortCol) {
            case FolderSortColumn::Size:
                cmp = (a.bytes < b.bytes) ? -1 : (a.bytes > b.bytes ? 1 : 0);
                break;
            case FolderSortColumn::Name: {
                std::string an = toLowerAscii(a.node->name);
                std::string bn = toLowerAscii(b.node->name);
                cmp = an.compare(bn);
                break;
            }
            case FolderSortColumn::Kind: {
                std::string ak = a.node->isDir ? "0_folder" : toLowerAscii(a.node->extension);
                std::string bk = b.node->isDir ? "0_folder" : toLowerAscii(b.node->extension);
                cmp = ak.compare(bk);
                break;
            }
            case FolderSortColumn::Modified:
                cmp = (a.node->modifiedEpochSec < b.node->modifiedEpochSec) ? -1
                    : (a.node->modifiedEpochSec > b.node->modifiedEpochSec ? 1 : 0);
                break;
        }
        return ascending ? (cmp < 0) : (cmp > 0);
    });

    return rows;
}

} // namespace disklens
