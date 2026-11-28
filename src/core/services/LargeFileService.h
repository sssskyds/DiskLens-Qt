#ifndef LARGEFILESERVICE_H
#define LARGEFILESERVICE_H

#include "core/models/FileSystemNode.h"
#include <QVector>
#include <QObject>
#include <memory>

struct FileInfoSummary {
    QString name;
    QString path;
    qint64 size = 0;
    QDateTime lastModified;
    QString category;
};

class LargeFileService : public QObject {
    Q_OBJECT
public:
    explicit LargeFileService(QObject* parent = nullptr);
    ~LargeFileService() = default;

    // Returns the largest files in the tree, largest first.
    // limit is clamped to 1..1000 (a limit below 1 returns one file, a
    // limit above 1000 returns at most 1000). The result is computed with
    // a bounded min-heap of at most `limit` entries, so memory stays
    // O(limit) instead of O(all files).
    QVector<FileInfoSummary> findLargeFiles(std::shared_ptr<FileSystemNode> root, int limit = 100);

private:
    // Iterative traversal (explicit stack, no recursion).
    void collectTopFiles(std::shared_ptr<FileSystemNode> root, int limit,
                         QVector<FileInfoSummary>& out);
};

#endif // LARGEFILESERVICE_H
