#include "core/services/ScanService.h"
#include "app/SettingsManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QStack>

// --- ScanWorker Implementation ---

ScanWorker::ScanWorker(const QString& rootPath, const ScanOptions& options, QObject* parent)
    : QThread(parent)
    , m_rootPath(rootPath)
    , m_options(options)
{
    // Clamp here as well as in ScanService so a directly-constructed
    // worker can never run with an unbounded depth.
    if (m_options.maxDepth > 50) {
        m_options.maxDepth = 50;
    }
}

void ScanWorker::cancel() {
    m_cancelRequested.store(true);
}

QStringList ScanWorker::getSkippedPaths() const {
    return m_skippedPaths;
}

void ScanWorker::run() {
    // NOTE: m_cancelRequested is intentionally NOT reset here. It is reset
    // by ScanService::startScan() before start(), so a cancel issued
    // between start() and run() is honoured instead of being lost.
    m_fileCount.store(0);
    m_folderCount.store(0);
    m_bytesScanned.store(0);
    m_skippedCount.store(0);
    m_skippedPaths.clear();

    const QFileInfo rootInfo(m_rootPath);
    if (m_rootPath.isEmpty() || !rootInfo.exists()) {
        emit scanFinished(false);
        return;
    }

    if (isCancelled()) {
        emit scanFinished(false);
        return;
    }

    const bool rootIsFile = rootInfo.isFile() && !rootInfo.isSymLink();
    m_rootNode = std::make_shared<FileSystemNode>(
        rootInfo.fileName().isEmpty() ? m_rootPath : rootInfo.fileName(),
        m_rootPath, !rootIsFile);
    m_rootNode->setLastModified(rootInfo.lastModified());

    if (rootIsFile) {
        // A single-file root is a valid one-file scan, not an empty
        // directory scan: count the file and finish successfully.
        m_rootNode->setSize(rootInfo.size());
        m_rootNode->setCategory(classifyCategory(m_rootNode->getExtension()));
        m_fileCount.store(1);
        m_bytesScanned.store(rootInfo.size());
        emit progressUpdated(m_rootPath, 1, rootInfo.size());
        emit scanFinished(true);
        return;
    }
    if (!rootInfo.isDir()) {
        // Root exists but is neither a regular file nor a directory
        // (symlink, FIFO, socket, device): report it as skipped, fail.
        recordSkipped(m_rootPath);
        emit scanFinished(false);
        return;
    }

    scanTree();

    emit progressUpdated(m_rootPath, m_fileCount.load(), m_bytesScanned.load());
    emit scanFinished(!isCancelled());
}

