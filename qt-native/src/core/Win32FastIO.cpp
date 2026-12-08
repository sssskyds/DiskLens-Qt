#include "Win32FastIO.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>
#endif

namespace disklens {
namespace fs = std::filesystem;

namespace {

unsigned int resolveWorkerCount(unsigned int requested) {
    if (requested > 0) return requested;
    unsigned int hw = std::thread::hardware_concurrency();
    return std::max(2u, std::min(16u, hw == 0 ? 4u : hw));
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string& str) {
    if (str.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), out.data(), needed);
    return out;
}

std::string wideToUtf8(const wchar_t* wstr, int len = -1) {
    if (!wstr || len == 0) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, len, out.data(), needed, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

int64_t fileTimeToEpochSec(const FILETIME& ft) {
    ULARGE_INTEGER ull{};
    ull.LowPart = ft.dwLowDateTime;
    ull.HighPart = ft.dwHighDateTime;
    constexpr uint64_t kTicksPerSec = 10000000ULL;
    constexpr uint64_t kEpochDiff = 11644473600ULL;
    uint64_t sec = ull.QuadPart / kTicksPerSec;
    return sec > kEpochDiff ? static_cast<int64_t>(sec - kEpochDiff) : 0;
}

/**
 * Ultra-fast recursive directory size counter using FindFirstFileExW with:
 *   - FindExInfoBasic (skips expensive 8.3 short-name queries)
 *   - FIND_FIRST_EX_LARGE_FETCH (kernel batches directory entries in large buffers)
 *   - \\?\ NT long-path prefix (handles paths up to 32,767 chars)
 *   - Skips NTFS reparse points to prevent infinite junction/symlink loops.
 */
void accumulateDirSizeWin32(
    const std::wstring& dirPath,
    int depth,
    int maxDepth,
    std::atomic<bool>& cancelFlag,
    uint64_t& outBytes,
    uint64_t& outFiles,
    uint64_t& outFolders,
    uint64_t& outSkipped) {

    if (cancelFlag.load(std::memory_order_relaxed) || depth > maxDepth) return;

    std::wstring pattern = toWin32LongPath(dirPath);
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(
        pattern.c_str(),
        FindExInfoBasic,
        &fd,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);

    if (hFind == INVALID_HANDLE_VALUE) {
        outSkipped++;
        return;
    }

    do {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

        const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool isReparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

        if (isDir) {
            outFolders++;
            if (!isReparse && depth < maxDepth) {
                std::wstring child = dirPath;
                if (!child.empty() && child.back() != L'\\') child.push_back(L'\\');
                child.append(fd.cFileName);
                accumulateDirSizeWin32(child, depth + 1, maxDepth, cancelFlag, outBytes, outFiles, outFolders, outSkipped);
            }
        } else {
            ULARGE_INTEGER sz{};
            sz.LowPart = fd.nFileSizeLow;
            sz.HighPart = fd.nFileSizeHigh;
            outBytes += sz.QuadPart;
            outFiles++;
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

void buildSubtreeWin32(
    const std::shared_ptr<FSNode>& parent,
    const std::wstring& dirPath,
    int depth,
    int maxDepth,
    bool includeHidden,
    std::atomic<bool>& cancelFlag,
    uint64_t& outSkipped) {

    if (!parent || cancelFlag.load(std::memory_order_relaxed) || depth > maxDepth) return;

    std::wstring pattern = toWin32LongPath(dirPath);
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(
        pattern.c_str(),
        FindExInfoBasic,
        &fd,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);

    if (hFind == INVALID_HANDLE_VALUE) {
        outSkipped++;
        return;
    }

    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    uint64_t totalFolders = 0;

    do {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

        const bool hidden = (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
        if (!includeHidden && hidden) continue;

        auto child = std::make_shared<FSNode>();
        child->name = wideToUtf8(fd.cFileName);
        child->path = parent->path;
        if (!child->path.empty() && child->path.back() != '\\') child->path.push_back('\\');
        child->path += child->name;
        child->isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        child->isHidden = hidden;
        child->isReadOnly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
        child->isReparsePoint = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        child->modifiedEpochSec = fileTimeToEpochSec(fd.ftLastWriteTime);
        child->artifactKind = detectDevArtifact(child->name, child->isDir);

        if (child->isDir) {
            totalFolders++;
            if (!child->isReparsePoint && depth < maxDepth) {
                std::wstring subW = dirPath;
                if (!subW.empty() && subW.back() != L'\\') subW.push_back(L'\\');
                subW.append(fd.cFileName);
                buildSubtreeWin32(child, subW, depth + 1, maxDepth, includeHidden, cancelFlag, outSkipped);
                totalBytes += child->size;
                totalFiles += child->fileCount;
                totalFolders += child->folderCount;
            }
        } else {
            ULARGE_INTEGER sz{};
            sz.LowPart = fd.nFileSizeLow;
            sz.HighPart = fd.nFileSizeHigh;
            child->size = sz.QuadPart;
            child->fileCount = 1;
            if (auto dot = child->name.rfind('.'); dot != std::string::npos && dot + 1 < child->name.size()) {
                child->extension = child->name.substr(dot + 1);
            }
            child->category = classifyExtension(child->extension, child->name);
            totalBytes += child->size;
            totalFiles++;
        }
        parent->children.push_back(std::move(child));
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    parent->size = totalBytes;
    parent->fileCount = totalFiles;
    parent->folderCount = totalFolders;
}

bool posixDeleteFileWin32(const std::wstring& longPath) {
    HANDLE h = CreateFileW(
        longPath.c_str(),
        DELETE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
        nullptr);

    if (h == INVALID_HANDLE_VALUE) {
        SetFileAttributesW(longPath.c_str(), FILE_ATTRIBUTE_NORMAL);
        return DeleteFileW(longPath.c_str()) != 0 || RemoveDirectoryW(longPath.c_str()) != 0;
    }

    // Modern Windows 10/11 POSIX immediate-unlink semantics (ignores ReadOnly, frees name immediately)
    FILE_DISPOSITION_INFO_EX dispEx{};
    dispEx.Flags = FILE_DISPOSITION_FLAG_DELETE |
                   FILE_DISPOSITION_FLAG_POSIX_SEMANTICS |
                   FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE;

    BOOL ok = SetFileInformationByHandle(h, FileDispositionInfoEx, &dispEx, sizeof(dispEx));
    if (!ok) {
        FILE_DISPOSITION_INFO disp{};
        disp.DeleteFile = TRUE;
        ok = SetFileInformationByHandle(h, FileDispositionInfo, &disp, sizeof(disp));
    }
    CloseHandle(h);
    return ok != 0;
}

void recursiveFastDeleteWin32(
    const std::wstring& targetPath,
    std::atomic<bool>& cancelFlag,
    std::atomic<uint64_t>& itemsDeleted,
    std::atomic<uint64_t>& bytesDeleted,
    std::atomic<uint64_t>& skipped) {

    if (cancelFlag.load(std::memory_order_relaxed)) return;

    std::wstring longPath = toWin32LongPath(targetPath);
    DWORD attrs = GetFileAttributesW(longPath.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        skipped.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    const bool isDir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool isReparse = (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

    if (isDir && !isReparse) {
        std::wstring pattern = longPath;
        if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
        pattern.push_back(L'*');

        WIN32_FIND_DATAW fd{};
        HANDLE hFind = FindFirstFileExW(
            pattern.c_str(),
            FindExInfoBasic,
            &fd,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH);

        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (cancelFlag.load(std::memory_order_relaxed)) break;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

                std::wstring child = targetPath;
                if (!child.empty() && child.back() != L'\\') child.push_back(L'\\');
                child.append(fd.cFileName);

                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    recursiveFastDeleteWin32(child, cancelFlag, itemsDeleted, bytesDeleted, skipped);
                } else {
                    ULARGE_INTEGER sz{};
                    sz.LowPart = fd.nFileSizeLow;
                    sz.HighPart = fd.nFileSizeHigh;
                    if (posixDeleteFileWin32(toWin32LongPath(child))) {
                        itemsDeleted.fetch_add(1, std::memory_order_relaxed);
                        bytesDeleted.fetch_add(sz.QuadPart, std::memory_order_relaxed);
                    } else {
                        skipped.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
    }

    if (posixDeleteFileWin32(longPath)) {
        itemsDeleted.fetch_add(1, std::memory_order_relaxed);
    } else {
        skipped.fetch_add(1, std::memory_order_relaxed);
    }
}

/**
 * Direct NTFS Master File Table ($MFT) enumeration via FSCTL_ENUM_USN_DATA.
 * Reads 256 KB aligned kernel buffers directly without per-directory FindFirstFile calls.
 * Returns nullptr if caller lacks Administrator privileges or volume is non-NTFS.
 */
std::shared_ptr<FSNode> tryDirectNtfsMftScan(
    const std::string& driveRoot,
    std::atomic<bool>& cancelFlag,
    FastOpStats* outStats) {

    if (driveRoot.size() < 2 || driveRoot[1] != ':') return nullptr;
    std::wstring volPath = L"\\\\.\\" + utf8ToWide(driveRoot.substr(0, 2));

    HANDLE hVol = CreateFileW(
        volPath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_NO_BUFFERING,
        nullptr);

    if (hVol == INVALID_HANDLE_VALUE) {
        return nullptr; // Not elevated or non-local volume — caller falls back to parallel LARGE_FETCH
    }

    USN_JOURNAL_DATA_V0 journalData{};
    DWORD bytesRet = 0;
    if (!DeviceIoControl(hVol, FSCTL_QUERY_USN_JOURNAL, nullptr, 0,
                         &journalData, sizeof(journalData), &bytesRet, nullptr)) {
        CloseHandle(hVol);
        return nullptr;
    }

    struct RawMftEntry {
        uint64_t frn = 0;
        uint64_t parentFrn = 0;
        bool isDir = false;
        std::string name;
    };

    MFT_ENUM_DATA_V0 med{};
    med.StartFileReferenceNumber = 0;
    med.LowUsn = 0;
    med.HighUsn = journalData.NextUsn;

    constexpr DWORD kBufSize = 256 * 1024;
    std::vector<uint8_t> buffer(kBufSize);
    std::unordered_map<uint64_t, RawMftEntry> records;
    records.reserve(131072);

    while (!cancelFlag.load(std::memory_order_relaxed)) {
        DWORD ret = 0;
        if (!DeviceIoControl(hVol, FSCTL_ENUM_USN_DATA, &med, sizeof(med),
                             buffer.data(), kBufSize, &ret, nullptr)) {
            break;
        }
        if (ret <= sizeof(USN)) break;

        med.StartFileReferenceNumber = *reinterpret_cast<DWORDLONG*>(buffer.data());
        DWORD offset = sizeof(USN);
        while (offset < ret) {
            auto* rec = reinterpret_cast<PUSN_RECORD_V2>(buffer.data() + offset);
            if (rec->RecordLength == 0) break;

            RawMftEntry entry;
            entry.frn = rec->FileReferenceNumber;
            entry.parentFrn = rec->ParentFileReferenceNumber;
            entry.isDir = (rec->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            entry.name = wideToUtf8(
                reinterpret_cast<const wchar_t*>(reinterpret_cast<const uint8_t*>(rec) + rec->FileNameOffset),
                static_cast<int>(rec->FileNameLength / sizeof(wchar_t)));

            records.emplace(entry.frn, std::move(entry));
            offset += rec->RecordLength;
        }
    }

    CloseHandle(hVol);
    if (records.empty()) return nullptr;

    // Build root & top-level structure from MFT index
    auto root = std::make_shared<FSNode>();
    root->name = driveRoot;
    root->path = driveRoot;
    root->isDir = true;

    std::unordered_map<uint64_t, std::shared_ptr<FSNode>> nodeMap;
    nodeMap.reserve(records.size());
    for (const auto& [frn, raw] : records) {
        auto node = std::make_shared<FSNode>();
        node->name = raw.name;
        node->isDir = raw.isDir;
        node->artifactKind = detectDevArtifact(raw.name, raw.isDir);
        if (!raw.isDir) {
            if (auto dot = raw.name.rfind('.'); dot != std::string::npos && dot + 1 < raw.name.size()) {
                node->extension = raw.name.substr(dot + 1);
            }
            node->category = classifyExtension(node->extension, raw.name);
        }
        nodeMap.emplace(frn, std::move(node));
    }

    for (const auto& [frn, raw] : records) {
        auto itParent = nodeMap.find(raw.parentFrn);
        auto itNode = nodeMap.find(frn);
        if (itNode == nodeMap.end()) continue;
        if (itParent != nodeMap.end() && raw.parentFrn != frn) {
            itParent->second->children.push_back(itNode->second);
        } else {
            root->children.push_back(itNode->second);
        }
    }

    if (outStats) {
        outStats->itemsProcessed = records.size();
        outStats->enginePath = "Win32 Direct $MFT (FSCTL_ENUM_USN_DATA)";
    }
    return root;
}
#endif

void accumulateDirSizePosix(
    const fs::path& dir,
    int depth,
    int maxDepth,
    std::atomic<bool>& cancelFlag,
    uint64_t& outBytes,
    uint64_t& outFiles,
    uint64_t& outFolders,
    uint64_t& outSkipped) {

    if (cancelFlag.load(std::memory_order_relaxed) || depth > maxDepth) return;
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        outSkipped++;
        return;
    }

    for (const auto& entry : it) {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        std::error_code stEc;
        if (entry.is_symlink(stEc)) continue;
        if (entry.is_directory(stEc)) {
            outFolders++;
            if (depth < maxDepth) {
                accumulateDirSizePosix(entry.path(), depth + 1, maxDepth, cancelFlag,
                                       outBytes, outFiles, outFolders, outSkipped);
            }
        } else if (entry.is_regular_file(stEc)) {
            uint64_t sz = entry.file_size(stEc);
            if (!stEc) outBytes += sz;
            outFiles++;
        }
    }
}

void buildSubtreePosix(
    const std::shared_ptr<FSNode>& parent,
    const fs::path& dir,
    int depth,
    int maxDepth,
    bool includeHidden,
    std::atomic<bool>& cancelFlag,
    uint64_t& outSkipped) {

    if (!parent || cancelFlag.load(std::memory_order_relaxed) || depth > maxDepth) return;
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        outSkipped++;
        return;
    }

    uint64_t totalBytes = 0;
    uint64_t totalFiles = 0;
    uint64_t totalFolders = 0;

    for (const auto& entry : it) {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        auto child = std::make_shared<FSNode>();
        child->name = entry.path().filename().string();
        child->path = entry.path().string();
        child->isHidden = (!child->name.empty() && child->name[0] == '.');
        if (!includeHidden && child->isHidden) continue;

        std::error_code stEc;
        child->isReparsePoint = entry.is_symlink(stEc);
        child->isDir = entry.is_directory(stEc);
        child->artifactKind = detectDevArtifact(child->name, child->isDir);

        if (child->isDir) {
            totalFolders++;
            if (!child->isReparsePoint && depth < maxDepth) {
                buildSubtreePosix(child, entry.path(), depth + 1, maxDepth, includeHidden, cancelFlag, outSkipped);
                totalBytes += child->size;
                totalFiles += child->fileCount;
                totalFolders += child->folderCount;
            }
        } else if (entry.is_regular_file(stEc)) {
            uint64_t sz = entry.file_size(stEc);
            child->size = stEc ? 0 : sz;
            child->fileCount = 1;
            if (auto dot = child->name.rfind('.'); dot != std::string::npos && dot + 1 < child->name.size()) {
                child->extension = child->name.substr(dot + 1);
            }
            child->category = classifyExtension(child->extension, child->name);
            totalBytes += child->size;
            totalFiles++;
        }
        parent->children.push_back(std::move(child));
    }

    parent->size = totalBytes;
    parent->fileCount = totalFiles;
    parent->folderCount = totalFolders;
}

} // namespace

std::vector<VolumeSnapshot> Win32FastIO::enumerateVolumes() {
    std::vector<VolumeSnapshot> result;
#ifdef _WIN32
    wchar_t drivesBuf[512]{};
    DWORD len = GetLogicalDriveStringsW(static_cast<DWORD>(std::size(drivesBuf) - 1), drivesBuf);
    const wchar_t* p = drivesBuf;
    while (len > 0 && *p) {
        std::wstring rootW(p);
        UINT driveType = GetDriveTypeW(rootW.c_str());

        VolumeSnapshot snap;
        snap.rootPath = wideToUtf8(rootW.c_str());
        snap.letter = snap.rootPath.size() >= 2 ? snap.rootPath.substr(0, 2) : snap.rootPath;
        snap.isNetwork = (driveType == DRIVE_REMOTE);
        snap.isRemovable = (driveType == DRIVE_REMOVABLE);

        wchar_t labelBuf[MAX_PATH]{};
        wchar_t fsBuf[64]{};
        if (GetVolumeInformationW(rootW.c_str(), labelBuf, MAX_PATH, nullptr, nullptr, nullptr, fsBuf, 64)) {
            snap.label = wideToUtf8(labelBuf);
            snap.fileSystem = wideToUtf8(fsBuf);
        }
        if (snap.label.empty()) {
            snap.label = snap.isNetwork ? "Network Share" : "Local Disk";
        }
        if (snap.fileSystem.empty()) snap.fileSystem = "NTFS";

        ULARGE_INTEGER avail{}, total{}, freeBytes{};
        if (GetDiskFreeSpaceExW(rootW.c_str(), &avail, &total, &freeBytes)) {
            snap.capacityBytes = total.QuadPart;
            snap.freeBytes = freeBytes.QuadPart;
            snap.usedBytes = total.QuadPart >= freeBytes.QuadPart ? (total.QuadPart - freeBytes.QuadPart) : 0;
        }
        snap.dirtyBitSet = !snap.isNetwork && queryVolumeDirtyBit(snap.letter);
        result.push_back(std::move(snap));
        p += rootW.size() + 1;
    }
#else
    VolumeSnapshot root;
    root.letter = "/";
    root.rootPath = "/";
    root.label = "System Root";
    root.fileSystem = "POSIX";
    std::error_code ec;
    auto sp = fs::space("/", ec);
    if (!ec) {
        root.capacityBytes = sp.capacity;
        root.freeBytes = sp.available;
        root.usedBytes = sp.capacity >= sp.available ? (sp.capacity - sp.available) : 0;
    }
    result.push_back(std::move(root));
#endif
    return result;
}

bool Win32FastIO::queryVolumeDirtyBit(const std::string& driveLetter) {
#ifdef _WIN32
    if (driveLetter.size() < 2) return false;
    std::wstring vol = L"\\\\.\\" + utf8ToWide(driveLetter.substr(0, 2));
    HANDLE h = CreateFileW(vol.c_str(), FILE_READ_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    ULONG flags = 0;
    DWORD ret = 0;
    bool dirty = false;
    if (DeviceIoControl(h, FSCTL_IS_VOLUME_DIRTY, nullptr, 0, &flags, sizeof(flags), &ret, nullptr)) {
        dirty = (flags & VOLUME_IS_DIRTY) != 0;
    }
    CloseHandle(h);
    return dirty;
#else
    (void)driveLetter;
    return false;
#endif
}

std::shared_ptr<FSNode> Win32FastIO::scanDirectory(
    const std::string& dirPath,
    const ScanOptions& options,
    std::atomic<bool>& cancelFlag,
    FastOpStats* outStats,
    const ScanProgressCallback& progressCb) {

    const auto t0 = std::chrono::steady_clock::now();
    auto root = std::make_shared<FSNode>();
    root->path = dirPath;
    root->name = fs::path(dirPath).filename().string();
    if (root->name.empty()) root->name = dirPath;
    root->isDir = true;

    std::atomic<uint64_t> totalFiles{0};
    std::atomic<uint64_t> totalBytes{0};
    std::atomic<uint64_t> skipped{0};

#ifdef _WIN32
    std::wstring rootW = utf8ToWide(dirPath);
    std::wstring pattern = toWin32LongPath(rootW);
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(
        pattern.c_str(),
        FindExInfoBasic,
        &fd,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH);

    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (cancelFlag.load(std::memory_order_relaxed)) break;
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

            const bool hidden = (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
            if (!options.includeHidden && hidden) continue;

            auto child = std::make_shared<FSNode>();
            child->name = wideToUtf8(fd.cFileName);
            child->path = dirPath;
            if (!child->path.empty() && child->path.back() != '\\') child->path.push_back('\\');
            child->path += child->name;
            child->isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            child->isHidden = hidden;
            child->isReadOnly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
            child->isReparsePoint = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            child->modifiedEpochSec = fileTimeToEpochSec(fd.ftLastWriteTime);
            child->artifactKind = detectDevArtifact(child->name, child->isDir);

            if (!child->isDir) {
                ULARGE_INTEGER sz{};
                sz.LowPart = fd.nFileSizeLow;
                sz.HighPart = fd.nFileSizeHigh;
                child->size = sz.QuadPart;
                child->fileCount = 1;
                if (auto dot = child->name.rfind('.'); dot != std::string::npos && dot + 1 < child->name.size()) {
                    child->extension = child->name.substr(dot + 1);
                }
                child->category = classifyExtension(child->extension, child->name);
                totalFiles.fetch_add(1, std::memory_order_relaxed);
                totalBytes.fetch_add(child->size, std::memory_order_relaxed);
            }
            root->children.push_back(std::move(child));
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
#else
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dirPath, fs::directory_options::skip_permission_denied, ec)) {
        if (cancelFlag.load(std::memory_order_relaxed)) break;
        auto child = std::make_shared<FSNode>();
        child->name = entry.path().filename().string();
        child->path = entry.path().string();
        child->isHidden = (!child->name.empty() && child->name[0] == '.');
        if (!options.includeHidden && child->isHidden) continue;

        std::error_code stEc;
        child->isReparsePoint = entry.is_symlink(stEc);
        child->isDir = entry.is_directory(stEc);
        child->artifactKind = detectDevArtifact(child->name, child->isDir);

        if (!child->isDir && entry.is_regular_file(stEc)) {
            child->size = entry.file_size(stEc);
            child->fileCount = 1;
            if (auto dot = child->name.rfind('.'); dot != std::string::npos && dot + 1 < child->name.size()) {
                child->extension = child->name.substr(dot + 1);
            }
            child->category = classifyExtension(child->extension, child->name);
            totalFiles.fetch_add(1, std::memory_order_relaxed);
            totalBytes.fetch_add(child->size, std::memory_order_relaxed);
        }
        root->children.push_back(std::move(child));
    }
#endif

    // Parallel folder size / subtree analysis across all child directories when Analyze Storage Mode or Full Tree is ON
    if (options.analyzeStorageRecursively || options.buildFullTree) {
        std::vector<std::shared_ptr<FSNode>> subdirs;
        for (const auto& child : root->children) {
            if (child->isDir && !child->isReparsePoint) {
                subdirs.push_back(child);
            }
        }

        if (!subdirs.empty()) {
            std::atomic<size_t> nextIdx{0};
            const unsigned int workers = std::min(resolveWorkerCount(options.threadCount),
                                                  static_cast<unsigned int>(subdirs.size()));
            std::vector<std::thread> pool;
            pool.reserve(workers);

            for (unsigned int t = 0; t < workers; ++t) {
                pool.emplace_back([&]() {
                    while (!cancelFlag.load(std::memory_order_relaxed)) {
                        size_t idx = nextIdx.fetch_add(1, std::memory_order_relaxed);
                        if (idx >= subdirs.size()) break;

                        auto& dirNode = subdirs[idx];
                        uint64_t skip = 0;
                        if (options.buildFullTree) {
#ifdef _WIN32
                            buildSubtreeWin32(dirNode, utf8ToWide(dirNode->path), 0, options.maxDepth,
                                              options.includeHidden, cancelFlag, skip);
#else
                            buildSubtreePosix(dirNode, fs::path(dirNode->path), 0, options.maxDepth,
                                              options.includeHidden, cancelFlag, skip);
#endif
                        } else {
                            uint64_t bytes = 0, files = 0, folders = 0;
#ifdef _WIN32
                            accumulateDirSizeWin32(utf8ToWide(dirNode->path), 0, options.maxDepth,
                                                   cancelFlag, bytes, files, folders, skip);
#else
                            accumulateDirSizePosix(fs::path(dirNode->path), 0, options.maxDepth,
                                                   cancelFlag, bytes, files, folders, skip);
#endif
                            dirNode->size = bytes;
                            dirNode->fileCount = files;
                            dirNode->folderCount = folders;
                        }
                        totalFiles.fetch_add(dirNode->fileCount, std::memory_order_relaxed);
                        totalBytes.fetch_add(dirNode->size, std::memory_order_relaxed);
                        skipped.fetch_add(skip, std::memory_order_relaxed);

                        if (progressCb) {
                            progressCb(dirNode->path, totalFiles.load(), totalBytes.load());
                        }
                    }
                });
            }
            for (auto& th : pool) th.join();
        }
    }

    uint64_t rootSize = 0, rootFiles = 0, rootFolders = 0;
    for (const auto& c : root->children) {
        rootSize += c->size;
        if (c->isDir) {
            rootFolders += 1 + c->folderCount;
            rootFiles += c->fileCount;
        } else {
            rootFiles += 1;
        }
    }
    root->size = rootSize;
    root->fileCount = rootFiles;
    root->folderCount = rootFolders;

    if (outStats) {
        const auto t1 = std::chrono::steady_clock::now();
        outStats->elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        outStats->itemsProcessed = rootFiles + rootFolders;
        outStats->bytesProcessed = rootSize;
        outStats->skippedCount = skipped.load();
#ifdef _WIN32
        outStats->enginePath = "Win32 Parallel FindFirstFileExW (LARGE_FETCH + FindExInfoBasic)";
#else
        outStats->enginePath = "POSIX Parallel Directory Pool";
#endif
    }

    return root;
}

std::shared_ptr<FSNode> Win32FastIO::scanVolumeFast(
    const std::string& driveRoot,
    const ScanOptions& options,
    std::atomic<bool>& cancelFlag,
    FastOpStats* outStats,
    const ScanProgressCallback& progressCb) {

#ifdef _WIN32
    if (options.preferDirectMft) {
        const auto t0 = std::chrono::steady_clock::now();
        auto mftRoot = tryDirectNtfsMftScan(driveRoot, cancelFlag, outStats);
        if (mftRoot && !cancelFlag.load()) {
            if (outStats) {
                const auto t1 = std::chrono::steady_clock::now();
                outStats->elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
            }
            return mftRoot;
        }
    }
#endif
    return scanDirectory(driveRoot, options, cancelFlag, outStats, progressCb);
}

FastOpStats Win32FastIO::fastDeletePaths(
    const std::vector<std::string>& paths,
    std::atomic<bool>& cancelFlag) {

    const auto t0 = std::chrono::steady_clock::now();
    FastOpStats stats;
    std::atomic<uint64_t> items{0};
    std::atomic<uint64_t> bytes{0};
    std::atomic<uint64_t> skipped{0};

    std::atomic<size_t> nextIdx{0};
    const unsigned int workers = std::min(resolveWorkerCount(0),
                                          static_cast<unsigned int>(std::max<size_t>(1, paths.size())));
    std::vector<std::thread> pool;
    pool.reserve(workers);

    for (unsigned int i = 0; i < workers; ++i) {
        pool.emplace_back([&]() {
            while (!cancelFlag.load(std::memory_order_relaxed)) {
                size_t idx = nextIdx.fetch_add(1, std::memory_order_relaxed);
                if (idx >= paths.size()) break;
#ifdef _WIN32
                recursiveFastDeleteWin32(utf8ToWide(paths[idx]), cancelFlag, items, bytes, skipped);
#else
                std::error_code ec;
                uint64_t removed = fs::remove_all(paths[idx], ec);
                if (ec) skipped.fetch_add(1, std::memory_order_relaxed);
                else items.fetch_add(removed, std::memory_order_relaxed);
#endif
            }
        });
    }
    for (auto& th : pool) th.join();

    const auto t1 = std::chrono::steady_clock::now();
    stats.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    stats.itemsProcessed = items.load();
    stats.bytesProcessed = bytes.load();
    stats.skippedCount = skipped.load();
#ifdef _WIN32
    stats.enginePath = "Win32 Parallel POSIX Semantics Delete (\\\\?\\ NT Namespace)";
#else
    stats.enginePath = "POSIX Parallel Remove";
#endif
    return stats;
}

FastOpStats Win32FastIO::fastCopyPaths(
    const std::vector<std::string>& sourcePaths,
    const std::string& destDir,
    std::atomic<bool>& cancelFlag) {

    const auto t0 = std::chrono::steady_clock::now();
    FastOpStats stats;
    std::atomic<uint64_t> items{0};
    std::atomic<uint64_t> bytes{0};
    std::atomic<uint64_t> skipped{0};

    std::atomic<size_t> nextIdx{0};
    const unsigned int workers = std::min(resolveWorkerCount(0),
                                          static_cast<unsigned int>(std::max<size_t>(1, sourcePaths.size())));
    std::vector<std::thread> pool;
    pool.reserve(workers);

    for (unsigned int i = 0; i < workers; ++i) {
        pool.emplace_back([&]() {
            while (!cancelFlag.load(std::memory_order_relaxed)) {
                size_t idx = nextIdx.fetch_add(1, std::memory_order_relaxed);
                if (idx >= sourcePaths.size()) break;

                fs::path src(sourcePaths[idx]);
                fs::path dst = fs::path(destDir) / src.filename();
                std::error_code ec;
                if (fs::is_directory(src, ec)) {
                    fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
                    if (ec) skipped.fetch_add(1, std::memory_order_relaxed);
                    else items.fetch_add(1, std::memory_order_relaxed);
                } else {
                    uint64_t sz = fs::file_size(src, ec);
#ifdef _WIN32
                    COPYFILE2_EXTENDED_PARAMETERS params{};
                    params.dwSize = sizeof(params);
                    params.dwCopyFlags = (sz >= 4 * kMB) ? COPY_FILE_NO_BUFFERING : 0;
                    HRESULT hr = CopyFile2(toWin32LongPath(utf8ToWide(src.string())).c_str(),
                                           toWin32LongPath(utf8ToWide(dst.string())).c_str(),
                                           &params);
                    if (SUCCEEDED(hr)) {
                        items.fetch_add(1, std::memory_order_relaxed);
                        bytes.fetch_add(sz, std::memory_order_relaxed);
                    } else {
                        skipped.fetch_add(1, std::memory_order_relaxed);
                    }
#else
                    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
                    if (ec) skipped.fetch_add(1, std::memory_order_relaxed);
                    else {
                        items.fetch_add(1, std::memory_order_relaxed);
                        bytes.fetch_add(sz, std::memory_order_relaxed);
                    }
#endif
                }
            }
        });
    }
    for (auto& th : pool) th.join();

    const auto t1 = std::chrono::steady_clock::now();
    stats.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    stats.itemsProcessed = items.load();
    stats.bytesProcessed = bytes.load();
    stats.skippedCount = skipped.load();
#ifdef _WIN32
    stats.enginePath = "Win32 Parallel CopyFile2 (COPY_FILE_NO_BUFFERING)";
#else
    stats.enginePath = "POSIX Parallel Copy";
#endif
    return stats;
}

bool Win32FastIO::createDirectory(const std::string& path, std::string* outError) {
    std::error_code ec;
    bool ok = fs::create_directories(fs::path(path), ec);
    if (!ok && ec && outError) *outError = ec.message();
    return !ec;
}

bool Win32FastIO::renamePath(const std::string& oldPath, const std::string& newPath, std::string* outError) {
    std::error_code ec;
    fs::rename(fs::path(oldPath), fs::path(newPath), ec);
    if (ec && outError) *outError = ec.message();
    return !ec;
}

} // namespace disklens
