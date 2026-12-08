#include "OrganizerAndTemplateEngine.h"

#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace disklens {
namespace fs = std::filesystem;

namespace {

std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    if (from.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

std::string sizeTierFolder(uint64_t bytes) {
    if (bytes < 100 * kKB) return "01_Tiny";
    if (bytes < 5 * kMB) return "02_Small";
    if (bytes < 100 * kMB) return "03_Medium";
    if (bytes < kGB) return "04_Large";
    return "05_Huge";
}

std::string yearMonthFolder(int64_t epochSec) {
    std::time_t t = static_cast<std::time_t>(epochSec);
    std::tm tmVal{};
#ifdef _WIN32
    gmtime_s(&tmVal, &t);
#else
    gmtime_r(&t, &tmVal);
#endif
    std::ostringstream oss;
    oss << (tmVal.tm_year + 1900) << "-" << std::setw(2) << std::setfill('0') << (tmVal.tm_mon + 1);
    return oss.str();
}

} // namespace

std::string OrganizerAndTemplateEngine::resolveConflictFilename(
    const std::string& fileName,
    const std::unordered_set<std::string>& existingLower,
    ConflictPolicy policy,
    bool* outHasConflict) {

    const bool conflict = existingLower.count(toLowerAscii(fileName)) > 0;
    if (outHasConflict) *outHasConflict = conflict;

    if (!conflict || policy != ConflictPolicy::AutoRename) {
        return fileName;
    }

    const size_t dot = fileName.rfind('.');
    const bool hasExt = (dot != std::string::npos && dot > 0);
    const std::string stem = hasExt ? fileName.substr(0, dot) : fileName;
    const std::string ext = hasExt ? fileName.substr(dot) : "";

    for (int i = 1; i < 10000; ++i) {
        std::string candidate = stem + " (" + std::to_string(i) + ")" + ext;
        if (existingLower.count(toLowerAscii(candidate)) == 0) {
            return candidate;
        }
    }
    return stem + "_copy" + ext;
}

std::vector<OrganizePlanItem> OrganizerAndTemplateEngine::previewOrganize(
    const std::shared_ptr<FSNode>& folder,
    OrganizerRule rule,
    ConflictPolicy policy) {

    std::vector<OrganizePlanItem> plan;
    if (!folder) return plan;

    std::unordered_map<std::string, std::unordered_set<std::string>> bucketNames;
    for (const auto& sub : folder->children) {
        if (sub->isDir) {
            auto& set = bucketNames[toLowerAscii(sub->name)];
            for (const auto& grand : sub->children) {
                set.insert(toLowerAscii(grand->name));
            }
        }
    }

    for (const auto& child : folder->children) {
        if (child->isDir) continue;

        std::string targetFolder;
        switch (rule) {
            case OrganizerRule::ByExtensionCategory:
                targetFolder = replaceAll(replaceAll(categoryToString(child->category), " & ", "_"), " ", "_");
                break;
            case OrganizerRule::ByYearMonth:
                targetFolder = yearMonthFolder(child->modifiedEpochSec);
                break;
            case OrganizerRule::BySizeTier:
                targetFolder = sizeTierFolder(child->size);
                break;
            case OrganizerRule::ByFirstLetter: {
                char c = child->name.empty() ? '#' : static_cast<char>(std::toupper(static_cast<unsigned char>(child->name[0])));
                targetFolder = (c >= 'A' && c <= 'Z') ? std::string(1, c) : "#";
                break;
            }
        }

        auto& existing = bucketNames[toLowerAscii(targetFolder)];
        bool conflict = false;
        std::string resolved = resolveConflictFilename(child->name, existing, policy, &conflict);
        existing.insert(toLowerAscii(resolved));

        OrganizePlanItem item;
        item.sourcePath = child->path;
        item.sourceName = child->name;
        item.targetSubfolder = targetFolder;
        item.resolvedName = resolved;
        item.destinationPath = (fs::path(folder->path) / targetFolder / resolved).string();
        item.sizeBytes = child->size;
        item.hasConflict = conflict;
        plan.push_back(std::move(item));
    }

    return plan;
}

int OrganizerAndTemplateEngine::applyOrganizePlan(
    const std::vector<OrganizePlanItem>& plan,
    ConflictPolicy policy,
    int* outSkipped,
    int* outFailed) {

    int moved = 0, skipped = 0, failed = 0;
    for (const auto& item : plan) {
        if (item.hasConflict && policy == ConflictPolicy::Skip) {
            skipped++;
            continue;
        }
        std::error_code ec;
        fs::path dest(item.destinationPath);
        fs::create_directories(dest.parent_path(), ec);
        if (ec) {
            failed++;
            continue;
        }
        if (item.hasConflict && policy == ConflictPolicy::Overwrite && fs::exists(dest, ec)) {
            fs::remove(dest, ec);
        }
        fs::rename(fs::path(item.sourcePath), dest, ec);
        if (ec) {
            // Cross-device fallback
            fs::copy_file(fs::path(item.sourcePath), dest, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                fs::remove(fs::path(item.sourcePath), ec);
                moved++;
            } else {
                failed++;
            }
        } else {
            moved++;
        }
    }
    if (outSkipped) *outSkipped = skipped;
    if (outFailed) *outFailed = failed;
    return moved;
}

std::vector<ProjectTemplate> OrganizerAndTemplateEngine::builtInTemplates() {
    return {
        {
            "cpp-win32-cmake",
            "Win32 C++20 High-Perf Engine",
            "C++20 · CMake · Win32 IOCP",
            "Native Windows C++20 scaffold with CMakeLists, Win32 NT API headers, and CTest suite.",
            {
                {"CMakeLists.txt", false, "cmake_minimum_required(VERSION 3.22)\nproject({name} LANGUAGES CXX)\nset(CMAKE_CXX_STANDARD 20)\n"},
                {"src", true, ""},
                {"src/main.cpp", false, "#include <iostream>\nint main() { std::cout << \"{name} ready\\n\"; return 0; }\n"},
                {"tests", true, ""},
                {"tests/unit_tests.cpp", false, "// Unit tests for {name}\n"},
                {"README.md", false, "# {name}\n"}
            }
        },
        {
            "rust-systems-workspace",
            "Rust Systems Workspace",
            "Rust · Cargo Workspace · Rayon",
            "Multi-crate Cargo workspace configured for parallel directory traversal and SIMD hashing.",
            {
                {"Cargo.toml", false, "[workspace]\nmembers = [\"crates/core\"]\nresolver = \"2\"\n"},
                {"crates/core/src", true, ""},
                {"crates/core/src/lib.rs", false, "pub fn app() -> &'static str { \"{name}\" }\n"},
                {".gitignore", false, "/target\n"}
            }
        },
        {
            "ts-vite-workbench",
            "TypeScript + Vite Workbench",
            "TypeScript · React · Vite",
            "Modular TypeScript SPA layout with engine/component separation.",
            {
                {"package.json", false, "{\n  \"name\": \"{name}\",\n  \"private\": true,\n  \"type\": \"module\"\n}\n"},
                {"src/engine", true, ""},
                {"src/components", true, ""},
                {"README.md", false, "# {name}\n"}
            }
        }
    };
}

std::vector<std::string> OrganizerAndTemplateEngine::previewTemplate(
    const ProjectTemplate& tpl,
    const std::string& projectName) {

    std::vector<std::string> out;
    out.reserve(tpl.entries.size());
    for (const auto& entry : tpl.entries) {
        std::string rel = replaceAll(entry.relativePath, "{name}", projectName);
        out.push_back(projectName + "/" + rel + (entry.isDir ? "/" : ""));
    }
    return out;
}

bool OrganizerAndTemplateEngine::scaffoldTemplate(
    const ProjectTemplate& tpl,
    const std::string& destinationDir,
    const std::string& projectName,
    std::string* outError) {

    auto validation = validateWindowsName(projectName);
    if (!validation.valid) {
        if (outError) *outError = validation.error;
        return false;
    }

    std::error_code ec;
    fs::path projectRoot = fs::path(destinationDir) / projectName;
    fs::create_directories(projectRoot, ec);
    if (ec) {
        if (outError) *outError = ec.message();
        return false;
    }

    for (const auto& entry : tpl.entries) {
        if (entry.relativePath.find("..") != std::string::npos) {
            if (outError) *outError = "Unsafe template entry path rejected.";
            return false;
        }
        fs::path target = projectRoot / replaceAll(entry.relativePath, "{name}", projectName);
        if (entry.isDir) {
            fs::create_directories(target, ec);
        } else {
            fs::create_directories(target.parent_path(), ec);
            std::ofstream ofs(target, std::ios::binary);
            if (!ofs) {
                if (outError) *outError = "Failed writing file: " + target.string();
                return false;
            }
            ofs << replaceAll(entry.content, "{name}", projectName);
        }
    }
    return true;
}

} // namespace disklens
