#ifndef VOLUMESERVICE_H
#define VOLUMESERVICE_H

#include "core/models/VolumeInfo.h"
#include <QVector>
#include <QObject>

class VolumeService : public QObject {
    Q_OBJECT
public:
    explicit VolumeService(QObject* parent = nullptr);
    ~VolumeService() = default;

    // Returns one VolumeInfo per real mounted volume. Pseudo-mounts are
    // filtered out (see the .cpp denylist: proc, sysfs, tmpfs, devtmpfs,
    // overlay and similar kernel/virtual filesystems, plus /proc, /sys
    // and /dev paths). For each volume:
    //   freeBytes = bytesAvailable(), usedBytes = clamp(total - free, 0, total).
    QVector<VolumeInfo> getMountedVolumes();

    // Returns true when the given mount point / filesystem type is a
    // pseudo-mount that getMountedVolumes() filters out. Exposed for
    // tests and for callers that enumerate mounts themselves.
    static bool isPseudoMount(const QString& rootPath, const QString& fileSystemType);
};

#endif // VOLUMESERVICE_H
