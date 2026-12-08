#pragma once

#include "FileSystemNode.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace disklens {

enum class SearchMode {
    Substring,
    Glob,
    Regex
};

struct SearchQuery {
    std::string pattern;
    SearchMode mode = SearchMode::Glob;
    bool includeDirectories = true;
    bool onlyDevArtifacts = false;
    bool onlyLongPaths = false;
    uint64_t minSizeBytes = 0;
    uint64_t maxSizeBytes = 0; // 0 = unbounded
};

struct SearchReport {
    std::vector<std::shared_ptr<FSNode>> matches;
    uint64_t scannedCount = 0;
    double elapsedMs = 0.0;
    std::string regexError;
};

struct DuplicateGroup {
    std::string sha256;
    uint64_t fileSize = 0;
    uint64_t reclaimableBytes = 0;
    std::vector<std::shared_ptr<FSNode>> files;
};

struct CategorySummary {
    FileCategory category = FileCategory::Other;
    uint64_t totalBytes = 0;
    uint64_t fileCount = 0;
    double sharePct = 0.0;
};

class DuplicateAndSearchEngine {
public:
    static SearchReport searchTree(const std::shared_ptr<FSNode>& root, const SearchQuery& query);

    /**
     * Exact two-stage duplicate finder:
     *   Stage 1: Group files by exact byte size (eliminates ~98% of candidates with zero I/O).
     *   Stage 2: Compute full cryptographic SHA-256 hash on size collisions (zero false positives).
     */
    static std::vector<DuplicateGroup> findDuplicates(
        const std::shared_ptr<FSNode>& root,
        std::atomic<bool>& cancelFlag);

    static std::vector<CategorySummary> analyzeCategories(const std::shared_ptr<FSNode>& root);
    static std::vector<std::shared_ptr<FSNode>> topLargeFiles(const std::shared_ptr<FSNode>& root, size_t limit = 50);

    /** Pure C++20 SHA-256 hex digest over raw bytes or an on-disk file. */
    static std::string sha256Bytes(const uint8_t* data, size_t len);
    static std::string sha256File(const std::string& filePath);
};

} // namespace disklens
