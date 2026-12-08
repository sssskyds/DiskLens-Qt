#include "DuplicateAndSearchEngine.h"

#include <array>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <unordered_map>

namespace disklens {

namespace {

// Self-contained FIPS 180-4 SHA-256 implementation (zero external OpenSSL dependency)
class Sha256State {
public:
    Sha256State() { reset(); }

    void reset() {
        h_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
              0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        bitLen_ = 0;
        bufLen_ = 0;
    }

    void update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            buf_[bufLen_++] = data[i];
            if (bufLen_ == 64) {
                transform(buf_.data());
                bitLen_ += 512;
                bufLen_ = 0;
            }
        }
    }

    std::string finalHex() {
        uint64_t totalBits = bitLen_ + static_cast<uint64_t>(bufLen_) * 8ULL;
        buf_[bufLen_++] = 0x80;
        if (bufLen_ > 56) {
            while (bufLen_ < 64) buf_[bufLen_++] = 0;
            transform(buf_.data());
            bufLen_ = 0;
        }
        while (bufLen_ < 56) buf_[bufLen_++] = 0;
        for (int i = 7; i >= 0; --i) {
            buf_[bufLen_++] = static_cast<uint8_t>((totalBits >> (i * 8)) & 0xFFu);
        }
        transform(buf_.data());

        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (uint32_t word : h_) {
            oss << std::setw(8) << word;
        }
        return oss.str();
    }

private:
    static constexpr uint32_t rotr(uint32_t x, uint32_t n) {
        return (x >> n) | (x << (32 - n));
    }

    void transform(const uint8_t block[64]) {
        static constexpr std::array<uint32_t, 64> k = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };

        uint32_t w[64]{};
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];

        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = h + S1 + ch + k[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    std::array<uint32_t, 8> h_{};
    std::array<uint8_t, 64> buf_{};
    uint64_t bitLen_ = 0;
    size_t bufLen_ = 0;
};

std::string globToRegexPattern(std::string_view glob) {
    std::string out = "^";
    for (char c : glob) {
        switch (c) {
            case '*': out += ".*"; break;
            case '?': out += '.'; break;
            case '.': case '+': case '(': case ')': case '[': case ']':
            case '{': case '}': case '^': case '$': case '|': case '\\':
                out.push_back('\\');
                out.push_back(c);
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    out += "$";
    return out;
}

void collectAllNodes(const std::shared_ptr<FSNode>& node, std::vector<std::shared_ptr<FSNode>>& out, bool includeDirs) {
    if (!node) return;
    if (includeDirs || !node->isDir) {
        out.push_back(node);
    }
    for (const auto& child : node->children) {
        collectAllNodes(child, out, includeDirs);
    }
}

} // namespace

std::string DuplicateAndSearchEngine::sha256Bytes(const uint8_t* data, size_t len) {
    Sha256State state;
    if (data && len > 0) state.update(data, len);
    return state.finalHex();
}

std::string DuplicateAndSearchEngine::sha256File(const std::string& filePath) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file) return {};
    Sha256State state;
    std::vector<uint8_t> buf(256 * 1024);
    while (file) {
        file.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        std::streamsize got = file.gcount();
        if (got > 0) state.update(buf.data(), static_cast<size_t>(got));
    }
    return state.finalHex();
}

