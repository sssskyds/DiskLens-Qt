#include "core/services/DuplicateService.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QCryptographicHash>
#include <QHash>
#include <algorithm>

#if defined(Q_OS_UNIX)
#include <sys/stat.h>
#endif

namespace {
// One chunk size for full-file hashing: 64 KB.
constexpr qint64 kHashChunkSize = 64 * 1024;
} // namespace

DuplicateWorker::DuplicateWorker(std::shared_ptr<FileSystemNode> root, QObject* parent)
    : QThread(parent), m_root(root)
{
}

void DuplicateWorker::cancel() {
    m_cancelRequested.store(true);
}

void DuplicateWorker::run() {
    // NOTE: m_cancelRequested is intentionally NOT reset here. It is
    // reset by DuplicateService::startSearch() before start().
    m_duplicates.clear();
    m_wastedSpace = 0;

    if (!m_root) {
        emit searchFinished(false);
        return;
    }
    if (isCancelled()) {
        emit searchFinished(false);
        return;
    }

    // Step 1: Collect all files (iterative; collectAllFiles below is
    // depth-limited by the scan tree itself, which ScanService caps).
    QVector<std::shared_ptr<FileSystemNode>> allFiles;
    collectAllFiles(m_root, allFiles);

    if (isCancelled()) {
        m_duplicates.clear();
        m_wastedSpace = 0;
        emit searchFinished(false);
        return;
    }

    // Step 2: Group by size. Empty (0-byte) files are included: every
    // empty file has identical content, so they are genuine duplicates
    // (with zero wasted space).
    QHash<qint64, QVector<QString>> sizeGroups;
    for (const auto& node : allFiles) {
        sizeGroups[node->getSize()].push_back(node->getPath());
    }

    QVector<qint64> candidateSizes;
    int totalCandidates = 0;
    for (auto it = sizeGroups.begin(); it != sizeGroups.end(); ++it) {
        if (it.value().size() > 1) {
            candidateSizes.push_back(it.key());
            totalCandidates += it.value().size();
        }
    }

    if (candidateSizes.isEmpty()) {
        emit searchFinished(true);
        return;
    }

    // Step 3: Hash files with identical sizes (full-file SHA-256).
    // Hardlinks / same-inode paths are removed from each size group
    // first: they share one inode, deleting one copy frees nothing.
    int processedCount = 0;

    for (qint64 size : candidateSizes) {
        if (isCancelled()) {
            break;
        }

        QVector<QString> uniquePaths;
        for (const QString& path : sizeGroups[size]) {
            bool alreadySeen = false;
            for (const QString& kept : uniquePaths) {
                if (sameFileIdentity(path, kept)) {
                    alreadySeen = true;
                    break;
                }
            }
            if (!alreadySeen) {
                uniquePaths.push_back(path);
            }
        }
        if (uniquePaths.size() < 2) {
            continue;
        }

        QHash<QString, QVector<QString>> localHashGroups;
        for (const QString& path : uniquePaths) {
            if (isCancelled()) {
                break;
            }

            ++processedCount;
            if (processedCount % 5 == 0) {
                emit progressUpdated(path, processedCount, totalCandidates);
            }

            const QString hash = calculateChecksum(path);
            if (!hash.isEmpty()) {
                localHashGroups[hash].push_back(path);
            }
            // An unreadable file yields an empty hash and is skipped
            // silently here; it is simply not reported as a duplicate
            // rather than being grouped on a missing hash.
        }

        for (auto it = localHashGroups.begin(); it != localHashGroups.end(); ++it) {
            if (it.value().size() > 1) {
                DuplicateGroup group;
                group.fileSize = size;
                group.checksum = it.key();
                group.filePaths = it.value();
                m_duplicates.push_back(group);
                m_wastedSpace += size * (it.value().size() - 1);
            }
        }
    }

    // A cancelled search publishes NO partial groups.
    if (isCancelled()) {
        m_duplicates.clear();
        m_wastedSpace = 0;
        emit searchFinished(false);
        return;
    }

    // Stable sort: size descending, then checksum, then first path, so
    // the order is deterministic run to run.
    std::stable_sort(m_duplicates.begin(), m_duplicates.end(),
                     [](const DuplicateGroup& a, const DuplicateGroup& b) {
                         if (a.fileSize != b.fileSize) {
                             return a.fileSize > b.fileSize;
                         }
                         if (a.checksum != b.checksum) {
                             return a.checksum < b.checksum;
                         }
                         const QString aFirst = a.filePaths.isEmpty() ? QString() : a.filePaths.first();
                         const QString bFirst = b.filePaths.isEmpty() ? QString() : b.filePaths.first();
                         return aFirst < bFirst;
                     });

    emit searchFinished(true);
}

