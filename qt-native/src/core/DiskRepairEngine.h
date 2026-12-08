#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace disklens {

enum class RepairCategory {
    NtfsMft,
    PartitionBoot,
    PhysicalSmart,
    WindowsStack
};

inline std::string repairCategoryLabel(RepairCategory cat) {
    switch (cat) {
        case RepairCategory::NtfsMft: return "NTFS & MFT Internals";
        case RepairCategory::PartitionBoot: return "Partition Table & Boot";
        case RepairCategory::PhysicalSmart: return "Physical Media & NVMe SMART";
        case RepairCategory::WindowsStack: return "Windows Stack & Dev Locks";
    }
    return "General";
}

struct RepairOperation {
    std::string id;
    RepairCategory category = RepairCategory::NtfsMft;
    std::string title;
    std::string riskLevel; // Read-Only, Non-Destructive, Online Spot-Fix, Offline Lock Required
    bool requiresAdmin = true;
    std::string whyNotInWindowsGui;
    std::string description;
    std::string win32ApiOrIoctl;
    std::string cliCommandTemplate;       // {DRIVE} -> D:, {LETTER} -> D
    std::string powershellScriptTemplate;
};

struct LockingProcessInfo {
    uint32_t pid = 0;
    std::string appName;
};

struct RepairRunOutput {
    bool launched = false;
    int exitCode = 0;
    std::string commandExecuted;
    std::string outputLog;
};

class DiskRepairEngine {
public:
    static std::vector<RepairOperation> allOperations();

    static std::string formatCommand(const std::string& tmpl, const std::string& driveLetter);

    static std::string buildElevationScript(
        const std::string& driveLetter,
        const std::vector<RepairOperation>& operations);

    /**
     * Queries the real Windows Restart Manager API (RmStartSession / RmRegisterResources / RmGetList)
     * to identify exact processes holding open file handles on a locked path.
     */
    static std::vector<LockingProcessInfo> findLockingProcesses(const std::string& filePath);

    /**
     * Executes a repair operation on Windows via UAC-elevated PowerShell (ShellExecuteExW "runas")
     * or captures read-only diagnostic output directly.
     */
    static RepairRunOutput runOperationElevated(
        const RepairOperation& op,
        const std::string& driveLetter,
        bool dryRunOnly = false);
};

} // namespace disklens
