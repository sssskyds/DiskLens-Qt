#ifndef VOLUMEINFO_H
#define VOLUMEINFO_H

#include <QString>

// VolumeInfo: one mounted volume as reported by VolumeService.
// Invariants maintained by VolumeService::getMountedVolumes():
//   totalBytes >= 0, freeBytes in [0, totalBytes],
//   usedBytes = clamp(totalBytes - freeBytes, 0, totalBytes),
//   saturationPercent in [0, 100] (0 when totalBytes == 0).
// freeBytes is the space available to the caller (QStorageInfo::bytesAvailable),
// not the raw free space, so reserved blocks / quotas do not inflate it.
struct VolumeInfo {
    QString path;
    QString label;
    QString fileSystem;
    qint64 totalBytes = 0;
    qint64 freeBytes = 0;
    qint64 usedBytes = 0;
    double saturationPercent = 0.0;
    bool isReady = false;
    bool isReadOnly = false;
    QString type; // "Fixed", "Removable", "Network", "CD-ROM", "RAM Disk", "Unknown"
};

#endif // VOLUMEINFO_H