void DuplicateWorker::collectAllFiles(std::shared_ptr<FileSystemNode> node,
                                      QVector<std::shared_ptr<FileSystemNode>>& fileList) {
    if (!node || isCancelled()) {
        return;
    }
    if (!node->isDirectory()) {
        fileList.push_back(node);
        return;
    }
    for (const auto& child : node->getChildren()) {
        collectAllFiles(child, fileList);
    }
}

QString DuplicateWorker::calculateChecksum(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    char buffer[kHashChunkSize];
    while (!file.atEnd()) {
        if (isCancelled()) {
            file.close();
            return QString();
        }
        const qint64 bytesRead = file.read(buffer, sizeof(buffer));
        if (bytesRead < 0) {
            // Read error: do not trust a partial hash.
            file.close();
            return QString();
        }
        if (bytesRead == 0) {
            break;
        }
        hash.addData(QByteArrayView(buffer, bytesRead));
    }

    file.close();
    return QString::fromLatin1(hash.result().toHex());
}

bool DuplicateWorker::sameFileIdentity(const QString& first, const QString& second) {
    if (QDir::cleanPath(first) == QDir::cleanPath(second)) {
        return true;
    }
    // Canonical-path dedupe catches the same file reached through
    // different spellings or a symlink (the scan tree itself never
    // contains symlinks, but the same target can appear under two
    // different directory spellings).
    const QString firstCanonical = QFileInfo(first).canonicalFilePath();
    const QString secondCanonical = QFileInfo(second).canonicalFilePath();
    if (!firstCanonical.isEmpty() && firstCanonical == secondCanonical) {
        return true;
    }
#if defined(Q_OS_UNIX)
    // Hardlink / inode dedupe: same (device, inode) means the same data
    // on disk. Deleting one hardlink frees no space, so such paths must
    // never be reported as duplicates of each other.
    struct stat firstStat;
    struct stat secondStat;
    if (::stat(first.toLocal8Bit().constData(), &firstStat) == 0 &&
        ::stat(second.toLocal8Bit().constData(), &secondStat) == 0) {
        return firstStat.st_dev == secondStat.st_dev &&
               firstStat.st_ino == secondStat.st_ino;
    }
#else
    Q_UNUSED(first);
    Q_UNUSED(second);
#endif
    return false;
}

// --- DuplicateService Implementation ---

DuplicateService::DuplicateService(QObject* parent)
    : QObject(parent)
{
}

DuplicateService::~DuplicateService() {
    cancelSearch();
}

void DuplicateService::startSearch(std::shared_ptr<FileSystemNode> root) {
    cancelSearch();
    if (m_worker && m_worker->isRunning()) {
        // A previous worker is still stopping after the bounded wait in
        // cancelSearch(); do not start a second worker over it.
        emit searchCompleted(false);
        emit searchFinished(false);
        return;
    }

    m_worker = new DuplicateWorker(root, this);
    // Reset the cancel flag BEFORE start(); run() never resets it.
    m_worker->resetCancel();
    connect(m_worker, &DuplicateWorker::progressUpdated, this, &DuplicateService::progressReported);
    connect(m_worker, &DuplicateWorker::searchFinished, this, &DuplicateService::searchCompleted);
    connect(m_worker, &DuplicateWorker::searchFinished, this, &DuplicateService::searchFinished);
    connect(m_worker, &DuplicateWorker::finished, this, &DuplicateService::onWorkerFinished);

    m_worker->start();
}

void DuplicateService::cancelSearch() {
    if (m_worker) {
        m_worker->cancel();
        // Bounded wait: never freeze the UI indefinitely.
        if (!m_worker->wait(5000)) {
            DuplicateWorker* abandoned = m_worker;
            connect(abandoned, &DuplicateWorker::finished, this,
                    [this, abandoned]() {
                        if (m_worker == abandoned) {
                            m_worker = nullptr;
                        }
                        abandoned->deleteLater();
                    });
            return;
        }
        delete m_worker;
        m_worker = nullptr;
    }
}

QVector<DuplicateGroup> DuplicateService::getDuplicates() const {
    return m_worker ? m_worker->getResult() : QVector<DuplicateGroup>();
}

qint64 DuplicateService::getWastedSpace() const {
    return m_worker ? m_worker->getWastedSpace() : 0;
}

void DuplicateService::onWorkerFinished() {
    // Thread has exited, but the worker object is kept alive until the
    // next search so the UI can still retrieve the result.
}
