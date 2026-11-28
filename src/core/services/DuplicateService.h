#ifndef DUPLICATESERVICE_H
#define DUPLICATESERVICE_H

#include "core/models/FileSystemNode.h"
#include <QObject>
#include <QVector>
#include <QThread>
#include <atomic>
#include <memory>

struct DuplicateGroup {
    qint64 fileSize = 0;
    QString checksum; // Lower-case hex of the full-file SHA-256.
    QVector<QString> filePaths;
};

class DuplicateWorker : public QThread {
    Q_OBJECT
public:
    DuplicateWorker(std::shared_ptr<FileSystemNode> root, QObject* parent = nullptr);
    ~DuplicateWorker() = default;

    void cancel();
    // Resets the cancel flag. Called only by DuplicateService::startSearch(),
    // before start(); run() NEVER resets it.
    void resetCancel() { m_cancelRequested.store(false); }
    bool isCancelled() const { return m_cancelRequested.load(); }

    QVector<DuplicateGroup> getResult() const { return m_duplicates; }
    qint64 getWastedSpace() const { return m_wastedSpace; }

signals:
    void progressUpdated(const QString& currentFile, int processedCount, int totalCount);
    void searchFinished(bool success);

protected:
    void run() override;

private:
    void collectAllFiles(std::shared_ptr<FileSystemNode> node,
                         QVector<std::shared_ptr<FileSystemNode>>& fileList);
    // Full-file SHA-256, read in 64 KB chunks. No partial hash, no MD5:
    // a hash that covers only part of a file can group different files
    // as duplicates and lead the user to delete unique data.
    // Returns an empty string when the file cannot be read or is cancelled.
    QString calculateChecksum(const QString& filePath);
    // Identity of a file for hardlink dedupe: (device, inode) on Unix,
    // canonical path elsewhere. Two paths with the same identity are the
    // same data; deleting one frees nothing, so they are never grouped.
    static bool sameFileIdentity(const QString& first, const QString& second);

    std::shared_ptr<FileSystemNode> m_root;
    QVector<DuplicateGroup> m_duplicates;
    qint64 m_wastedSpace = 0;

    // std::atomic_bool cancel flag. Reset only in startSearch() before
    // start(); run() NEVER resets it, so a cancel issued between start()
    // and run() cannot be lost.
    std::atomic_bool m_cancelRequested{false};
};

class DuplicateService : public QObject {
    Q_OBJECT
public:
    explicit DuplicateService(QObject* parent = nullptr);
    ~DuplicateService();

    void startSearch(std::shared_ptr<FileSystemNode> root);
    void cancelSearch();
    bool isSearching() const { return m_worker && m_worker->isRunning(); }

    QVector<DuplicateGroup> getDuplicates() const;
    qint64 getWastedSpace() const;

signals:
    void progressReported(const QString& currentFile, int processedCount, int totalCount);
    // Emitted when the search ends. Kept from v1 for existing UI code.
    void searchCompleted(bool success);
    // Alias of searchCompleted, emitted at the same time, for callers
    // that listen for searchFinished.
    void searchFinished(bool success);

private slots:
    void onWorkerFinished();

private:
    DuplicateWorker* m_worker = nullptr;
};

#endif // DUPLICATESERVICE_H
