#ifndef SCANSERVICE_H
#define SCANSERVICE_H

#include "core/models/FileSystemNode.h"
#include <QObject>
#include <QThread>
#include <QStringList>
#include <atomic>
#include <memory>

// ScanOptions: traversal settings for one scan. ScanService::startScan()
// fills these from SettingsManager (GUI thread) when the caller uses the
// plain startScan(path, maxDepth) overload, so the worker thread never
// touches SettingsManager. Callers that need different settings for one
// scan can pass explicit options instead; either way the worker only ever
// reads the snapshot taken before start().
struct ScanOptions {
    int maxDepth = 20;              // Clamped to 0..50; negative is rejected.
                                    // v2.2: was 4 — too shallow for a real
                                    // drive (see SettingsManager.h).
    bool includeHidden = false;     // From SettingsManager::scanIncludeHidden().
    QStringList ignoredPaths;       // From SettingsManager::ignoredPaths().
                                    // A path equal to, or under, an ignored
                                    // path is skipped (file or whole subtree).
};

class ScanWorker : public QThread {
    Q_OBJECT
public:
    ScanWorker(const QString& rootPath, const ScanOptions& options, QObject* parent = nullptr);
    ~ScanWorker() = default;

    void cancel();
    // Resets the cancel flag. Called only by ScanService::startScan(),
    // before start(); run() NEVER resets it.
    void resetCancel() { m_cancelRequested.store(false); }
    bool isCancelled() const { return m_cancelRequested.load(); }

    std::shared_ptr<FileSystemNode> getResult() const { return m_rootNode; }
    qint64 getFileCount() const { return m_fileCount.load(); }
    qint64 getFolderCount() const { return m_folderCount.load(); }
    qint64 getBytesScanned() const { return m_bytesScanned.load(); }
    // Entries skipped during the scan: symlinks, hidden (when excluded)
    // or ignored entries, non-regular files, and directories pruned by
    // maxDepth. getSkippedPaths() is capped at 1000 entries; the count
    // is exact. Note: a permission-denied directory cannot be detected
    // via QDirIterator and is not in this list (see ScanService.cpp).
    qint64 getSkippedCount() const { return m_skippedCount.load(); }
    QStringList getSkippedPaths() const;

signals:
    void progressUpdated(const QString& currentPath, qint64 filesScanned, qint64 bytesScanned);
    void scanFinished(bool success);

protected:
    void run() override;

private:
    // Iterative traversal with an explicit stack (no recursion, so a deep
    // tree cannot overflow the stack). Uses QDirIterator per directory so
    // a single huge directory is streamed, not loaded whole.
    void scanTree();
    bool isIgnored(const QString& absolutePath) const;
    void recordSkipped(const QString& absolutePath);
    QString classifyCategory(const QString& extension);

    QString m_rootPath;
    ScanOptions m_options;
    std::shared_ptr<FileSystemNode> m_rootNode;
    std::atomic<qint64> m_fileCount{0};
    std::atomic<qint64> m_folderCount{0};
    std::atomic<qint64> m_bytesScanned{0};
    std::atomic<qint64> m_skippedCount{0};
    QStringList m_skippedPaths;
    // The cancel flag is std::atomic_bool. It is set only by cancel() and
    // by startScan() before start(); run() NEVER resets it, so a cancel
    // issued between start() and run() cannot be lost.
    std::atomic_bool m_cancelRequested{false};
};

class ScanService : public QObject {
    Q_OBJECT
public:
    explicit ScanService(QObject* parent = nullptr);
    ~ScanService();

    // Starts a scan honouring SettingsManager (includeHidden, ignoredPaths)
    // and the given depth. maxDepth < 0 is rejected (scanCompleted(false),
    // no worker started); maxDepth > 50 is clamped to 50.
    void startScan(const QString& path, int maxDepth = 20);
    // Same, with caller-supplied options (maxDepth still clamped/rejected
    // the same way). The options are snapshotted before the worker starts.
    void startScan(const QString& path, const ScanOptions& options);
    void cancelScan();
    bool isScanning() const { return m_worker && m_worker->isRunning(); }

    std::shared_ptr<FileSystemNode> getScanResult() const;
    qint64 getFilesCount() const;
    qint64 getFoldersCount() const;
    qint64 getSkippedCount() const;
    QStringList getSkippedPaths() const;

signals:
    void progressReported(const QString& currentPath, qint64 filesScanned, qint64 bytesScanned);
    void scanCompleted(bool success);

private slots:
    void onWorkerFinished();

private:
    ScanWorker* m_worker = nullptr;
};

#endif // SCANSERVICE_H