void ScanWorker::scanTree() {
    struct Frame {
        QString path;
        std::shared_ptr<FileSystemNode> node;
        int depth;
    };

    QStack<Frame> stack;
    stack.push({m_rootPath, m_rootNode, 0});

    while (!stack.isEmpty()) {
        if (isCancelled()) {
            return;
        }
        const Frame frame = stack.pop();

        // QDirIterator streams one directory at a time (no entryInfoList
        // whole-directory load) and applies no sort order: sorting by size
        // during a scan is wasted O(n log n) per directory.
        QDirIterator it(frame.path,
                        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System,
                        QDirIterator::NoIteratorFlags);
        while (it.hasNext()) {
            if (isCancelled()) {
                return;
            }
            it.next();
            const QFileInfo entry = it.fileInfo();
            const QString fullPath = entry.absoluteFilePath();

            if (isIgnored(fullPath)) {
                recordSkipped(fullPath);
                continue;
            }

            // Symlinks are never followed: a symlinked directory is not
            // descended into and a symlinked file is not counted, so a
            // link to "/" or to an ancestor cannot loop or inflate sizes.
            if (entry.isSymLink()) {
                recordSkipped(fullPath);
                continue;
            }

            if (!m_options.includeHidden && entry.isHidden()) {
                recordSkipped(fullPath);
                continue;
            }

            if (entry.isDir()) {
                auto childNode = std::make_shared<FileSystemNode>(
                    entry.fileName(), fullPath, true);
                childNode->setLastModified(entry.lastModified());
                frame.node->addChild(childNode);
                m_folderCount.fetch_add(1);

                if (m_folderCount.load() % 50 == 0) {
                    emit progressUpdated(fullPath, m_fileCount.load(),
                                         m_bytesScanned.load());
                }

                if (frame.depth < m_options.maxDepth) {
                    stack.push({fullPath, childNode, frame.depth + 1});
                } else {
                    // Beyond maxDepth the directory is kept as a size-0
                    // child (visible in the tree) but not descended into.
                    // Mark it AND its ancestors partially scanned: its
                    // size is unknown (not 0) and every ancestor total
                    // is a lower bound, not the real size. The UI shows
                    // this as "not scanned" / "≥ X" instead of a bare
                    // number, and the scan summary reports it as partial.
                    recordSkipped(fullPath);
                    childNode->setPartiallyScanned(true);
                    for (auto ancestor = childNode->getParent(); ancestor;
                         ancestor = ancestor->getParent()) {
                        ancestor->setPartiallyScanned(true);
                    }
                }
                continue;
            }

            // Only regular files are counted as files. FIFOs, sockets and
            // devices are skipped, never counted and never sized.
            if (!entry.isFile()) {
                recordSkipped(fullPath);
                continue;
            }

            const qint64 size = entry.size();
            auto childNode = std::make_shared<FileSystemNode>(
                entry.fileName(), fullPath, false);
            childNode->setSize(size);
            childNode->setLastModified(entry.lastModified());
            childNode->setCategory(classifyCategory(childNode->getExtension()));
            frame.node->addChild(childNode);
            frame.node->addSize(size);
            m_fileCount.fetch_add(1);
            m_bytesScanned.fetch_add(size);

            if (m_fileCount.load() % 500 == 0) {
                emit progressUpdated(fullPath, m_fileCount.load(),
                                     m_bytesScanned.load());
            }
        }

        // Limitation: QDirIterator reports no error when a directory
        // cannot be opened (permission denied, I/O error), so such a
        // directory is indistinguishable from an empty one here and is
        // not added to the skipped list. The skipped list therefore
        // covers symlinks, hidden/ignored entries, non-regular files and
        // depth-pruned directories; a permission-denied directory still
        // contributes no files and no size, which callers should treat
        // as "not scanned" rather than "empty".
    }
}

bool ScanWorker::isIgnored(const QString& absolutePath) const {
    const QString clean = QDir::cleanPath(absolutePath);
    for (const QString& ignored : m_options.ignoredPaths) {
        const QString ignoredClean = QDir::cleanPath(ignored);
        if (ignoredClean.isEmpty()) {
            continue;
        }
        if (clean == ignoredClean || clean.startsWith(ignoredClean + '/')) {
            return true;
        }
    }
    return false;
}

void ScanWorker::recordSkipped(const QString& absolutePath) {
    m_skippedCount.fetch_add(1);
    // Keep the stored list bounded: the count is exact, the list holds
    // the first 1000 skipped paths for display/diagnostics.
    if (m_skippedPaths.size() < 1000) {
        m_skippedPaths.push_back(absolutePath);
    }
}

QString ScanWorker::classifyCategory(const QString& extension) {
    if (extension.isEmpty()) {
        return "Other";
    }

    static const QHash<QString, QString> categories = {
        {".jpg", "Images"}, {".jpeg", "Images"}, {".png", "Images"}, {".gif", "Images"},
        {".bmp", "Images"}, {".svg", "Images"}, {".webp", "Images"}, {".ico", "Images"},
        {".heic", "Images"}, {".avif", "Images"}, {".tif", "Images"}, {".tiff", "Images"},
        {".mp4", "Videos"}, {".avi", "Videos"}, {".mkv", "Videos"}, {".mov", "Videos"},
        {".wmv", "Videos"}, {".flv", "Videos"}, {".webm", "Videos"},
        {".mp3", "Audio"}, {".wav", "Audio"}, {".flac", "Audio"}, {".aac", "Audio"},
        {".ogg", "Audio"}, {".wma", "Audio"}, {".m4a", "Audio"}, {".opus", "Audio"},
        {".pdf", "Documents"}, {".doc", "Documents"}, {".docx", "Documents"},
        {".xls", "Documents"}, {".xlsx", "Documents"}, {".ppt", "Documents"},
        {".pptx", "Documents"}, {".txt", "Documents"}, {".rtf", "Documents"},
        {".epub", "Documents"},
        {".js", "Code"}, {".ts", "Code"}, {".py", "Code"}, {".java", "Code"},
        {".c", "Code"}, {".cpp", "Code"}, {".h", "Code"}, {".hpp", "Code"},
        {".css", "Code"}, {".html", "Code"}, {".json", "Code"}, {".md", "Code"},
        {".qss", "Code"}, {".cmake", "Code"}, {".go", "Code"}, {".rs", "Code"},
        {".zip", "Archives"}, {".rar", "Archives"}, {".7z", "Archives"},
        {".tar", "Archives"}, {".gz", "Archives"}, {".iso", "Archives"},
        {".exe", "Executables"}, {".msi", "Executables"}, {".dll", "Executables"},
        {".sys", "Executables"},
        {".ttf", "Fonts"}, {".otf", "Fonts"}, {".woff", "Fonts"}, {".woff2", "Fonts"},
        {".db", "Data"}, {".sqlite", "Data"}, {".parquet", "Data"}, {".csv", "Data"}
    };

    return categories.value(extension.toLower(), "Other");
}

