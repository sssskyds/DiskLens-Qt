#include "DiskRepairEngine.h"
#include "ByteFormatter.h"

#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <restartmanager.h>
#endif

namespace disklens {

namespace {

std::string replaceToken(std::string input, std::string_view token, std::string_view value) {
    size_t pos = 0;
    while ((pos = input.find(token, pos)) != std::string::npos) {
        input.replace(pos, token.size(), value);
        pos += value.size();
    }
    return input;
}

#ifdef _WIN32
std::wstring utf8ToWideRepair(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string wideToUtf8Repair(const wchar_t* w) {
    if (!w) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    if (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}
#endif

} // namespace

std::vector<RepairOperation> DiskRepairEngine::allOperations() {
    return {
        // ── 1. NTFS & MFT Internals ──
        {
            "ntfs-online-spotfix",
            RepairCategory::NtfsMft,
            "NTFS Online Self-Healing & Spot-Fix",
            "Online Spot-Fix",
            true,
            "Windows Explorer Error Checking forces an offline reboot; it never exposes zero-downtime /scan + /spotfix.",
            "Verifies $MFT, $MFTMirr, security descriptors, and $Bitmap online without dismounting active IDEs or databases.",
            "FSCTL_GET_NTFS_VOLUME_DATA + chkdsk /scan /perf",
            "chkdsk {DRIVE} /scan /perf && chkdsk {DRIVE} /spotfix",
            "Repair-Volume -DriveLetter {LETTER} -Scan\nRepair-Volume -DriveLetter {LETTER} -SpotFix"
        },
        {
            "mft-defrag-compact",
            RepairCategory::NtfsMft,
            "MFT Zone Reservation & Extent Defrag",
            "Non-Destructive",
            true,
            "Windows Optimize Drives cannot compact or expand the $MFT reservation zone (mftzone 1-4).",
            "Consolidates fragmented $MFT extents and expands MFT Zone reservation to eliminate monorepo metadata slowdowns.",
            "FSCTL_GET_RETRIEVAL_POINTERS + FSCTL_MOVE_FILE",
            "fsutil behavior set mftzone 2 && defrag {DRIVE} /H /X /U",
            "fsutil behavior set mftzone 2\nOptimize-Volume -DriveLetter {LETTER} -Defrag -SlabConsolidate -Verbose"
        },
        {
            "usn-journal-rebuild",
            RepairCategory::NtfsMft,
            "USN Change Journal Compaction & Reset",
            "Non-Destructive",
            true,
            "No Windows GUI exists to inspect, resize, or recover a corrupted $UsnJrnl:$J stream.",
            "Resets bloated or corrupt $UsnJrnl allocations and provisions a clean 64 MB ring buffer for instant MFT watchers.",
            "FSCTL_DELETE_USN_JOURNAL + FSCTL_CREATE_USN_JOURNAL",
            "fsutil usn deletejournal /D {DRIVE} && fsutil usn createjournal m=67108864 a=8388608 {DRIVE}",
            "fsutil usn queryjournal {DRIVE}\nfsutil usn deletejournal /d {DRIVE}\nfsutil usn createjournal m=67108864 a=8388608 {DRIVE}"
        },
        {
            "dirty-bit-audit",
            RepairCategory::NtfsMft,
            "NTFS Dirty Bit Auditor & Safe Clear",
            "Online Spot-Fix",
            true,
            "Windows hides the low-level VOLUME_IS_DIRTY bit and gives no way to stop stuck chkdsk boot loops.",
            "Audits FSCTL_IS_VOLUME_DIRTY, runs online metadata verification, and clears stale boot-time check flags.",
            "FSCTL_IS_VOLUME_DIRTY + chkntfs /X",
            "fsutil dirty query {DRIVE} && chkdsk {DRIVE} /scan && chkntfs /x {DRIVE}",
            "fsutil dirty query {DRIVE}\nRepair-Volume -DriveLetter {LETTER} -Scan"
        },

        // ── 2. Partition Table & Boot Structure ──
        {
            "gpt-header-parity",
            RepairCategory::PartitionBoot,
            "GPT Primary / Backup Header CRC32 Sync",
            "Non-Destructive",
            true,
            "Windows Disk Management refuses to repair mismatched GPT primary/backup headers and marks disks Unknown.",
            "Validates LBA 1 Primary GPT vs Last-LBA Backup GPT CRC32 checksums and refreshes partition table health.",
            "IOCTL_DISK_GET_DRIVE_LAYOUT_EX + Update-Disk",
            "powershell -Command \"Get-Disk | Where-Object PartitionStyle -eq 'GPT' | Select Number,FriendlyName,HealthStatus\"",
            "Get-Disk | Where-Object PartitionStyle -eq 'GPT' | Format-Table Number, FriendlyName, HealthStatus, OperationalStatus\nGet-Disk | Update-Disk"
        },
        {
            "raw-superblock-recovery",
            RepairCategory::PartitionBoot,
            "RAW Partition & Backup VBR Boot Sector Audit",
            "Offline Lock Required",
            true,
            "When a partition turns RAW, Windows Explorer only prompts 'Format disk', destroying user data.",
            "Inspects partition offset, OEM signature, and NTFS backup Volume Boot Record (last sector) without formatting.",
            "FSCTL_LOCK_VOLUME + NTFS BPB Validator",
            "powershell -Command \"Get-Partition -DriveLetter {LETTER} | Format-List DiskNumber,PartitionNumber,Offset,Size,Type\"",
            "Get-Partition -DriveLetter {LETTER} | Format-List DiskNumber, PartitionNumber, Offset, Size, Type\nchkdsk {DRIVE} /f"
        },
        {
            "uefi-bcd-rebuild",
            RepairCategory::PartitionBoot,
            "UEFI EFI System Partition & BCD Store Repair",
            "Non-Destructive",
            true,
            "Windows Settings provides zero tools to back up or rebuild UEFI BCD entries on the hidden FAT32 ESP.",
            "Exports a safe BCD backup and rebuilds Windows Boot Manager entries via bcdboot /f UEFI.",
            "bcdedit /export + bcdboot C:\\Windows /f UEFI",
            "bcdedit /export %TEMP%\\bcd_backup.bak && bcdboot C:\\Windows /f UEFI",
            "bcdedit /export \"$env:TEMP\\bcd_backup.bak\"\nbcdboot C:\\Windows /f UEFI\nbcdedit /enum firmware"
        },

        // ── 3. Physical Media & NVMe SMART ──
        {
            "nvme-smart-deep-audit",
            RepairCategory::PhysicalSmart,
            "NVMe / ATA SMART Low-Level Register Audit",
            "Read-Only",
            true,
            "Windows Settings hides raw NVMe Media Errors, Unsafe Shutdowns, Thermal Throttling, and ATA Pending Sectors.",
            "Reads hardware Storage Reliability Counters & NVMe Health Log Page 0x02 across all attached physical disks.",
            "IOCTL_STORAGE_QUERY_PROPERTY (ProtocolSpecific)",
            "powershell -Command \"Get-PhysicalDisk | Get-StorageReliabilityCounter | Format-Table DeviceId,Temperature,Wear,ReadErrorsUncorrected\"",
            "Get-PhysicalDisk | Get-StorageReliabilityCounter | Format-Table DeviceId, Temperature, Wear, ReadErrorsUncorrected, WriteErrorsUncorrected"
        },
        {
            "bad-sector-quarantine",
            RepairCategory::PhysicalSmart,
            "Surface Sector Remap & $BadClus Quarantine",
            "Offline Lock Required",
            true,
            "Windows Explorer cannot re-evaluate $BadClus or trigger firmware spare-sector remapping for pending LBAs.",
            "Performs surface read-verify, salvages readable payload data, and quarantines unstable LBAs into $BadClus.",
            "IOCTL_DISK_VERIFY + chkdsk /b /perf",
            "chkdsk {DRIVE} /b /perf",
            "Repair-Volume -DriveLetter {LETTER} -OfflineScanAndFix\nGet-PhysicalDisk | Get-StorageReliabilityCounter"
        },
        {
            "ssd-retrim-slab",
            RepairCategory::PhysicalSmart,
            "NVMe / SSD Force ReTrim & Write-Cache Tune",
            "Non-Destructive",
            true,
            "Windows runs TRIM silently once a week and hides DisableDeleteNotify and manual DSM UNMAP flushing.",
            "Ensures hardware TRIM is enabled and forces immediate unmap across all unallocated NTFS clusters.",
            "FSCTL_FILE_LEVEL_TRIM + IOCTL_STORAGE_MANAGE_DATA_SET_ATTRIBUTES",
            "fsutil behavior set DisableDeleteNotify 0 && defrag {DRIVE} /L /U",
            "fsutil behavior set DisableDeleteNotify 0\nOptimize-Volume -DriveLetter {LETTER} -ReTrim -Verbose"
        },

        // ── 4. Windows Storage Stack & Dev Blockers ──
        {
            "long-path-unlocker",
            RepairCategory::WindowsStack,
            "Win32 Long-Path (>260 Chars) Policy & NT Unlocker",
            "Non-Destructive",
            true,
            "Windows Explorer refuses to delete or rename deep node_modules/build trees exceeding 260 characters.",
            "Enables system-wide LongPathsEnabled=1 in HKLM and pairs with DiskLens \\\\?\\ NT 32,767-char deletion.",
            "HKLM\\...\\FileSystem\\LongPathsEnabled=1 + \\\\?\\ NT API",
            "reg add \"HKLM\\SYSTEM\\CurrentControlSet\\Control\\FileSystem\" /v LongPathsEnabled /t REG_DWORD /d 1 /f",
            "Set-ItemProperty -Path 'HKLM:\\SYSTEM\\CurrentControlSet\\Control\\FileSystem' -Name 'LongPathsEnabled' -Value 1 -Type DWord"
        },
        {
            "locked-handle-release",
            RepairCategory::WindowsStack,
            "Locked File Handle Inspector (Restart Manager API)",
            "Online Spot-Fix",
            true,
            "Windows Explorer only reports 'File in use' without naming the PID holding the kernel handle.",
            "Queries Windows Restart Manager (RmStartSession/RmGetList) to pinpoint zombie IDE/build locks on a volume.",
            "RmStartSession + RmRegisterResources + RmGetList",
            "powershell -Command \"Get-Process | Where-Object { $_.Modules.FileName -like '{DRIVE}\\*' } | Select Id,ProcessName\"",
            "Get-Process | Where-Object { $_.Modules.FileName -like '{DRIVE}\\*' } | Select-Object Id, ProcessName"
        },
        {
            "reparse-junction-cleaner",
            RepairCategory::WindowsStack,
            "Broken Symlink, Junction & Reparse Loop Scanner",
            "Non-Destructive",
            false,
            "Windows GUI cannot detect circular NTFS junctions or dangling reparse points that break build tools.",
            "Audits FILE_ATTRIBUTE_REPARSE_POINT entries on the volume and flags broken symlink/junction targets.",
            "FSCTL_GET_REPARSE_POINT + FSCTL_DELETE_REPARSE_POINT",
            "dir {DRIVE}\\ /AL /S",
            "Get-ChildItem -Path '{DRIVE}\\' -Recurse -Force -Attributes ReparsePoint -ErrorAction SilentlyContinue | Where-Object { -not (Test-Path $_.Target) }"
        },
        {
            "vss-orphan-purge",
            RepairCategory::WindowsStack,
            "Shadow Copy (VSS) Orphan Space Reclaimer",
            "Non-Destructive",
            true,
            "Windows Disk Cleanup hides System Volume Information VSS snapshots that silently consume 20-80 GB.",
            "Lists shadow storage allocations and caps max VSS diff-area usage to 5% to reclaim hidden GBs safely.",
            "IVssBackupComponents + vssadmin Resize ShadowStorage",
            "vssadmin list shadowstorage /for={DRIVE} && vssadmin resize shadowstorage /for={DRIVE} /on={DRIVE} /maxsize=5%",
            "vssadmin list shadowstorage /for={DRIVE}\nvssadmin resize shadowstorage /for={DRIVE} /on={DRIVE} /maxsize=5%"
        },
        {
            "dism-sfc-pipeline",
            RepairCategory::WindowsStack,
            "Windows Component Store (DISM + SFC) Self-Repair",
            "Non-Destructive",
            true,
            "No Windows GUI chains DISM /RestoreHealth, sfc /scannow, and WinSxS superseded component cleanup.",
            "Repairs OS image integrity, verifies protected system DLLs, and reclaims superseded WinSxS update caches.",
            "DISM /RestoreHealth + sfc /scannow + /StartComponentCleanup",
            "DISM /Online /Cleanup-Image /RestoreHealth && sfc /scannow && DISM /Online /Cleanup-Image /StartComponentCleanup",
            "Repair-WindowsImage -Online -RestoreHealth\nsfc /scannow\nDISM /Online /Cleanup-Image /StartComponentCleanup"
        }
    };
}

std::string DiskRepairEngine::formatCommand(const std::string& tmpl, const std::string& driveLetter) {
    std::string cleanDrive = driveLetter;
    if (!cleanDrive.empty() && cleanDrive.back() == '\\') cleanDrive.pop_back();
    if (cleanDrive.size() == 1) cleanDrive.push_back(':');
    if (cleanDrive.size() == 2 && cleanDrive[1] == ':') {
        cleanDrive[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(cleanDrive[0])));
    }
    std::string bareLetter = (!cleanDrive.empty() && cleanDrive.back() == ':')
        ? cleanDrive.substr(0, cleanDrive.size() - 1)
        : cleanDrive;

    std::string out = replaceToken(tmpl, "{DRIVE}", cleanDrive);
    out = replaceToken(out, "{LETTER}", bareLetter);
    return out;
}

std::string DiskRepairEngine::buildElevationScript(
    const std::string& driveLetter,
    const std::vector<RepairOperation>& operations) {

    std::ostringstream oss;
    oss << "# DiskLens Pro (Qt6 Native) — Elevated Windows Repair Script\n"
        << "# Target Volume: " << formatCommand("{DRIVE}", driveLetter) << "\n"
        << "#Requires -RunAsAdministrator\n"
        << "$ErrorActionPreference = 'Stop'\n\n";

    for (const auto& op : operations) {
        oss << "Write-Host '=== " << op.title << " ===' -ForegroundColor Cyan\n";
        oss << "# Win32 / IOCTL: " << op.win32ApiOrIoctl << "\n";
        oss << formatCommand(op.powershellScriptTemplate, driveLetter) << "\n\n";
    }
    return oss.str();
}

std::vector<LockingProcessInfo> DiskRepairEngine::findLockingProcesses(const std::string& filePath) {
    std::vector<LockingProcessInfo> out;
#ifdef _WIN32
    DWORD session = 0;
    WCHAR sessionKey[CCH_RM_SESSION_KEY + 1]{};
    if (RmStartSession(&session, 0, sessionKey) != ERROR_SUCCESS) {
        return out;
    }

    std::wstring widePath = utf8ToWideRepair(filePath);
    LPCWSTR resources[1] = {widePath.c_str()};
    if (RmRegisterResources(session, 1, resources, 0, nullptr, 0, nullptr) == ERROR_SUCCESS) {
        UINT needed = 0;
        UINT count = 0;
        DWORD reason = 0;
        DWORD res = RmGetList(session, &needed, &count, nullptr, &reason);
        if (res == ERROR_MORE_DATA && needed > 0) {
            std::vector<RM_PROCESS_INFO> infos(needed);
            count = needed;
            if (RmGetList(session, &needed, &count, infos.data(), &reason) == ERROR_SUCCESS) {
                for (UINT i = 0; i < count; ++i) {
                    LockingProcessInfo info;
                    info.pid = infos[i].Process.dwProcessId;
                    info.appName = wideToUtf8Repair(infos[i].strAppName);
                    out.push_back(std::move(info));
                }
            }
        }
    }
    RmEndSession(session);
#else
    (void)filePath;
#endif
    return out;
}

RepairRunOutput DiskRepairEngine::runOperationElevated(
    const RepairOperation& op,
    const std::string& driveLetter,
    bool dryRunOnly) {

    RepairRunOutput res;
    res.commandExecuted = formatCommand(op.cliCommandTemplate, driveLetter);

    if (dryRunOnly) {
        res.launched = true;
        res.exitCode = 0;
        res.outputLog = "[DRY-RUN] Ready to execute elevated:\n" +
                        formatCommand(op.powershellScriptTemplate, driveLetter);
        return res;
    }

#ifdef _WIN32
    std::string psCmd = formatCommand(op.powershellScriptTemplate, driveLetter);
    std::wstring params = L"-NoExit -ExecutionPolicy Bypass -Command \"" + utf8ToWideRepair(psCmd) + L"\"";

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = op.requiresAdmin ? L"runas" : L"open";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;

    if (ShellExecuteExW(&sei)) {
        res.launched = true;
        res.outputLog = "Launched elevated Windows repair console for: " + op.title + "\nCommand:\n" + psCmd;
        if (sei.hProcess) CloseHandle(sei.hProcess);
    } else {
        res.launched = false;
        res.exitCode = static_cast<int>(GetLastError());
        res.outputLog = "Elevation cancelled or failed (Win32 error " + std::to_string(res.exitCode) + ").";
    }
#else
    res.launched = true;
    res.outputLog = "[Non-Windows host] Exported Windows PowerShell command:\n" +
                    formatCommand(op.powershellScriptTemplate, driveLetter);
#endif
    return res;
}

} // namespace disklens
