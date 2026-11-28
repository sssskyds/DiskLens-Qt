#include "core/services/VolumeService.h"

#include <QStorageInfo>
#include <QFileInfo>
#include <QDir>
#include <QSet>
#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

VolumeService::VolumeService(QObject* parent)
    : QObject(parent)
{
}

bool VolumeService::isPseudoMount(const QString& rootPath, const QString& fileSystemType) {
    // Denylist of virtual / kernel filesystems. This is a denylist, not
    // an allowlist: real filesystems (NTFS, FAT32, exFAT, ext4, APFS,
    // btrfs, xfs, ...) pass through, while mounts that are not real
    // storage are dropped. Add a type here only when it is provably not
    // user storage; "tmpfs" is included because it is RAM-backed and
    // scanning it as a disk misreports capacity.
    static const QSet<QString> pseudoTypes = {
        "proc", "sysfs", "tmpfs", "devtmpfs", "overlay", "cgroup", "cgroup2",
        "devpts", "mqueue", "shm", "fusectl", "configfs", "debugfs",
        "tracefs", "securityfs", "pstore", "autofs", "binfmt_misc",
        "hugetlbfs", "efivarfs", "squashfs"
    };
    if (pseudoTypes.contains(fileSystemType.toLower())) {
        return true;
    }
    const QString clean = QDir::cleanPath(rootPath);
    if (clean == "/proc" || clean.startsWith("/proc/") ||
        clean == "/sys" || clean.startsWith("/sys/") ||
        clean == "/dev" || clean.startsWith("/dev/")) {
        return true;
    }
    // Snap / container loop mounts are not user disks.
    if (clean.contains("/snap/") || clean.startsWith("/snap")) {
        return true;
    }
    return false;
}

QVector<VolumeInfo> VolumeService::getMountedVolumes() {
    QVector<VolumeInfo> volumes;
    const auto mounted = QStorageInfo::mountedVolumes();

    for (const auto& storage : mounted) {
        if (!storage.isValid() || !storage.isReady()) {
            continue;
        }
        if (isPseudoMount(storage.rootPath(), storage.fileSystemType())) {
            continue;
        }

        VolumeInfo vol;
        vol.path = storage.rootPath();
        vol.label = storage.displayName();
        if (vol.label.isEmpty()) {
            vol.label = storage.name();
        }
        if (vol.label.isEmpty()) {
            vol.label = "Local Disk";
        }

        vol.fileSystem = storage.fileSystemType();
        vol.totalBytes = storage.bytesTotal();
        // bytesAvailable() (not bytesFree()): space actually usable by
        // the caller, after reserved blocks and quotas.
        vol.freeBytes = storage.bytesAvailable();
        if (vol.freeBytes < 0) {
            vol.freeBytes = 0;
        }
        if (vol.freeBytes > vol.totalBytes) {
            vol.freeBytes = vol.totalBytes;
        }
        // Clamped so used can never be negative or exceed total, even
        // when the OS reports inconsistent values.
        vol.usedBytes = qBound(qint64(0), vol.totalBytes - vol.freeBytes,
                               vol.totalBytes);
        vol.isReady = storage.isReady();
        vol.isReadOnly = storage.isReadOnly();

        if (vol.totalBytes > 0) {
            vol.saturationPercent =
                (static_cast<double>(vol.usedBytes) / vol.totalBytes) * 100.0;
        } else {
            vol.saturationPercent = 0.0;
        }

        // Determine drive type.
        vol.type = "Fixed"; // Default
#ifdef Q_OS_WIN
        // GetDriveTypeW requires a root path ("C:\"); rootPath() is one.
        const std::wstring wpath = vol.path.toStdWString();
        const UINT winType = GetDriveTypeW(wpath.c_str());
        switch (winType) {
            case DRIVE_REMOVABLE:
                vol.type = "Removable";
                break;
            case DRIVE_FIXED:
                vol.type = "Fixed";
                break;
            case DRIVE_REMOTE:
                vol.type = "Network";
                break;
            case DRIVE_CDROM:
                vol.type = "CD-ROM";
                break;
            case DRIVE_RAMDISK:
                vol.type = "RAM Disk";
                break;
            default:
                vol.type = "Unknown";
                break;
        }
#else
        // Non-Windows heuristic, documented as such: there is no portable
        // "removable" flag in QStorageInfo. Removable media is normally
        // mounted under /media, /mnt, /run/media or /Volumes; the device
        // name check only covers USB/MMC devices, it cannot distinguish
        // a fixed /dev/sda from a USB /dev/sdb, so a fixed disk mounted
        // under /mnt is reported as Removable.
        const QString device = storage.device();
        if (vol.path.startsWith("/Volumes") || vol.path.startsWith("/media") ||
            vol.path.startsWith("/mnt") || vol.path.startsWith("/run/media") ||
            device.contains("usb") || device.contains("mmcblk")) {
            vol.type = "Removable";
        }
#endif
        volumes.push_back(vol);
    }

    return volumes;
}