// --- ScanService Implementation ---

ScanService::ScanService(QObject* parent)
    : QObject(parent)
{
}

ScanService::~ScanService() {
    cancelScan();
}

void ScanService::startScan(const QString& path, int maxDepth) {
    if (maxDepth < 0) {
        emit scanCompleted(false);
        return;
    }
    ScanOptions options;
    options.maxDepth = (maxDepth > 50) ? 50 : maxDepth;
    // Snapshot settings on the GUI thread; the worker never reads
    // SettingsManager itself.
    options.includeHidden = SettingsManager::instance().scanIncludeHidden();
    options.ignoredPaths = SettingsManager::instance().ignoredPaths();
    startScan(path, options);
}

void ScanService::startScan(const QString& path, const ScanOptions& options) {
    if (options.maxDepth < 0) {
        emit scanCompleted(false);
        return;
    }
    if (path.isEmpty()) {
        emit scanCompleted(false);
        return;
    }
    cancelScan();
    if (m_worker && m_worker->isRunning()) {
        // A previous worker is still stopping after the bounded wait in
        // cancelScan(); do not start a second worker over it.
        emit scanCompleted(false);
        return;
    }

    ScanOptions clamped = options;
    if (clamped.maxDepth > 50) {
        clamped.maxDepth = 50;
    }

    m_worker = new ScanWorker(path, clamped, this);
    // Reset the cancel flag BEFORE start(); run() never resets it, so a
    // cancel issued between start() and run() cannot be lost.
    m_worker->resetCancel();
    connect(m_worker, &ScanWorker::progressUpdated, this, &ScanService::progressReported);
    connect(m_worker, &ScanWorker::scanFinished, this, &ScanService::scanCompleted);
    connect(m_worker, &ScanWorker::finished, this, &ScanService::onWorkerFinished);

    m_worker->start();
}

void ScanService::cancelScan() {
    if (m_worker) {
        m_worker->cancel();
        // Bounded wait: never freeze the UI indefinitely on a hung share.
        // If the worker does not stop in time it is abandoned (its
        // finished() handler deletes it) instead of being deleted while
        // running; a new scan cannot start until it has finished.
        if (!m_worker->wait(5000)) {
            // Abandon the still-running worker instead of deleting it
            // while running: it deletes itself when it finally finishes,
            // and m_worker is cleared then so no dangling pointer remains.
            ScanWorker* abandoned = m_worker;
            connect(abandoned, &ScanWorker::finished, this,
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

std::shared_ptr<FileSystemNode> ScanService::getScanResult() const {
    return m_worker ? m_worker->getResult() : nullptr;
}

qint64 ScanService::getFilesCount() const {
    return m_worker ? m_worker->getFileCount() : 0;
}

qint64 ScanService::getFoldersCount() const {
    return m_worker ? m_worker->getFolderCount() : 0;
}

qint64 ScanService::getSkippedCount() const {
    return m_worker ? m_worker->getSkippedCount() : 0;
}

QStringList ScanService::getSkippedPaths() const {
    return m_worker ? m_worker->getSkippedPaths() : QStringList();
}

void ScanService::onWorkerFinished() {
    // Thread has exited, but the worker object is kept alive until the
    // next scan so the UI can still retrieve the result and counts.
}
