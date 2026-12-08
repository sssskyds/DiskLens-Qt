#pragma once

#include "FileSystemNode.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace disklens {

enum class OrganizerRule {
    ByExtensionCategory,
    ByYearMonth,
    BySizeTier,
    ByFirstLetter
};

enum class ConflictPolicy {
    AutoRename,
    Skip,
    Overwrite
};

struct OrganizePlanItem {
    std::string sourcePath;
    std::string sourceName;
    std::string targetSubfolder;
    std::string resolvedName;
    std::string destinationPath;
    uint64_t sizeBytes = 0;
    bool hasConflict = false;
};

struct TemplateEntry {
    std::string relativePath;
    bool isDir = false;
    std::string content;
};

struct ProjectTemplate {
    std::string id;
    std::string name;
    std::string stack;
    std::string description;
    std::vector<TemplateEntry> entries;
};

class OrganizerAndTemplateEngine {
public:
    static std::string resolveConflictFilename(
        const std::string& fileName,
        const std::unordered_set<std::string>& existingLower,
        ConflictPolicy policy,
        bool* outHasConflict = nullptr);

    static std::vector<OrganizePlanItem> previewOrganize(
        const std::shared_ptr<FSNode>& folder,
        OrganizerRule rule,
        ConflictPolicy policy);

    static int applyOrganizePlan(
        const std::vector<OrganizePlanItem>& plan,
        ConflictPolicy policy,
        int* outSkipped = nullptr,
        int* outFailed = nullptr);

    static std::vector<ProjectTemplate> builtInTemplates();

    static std::vector<std::string> previewTemplate(
        const ProjectTemplate& tpl,
        const std::string& projectName);

    static bool scaffoldTemplate(
        const ProjectTemplate& tpl,
        const std::string& destinationDir,
        const std::string& projectName,
        std::string* outError = nullptr);
};

} // namespace disklens
