#include "core/ByteFormatter.h"
#include "core/DiskRepairEngine.h"
#include "core/DuplicateAndSearchEngine.h"
#include "core/FileSystemNode.h"
#include "core/OrganizerAndTemplateEngine.h"
#include "core/Win32FastIO.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace fs = std::filesystem;
using namespace disklens;

namespace {

int g_passed = 0;

void expect(bool cond, const std::string& msg) {
    if (!cond) {
        throw std::runtime_error("Assertion failed: " + msg);
    }
}

void runTest(const std::string& name, const std::function<void()>& fn) {
    try {
        fn();
        ++g_passed;
        std::cout << "[PASS] " << name << "\n";
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << name << " -> " << ex.what() << "\n";
        std::exit(1);
    }
}

void writeFileBytes(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

} // namespace

int main() {
    runTest("Smart byte formatting scales B / KB / MB / GB / TB accurately", [] {
        auto b = formatSmartBytes(512);
        expect(b.unit == SizeUnit::Bytes && b.text == "512 B", "512 B mismatch: " + b.text);

        auto kb = formatSmartBytes(24 * kKB);
        expect(kb.unit == SizeUnit::KB && kb.text == "24.0 KB", "24 KB mismatch: " + kb.text);

        auto mb = formatSmartBytes(150 * kMB);
        expect(mb.unit == SizeUnit::MB && mb.text == "150.0 MB", "150 MB mismatch: " + mb.text);

        auto gb = formatSmartBytes(2ULL * kGB + 512ULL * kMB);
        expect(gb.unit == SizeUnit::GB && gb.text == "2.50 GB", "2.5 GB mismatch: " + gb.text);

        auto tb = formatSmartBytes(3ULL * kTB);
        expect(tb.unit == SizeUnit::TB && tb.text == "3.00 TB", "3 TB mismatch: " + tb.text);
    });

    runTest("Win32 NT long-path prefix and filename validation harden edge cases", [] {
        expect(toWin32LongPath(L"C:/dev/repo") == L"\\\\?\\C:\\dev\\repo", "Drive long path");
        expect(toWin32LongPath(L"\\\\server\\share\\file") == L"\\\\?\\UNC\\server\\share\\file", "UNC long path");
        expect(toWin32LongPath(L"\\\\?\\C:\\already") == L"\\\\?\\C:\\already", "Idempotent long path");
        expect(isWindowsLongPath(std::string(265, 'a')), "Long path detection");

        expect(validateWindowsName("disklens-pro").valid, "Valid name rejected");
        expect(!validateWindowsName("").valid, "Empty accepted");
        expect(!validateWindowsName("../escape").valid, "Traversal accepted");
        expect(!validateWindowsName("bad:name").valid, "Colon accepted");
        expect(!validateWindowsName("trailing.").valid, "Trailing dot accepted");
        expect(!validateWindowsName("CON.txt").valid, "Reserved CON accepted");
        expect(!validateWindowsName("COM1").valid, "Reserved COM1 accepted");
    });

    runTest("Tree metrics and FolderUsage bar calculation", [] {
        auto root = std::make_shared<FSNode>();
        root->name = "workspace";
        root->path = "C:\\workspace";
        root->isDir = true;

        auto d1 = std::make_shared<FSNode>();
        d1->name = "node_modules";
        d1->path = "C:\\workspace\\node_modules";
        d1->isDir = true;
        d1->artifactKind = detectDevArtifact(d1->name, true);

        auto f1 = std::make_shared<FSNode>();
        f1->name = "bundle.js";
        f1->path = "C:\\workspace\\node_modules\\bundle.js";
        f1->extension = "js";
        f1->size = 600 * kMB;
        d1->children.push_back(f1);

        auto d2 = std::make_shared<FSNode>();
        d2->name = "src";
        d2->path = "C:\\workspace\\src";
        d2->isDir = true;

        auto f2 = std::make_shared<FSNode>();
        f2->name = "main.cpp";
        f2->path = "C:\\workspace\\src\\main.cpp";
        f2->extension = "cpp";
        f2->size = 200 * kMB;
        d2->children.push_back(f2);

        root->children = {d2, d1};
        computeTreeMetrics(root);

        expect(root->size == 800 * kMB, "Recursive root size mismatch");
        expect(root->fileCount == 2 && root->folderCount == 2, "Recursive counts mismatch");
        expect(d1->artifactKind == DevArtifactKind::NodeModules, "Artifact detection mismatch");

        auto rows = computeFolderUsage(root, FolderSortColumn::Size, false);
        expect(rows.size() == 2, "Expected 2 rows");
        expect(rows[0].node->name == "node_modules", "Largest folder should be first");
        expect(std::abs(rows[0].barWidthPct - 100.0) < 0.01, "Largest sibling bar should be 100%");
        expect(std::abs(rows[0].shareOfParentPct - 75.0) < 0.01, "Expected 75% share");
        expect(std::abs(rows[1].shareOfParentPct - 25.0) < 0.01, "Expected 25% share");
        expect(rows[0].formattedSize.unit == SizeUnit::MB, "600 MB should format in MB");
    });

    runTest("FIPS 180-4 SHA-256 matches NIST test vectors", [] {
        const std::string emptyHash = DuplicateAndSearchEngine::sha256Bytes(nullptr, 0);
        expect(emptyHash == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
               "Empty SHA-256 mismatch: " + emptyHash);

        const std::string abc = "abc";
        const std::string abcHash = DuplicateAndSearchEngine::sha256Bytes(
            reinterpret_cast<const uint8_t*>(abc.data()), abc.size());
        expect(abcHash == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
               "abc SHA-256 mismatch: " + abcHash);
    });

    runTest("Live filesystem scan, parallel usage, SHA-256 duplicates, search, copy, rename & fast delete", [] {
        const fs::path base = fs::temp_directory_path() / "disklens_pro_unit_test_suite";
        std::error_code ec;
        fs::remove_all(base, ec);
        fs::create_directories(base);

        // Create test tree with duplicate files, same-size non-duplicate, and dev artifact folder
        writeFileBytes(base / "src" / "main.cpp", "int main() { return 0; }\n");
        writeFileBytes(base / "node_modules" / "pkg" / "index.js", std::string(4096, 'A'));
        writeFileBytes(base / "backups" / "copy_a.bin", std::string(2048, 'X'));
        writeFileBytes(base / "backups" / "copy_b.bin", std::string(2048, 'X'));
        writeFileBytes(base / "backups" / "same_size_diff.bin", std::string(2048, 'Y'));

        std::atomic<bool> cancel{false};
        FastOpStats stats;
        ScanOptions opts;
        opts.analyzeStorageRecursively = true;
        opts.buildFullTree = true;
        auto tree = Win32FastIO::scanDirectory(base.string(), opts, cancel, &stats);
        expect(tree != nullptr && tree->isDir, "Scan root failed");
        expect(tree->children.size() == 3, "Expected 3 top-level dirs");
        expect(tree->size >= 4096 + 2048 * 3, "Total scanned bytes too low");

        // Duplicates: only copy_a.bin and copy_b.bin should match (NOT same_size_diff.bin)
        auto dups = DuplicateAndSearchEngine::findDuplicates(tree, cancel);
        expect(dups.size() == 1, "Expected exactly 1 duplicate SHA-256 group");
        expect(dups[0].files.size() == 2, "Expected 2 identical files in duplicate group");
        expect(dups[0].reclaimableBytes == 2048, "Reclaimable bytes should be 2048");

        // Search: glob, regex, invalid regex safety, artifact filter
        SearchQuery qGlob;
        qGlob.pattern = "*.cpp";
        qGlob.mode = SearchMode::Glob;
        auto rGlob = DuplicateAndSearchEngine::searchTree(tree, qGlob);
        expect(rGlob.matches.size() == 1 && rGlob.matches[0]->name == "main.cpp", "Glob search failed");

        SearchQuery qBadRegex;
        qBadRegex.pattern = "[unclosed";
        qBadRegex.mode = SearchMode::Regex;
        auto rBad = DuplicateAndSearchEngine::searchTree(tree, qBadRegex);
        expect(!rBad.regexError.empty() && rBad.matches.empty(), "Invalid regex should report error safely");

        SearchQuery qArt;
        qArt.onlyDevArtifacts = true;
        auto rArt = DuplicateAndSearchEngine::searchTree(tree, qArt);
        expect(rArt.matches.size() == 1 && rArt.matches[0]->name == "node_modules", "Artifact search failed");

        // Create dir, copy, rename, fastDelete
        std::string err;
        expect(Win32FastIO::createDirectory((base / "staging").string(), &err), "createDirectory failed: " + err);
        auto copyStats = Win32FastIO::fastCopyPaths({(base / "src").string()}, (base / "staging").string(), cancel);
        expect(copyStats.errors.empty() && fs::exists(base / "staging" / "src" / "main.cpp"), "fastCopyPaths failed");

        expect(Win32FastIO::renamePath((base / "staging" / "src").string(),
                                       (base / "staging" / "src_renamed").string(), &err),
               "renamePath failed: " + err);
        expect(fs::exists(base / "staging" / "src_renamed" / "main.cpp"), "Renamed folder missing");

        auto delStats = Win32FastIO::fastDeletePaths({(base / "node_modules").string()}, cancel);
        expect(delStats.errors.empty() && !fs::exists(base / "node_modules"), "fastDeletePaths failed");

        // Cleanup
        fs::remove_all(base, ec);
    });

    runTest("Organizer conflict resolution (extensionless safe) and template scaffolding", [] {
        std::unordered_set<std::string> existing = {"makefile", "report.pdf", "report (1).pdf"};
        bool conflict = false;
        expect(OrganizerAndTemplateEngine::resolveConflictFilename("Makefile", existing, ConflictPolicy::AutoRename, &conflict) == "Makefile (1)" && conflict,
               "Extensionless auto-rename failed");
        expect(OrganizerAndTemplateEngine::resolveConflictFilename("report.pdf", existing, ConflictPolicy::AutoRename, &conflict) == "report (2).pdf" && conflict,
               "Extension auto-rename failed");

        const fs::path base = fs::temp_directory_path() / "disklens_pro_template_test";
        std::error_code ec;
        fs::remove_all(base, ec);
        fs::create_directories(base);

        auto templates = OrganizerAndTemplateEngine::builtInTemplates();
        expect(templates.size() >= 3, "Expected >= 3 built-in templates");

        std::string err;
        expect(!OrganizerAndTemplateEngine::scaffoldTemplate(templates[0], base.string(), "../bad", &err),
               "Traversal project name must be rejected");
        expect(OrganizerAndTemplateEngine::scaffoldTemplate(templates[0], base.string(), "MyCppApp", &err),
               "Valid scaffold failed: " + err);
        expect(fs::exists(base / "MyCppApp" / "CMakeLists.txt"), "Scaffolded CMakeLists.txt missing");

        fs::remove_all(base, ec);
    });

    runTest("Drive Repair catalog provides 15 Windows low-level operations and clean PS1 script", [] {
        auto ops = DiskRepairEngine::allOperations();
        expect(ops.size() == 15, "Expected 15 drive repair operations, got " + std::to_string(ops.size()));

        std::string cmd = DiskRepairEngine::formatCommand("fsutil dirty query {DRIVE} && Repair-Volume -DriveLetter {LETTER}", "d");
        expect(cmd == "fsutil dirty query D: && Repair-Volume -DriveLetter D", "Command formatting failed: " + cmd);

        std::string script = DiskRepairEngine::buildElevationScript("D:", {ops[0], ops[1]});
        expect(script.find("#Requires -RunAsAdministrator") != std::string::npos, "Script missing admin guard");
        expect(script.find("D:") != std::string::npos, "Script missing target drive");
    });

    std::cout << "\nAll " << g_passed << " DiskLens Pro C++20 core tests passed.\n";
    return 0;
}