SearchReport DuplicateAndSearchEngine::searchTree(const std::shared_ptr<FSNode>& root, const SearchQuery& query) {
    const auto t0 = std::chrono::steady_clock::now();
    SearchReport report;
    if (!root) return report;

    std::regex compiled;
    bool useRegex = false;
    if (!query.pattern.empty() && (query.mode == SearchMode::Regex || query.mode == SearchMode::Glob)) {
        try {
            std::string rxText = (query.mode == SearchMode::Glob)
                ? globToRegexPattern(query.pattern)
                : query.pattern;
            compiled = std::regex(rxText, std::regex_constants::icase | std::regex_constants::ECMAScript);
            useRegex = true;
        } catch (const std::regex_error& ex) {
            report.regexError = ex.what();
            return report;
        }
    }

    std::string lowerNeedle = toLowerAscii(query.pattern);
    std::vector<std::shared_ptr<FSNode>> all;
    collectAllNodes(root, all, true);
    report.scannedCount = all.size();

    for (const auto& node : all) {
        if (!query.includeDirectories && node->isDir) continue;
        if (query.onlyDevArtifacts && node->artifactKind == DevArtifactKind::None) continue;
        if (query.onlyLongPaths && !isWindowsLongPath(node->path)) continue;
        if (node->size < query.minSizeBytes) continue;
        if (query.maxSizeBytes > 0 && node->size > query.maxSizeBytes) continue;

        if (!query.pattern.empty()) {
            bool matched = false;
            if (useRegex) {
                matched = std::regex_search(node->name, compiled) || std::regex_search(node->path, compiled);
            } else {
                matched = (toLowerAscii(node->name).find(lowerNeedle) != std::string::npos) ||
                          (toLowerAscii(node->path).find(lowerNeedle) != std::string::npos);
            }
            if (!matched) continue;
        }
        report.matches.push_back(node);
    }

    std::sort(report.matches.begin(), report.matches.end(), [](const auto& a, const auto& b) {
        return a->size > b->size;
    });

    const auto t1 = std::chrono::steady_clock::now();
    report.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return report;
}

std::vector<DuplicateGroup> DuplicateAndSearchEngine::findDuplicates(
    const std::shared_ptr<FSNode>& root,
    std::atomic<bool>& cancelFlag) {

    std::vector<std::shared_ptr<FSNode>> files;
    collectAllNodes(root, files, false);

    // Stage 1: Exact byte size buckets
    std::unordered_map<uint64_t, std::vector<std::shared_ptr<FSNode>>> bySize;
    for (const auto& f : files) {
        if (f->size == 0) continue;
        bySize[f->size].push_back(f);
    }

    // Stage 2: Cryptographic SHA-256 verification on size collisions
    std::vector<DuplicateGroup> groups;
    for (auto& [sizeBytes, candidates] : bySize) {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        if (candidates.size() < 2) continue;

        std::unordered_map<std::string, std::vector<std::shared_ptr<FSNode>>> byHash;
        for (const auto& f : candidates) {
            if (cancelFlag.load(std::memory_order_relaxed)) break;
            std::string hash = !f->sha256.empty() ? f->sha256 : sha256File(f->path);
            if (hash.empty()) continue;
            f->sha256 = hash;
            byHash[hash].push_back(f);
        }

        for (auto& [hash, matched] : byHash) {
            if (matched.size() < 2) continue;
            DuplicateGroup grp;
            grp.sha256 = hash;
            grp.fileSize = sizeBytes;
            grp.reclaimableBytes = sizeBytes * (matched.size() - 1);
            grp.files = std::move(matched);
            groups.push_back(std::move(grp));
        }
    }

    std::sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) {
        return a.reclaimableBytes > b.reclaimableBytes;
    });
    return groups;
}

std::vector<CategorySummary> DuplicateAndSearchEngine::analyzeCategories(const std::shared_ptr<FSNode>& root) {
    std::vector<std::shared_ptr<FSNode>> files;
    collectAllNodes(root, files, false);

    uint64_t totalBytes = 0;
    std::unordered_map<int, CategorySummary> map;
    for (const auto& f : files) {
        totalBytes += f->size;
        auto& entry = map[static_cast<int>(f->category)];
        entry.category = f->category;
        entry.totalBytes += f->size;
        entry.fileCount += 1;
    }

    std::vector<CategorySummary> out;
    out.reserve(map.size());
    for (auto& [_, summary] : map) {
        summary.sharePct = totalBytes > 0
            ? (static_cast<double>(summary.totalBytes) / static_cast<double>(totalBytes)) * 100.0
            : 0.0;
        out.push_back(summary);
    }

    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.totalBytes > b.totalBytes;
    });
    return out;
}

std::vector<std::shared_ptr<FSNode>> DuplicateAndSearchEngine::topLargeFiles(
    const std::shared_ptr<FSNode>& root, size_t limit) {

    std::vector<std::shared_ptr<FSNode>> files;
    collectAllNodes(root, files, false);
    if (files.size() > limit) {
        std::nth_element(files.begin(), files.begin() + static_cast<std::ptrdiff_t>(limit), files.end(),
                         [](const auto& a, const auto& b) { return a->size > b->size; });
        files.resize(limit);
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return a->size > b->size;
    });
    return files;
}

} // namespace disklens
