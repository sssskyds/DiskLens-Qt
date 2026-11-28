#include "core/services/SearchService.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QStack>
#include <QTextStream>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

// --- SearchWorker ---

SearchWorker::SearchWorker(const QString& rootPath, const SearchCriteria& criteria, QObject* parent)
    : QThread(parent), m_rootPath(rootPath), m_criteria(criteria)
{
}

void SearchWorker::cancel() {
    m_cancelRequested.store(true);
}

void SearchWorker::run() {
    // NOTE: m_cancelRequested is intentionally NOT reset here. It is
    // reset by SearchService::startSearch() before start().
    m_filesChecked = 0;
    m_matchesFound = 0;
    m_batch.clear();

    // --- Input validation, before any traversal ---
    if (m_rootPath.isEmpty()) {
        emit searchError("Search root path is empty.");
        emit searchFinished(0, false);
        return;
    }
    if (m_criteria.maxDepth < 0) {
        emit searchError("Search maxDepth must be >= 0.");
        emit searchFinished(0, false);
        return;
    }
    if (m_criteria.maxDepth > 50) {
        m_criteria.maxDepth = 50;
    }
    if (!QFileInfo(m_rootPath).exists()) {
        emit searchError("Search root path does not exist.");
        emit searchFinished(0, false);
        return;
    }

    // --- Compile every regular expression ONCE, then validate ---
    const QRegularExpression::PatternOptions options =
        m_criteria.caseSensitive
            ? QRegularExpression::NoPatternOption
            : QRegularExpression::CaseInsensitiveOption;
    if (m_criteria.regex && !m_criteria.nameText.isEmpty()) {
        m_nameRegex = QRegularExpression(m_criteria.nameText, options);
        if (!m_nameRegex.isValid()) {
            emit searchError(QString("Invalid name regex: %1").arg(m_nameRegex.errorString()));
            emit searchFinished(0, false);
            return;
        }
    }
    if (m_criteria.regex && !m_criteria.containsText.isEmpty()) {
        m_contentRegex = QRegularExpression(m_criteria.containsText, options);
        if (!m_contentRegex.isValid()) {
            emit searchError(QString("Invalid content regex: %1").arg(m_contentRegex.errorString()));
            emit searchFinished(0, false);
            return;
        }
    }
    if (!m_criteria.globPattern.isEmpty()) {
        m_globRegex = QRegularExpression(
            QRegularExpression::wildcardToRegularExpression(m_criteria.globPattern), options);
        if (!m_globRegex.isValid()) {
            emit searchError(QString("Invalid glob pattern: %1").arg(m_criteria.globPattern));
            emit searchFinished(0, false);
            return;
        }
    }
    for (const QString& pattern : m_criteria.excludePatterns) {
        QRegularExpression rx(
            QRegularExpression::wildcardToRegularExpression(pattern), options);
        if (!rx.isValid()) {
            emit searchError(QString("Invalid exclude pattern: %1").arg(pattern));
            emit searchFinished(0, false);
            return;
        }
        m_excludeRegexes.push_back(rx);
    }
    // Normalise extensions once: lower-case, leading dot stripped.
    for (const QString& ext : m_criteria.extensions) {
        QString normalised = ext.toLower();
        if (normalised.startsWith('.')) {
            normalised = normalised.mid(1);
        }
        if (!normalised.isEmpty()) {
            m_extensionSet.insert(normalised);
        }
    }

    searchTree();

    // On cancel, the partial batch is dropped, not published: a
    // cancelled search must not present incomplete results as final.
    if (isCancelled()) {
        m_batch.clear();
        emit searchFinished(m_matchesFound, true);
        return;
    }

    if (!m_batch.isEmpty()) {
        emit resultsBatch(m_batch);
        m_batch.clear();
    }
    emit searchFinished(m_matchesFound, false);
}

void SearchWorker::searchTree() {
    struct Frame {
        QString path;
        int depth;
    };

    QStack<Frame> stack;
    stack.push({m_rootPath, 0});

    while (!stack.isEmpty()) {
        if (isCancelled()) {
            return;
        }
        const Frame frame = stack.pop();
        if (frame.depth > m_criteria.maxDepth) {
            continue;
        }

        QDirIterator it(frame.path,
                        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System,
                        QDirIterator::NoIteratorFlags);
        while (it.hasNext()) {
            if (isCancelled()) {
                return;
            }
            it.next();
            const QFileInfo fi = it.fileInfo();
            const QString absolutePath = fi.absoluteFilePath();

            // Exclude patterns are matched against the full path (so
            // "*/node_modules/*" works), not just the file name.
            bool excluded = false;
            for (const QRegularExpression& rx : m_excludeRegexes) {
                if (rx.match(absolutePath).hasMatch()) {
                    excluded = true;
                    break;
                }
            }
            if (excluded) {
                continue;
            }

            // Directory symlinks are not followed by default. A symlink
            // to an ancestor would otherwise loop forever; a symlink to
            // "/" would search the whole disk.
            if (fi.isDir()) {
                if (fi.isSymLink() && !m_criteria.followSymlinks) {
                    continue;
                }
                if (frame.depth < m_criteria.maxDepth) {
                    stack.push({absolutePath, frame.depth + 1});
                }
                continue;
            }

            // Only regular files are searched. Symlinked files are still
            // matched by name when followSymlinks is false (the link
            // itself is the entry); content search opens the target, so
            // a dangling link simply fails to open and does not match.
            if (!fi.isFile()) {
                continue;
            }
            if (!m_criteria.includeHidden && fi.isHidden()) {
                continue;
            }

            ++m_filesChecked;
            const QString category = classifyCategory(fi.suffix().toLower());

            if (matchesCriteria(fi, category)) {
                auto node = std::make_shared<FileSystemNode>(
                    fi.fileName(), absolutePath, false);
                node->setSize(fi.size());
                node->setLastModified(fi.lastModified());
                node->setExtension(fi.suffix().toLower());
                node->setCategory(category);

                ++m_matchesFound;
                m_batch.append(node);

                if (m_batch.size() >= BATCH_SIZE) {
                    emit resultsBatch(m_batch);
                    m_batch.clear();
                }
            }

            if (m_filesChecked % 500 == 0) {
                emit progressUpdated(m_filesChecked, m_matchesFound,
                                     fi.absolutePath());
            }
        }
    }
}

bool SearchWorker::matchesCriteria(const QFileInfo& fi, const QString& category) {
    // Cheapest-first filter evaluation order:

    // 1. Name text filter (regex compiled once in run()).
    if (!m_criteria.nameText.isEmpty()) {
        if (m_criteria.regex) {
            if (!m_nameRegex.match(fi.fileName()).hasMatch()) {
                return false;
            }
        } else {
            const Qt::CaseSensitivity cs = m_criteria.caseSensitive
                ? Qt::CaseSensitive : Qt::CaseInsensitive;
            if (!fi.fileName().contains(m_criteria.nameText, cs)) {
                return false;
            }
        }
    }

    // 2. Glob pattern (compiled once in run()).
    if (!m_criteria.globPattern.isEmpty()) {
        if (!m_globRegex.match(fi.fileName()).hasMatch()) {
            return false;
        }
    }

    // 3. Extension filter (normalised set built once in run()).
    if (!m_extensionSet.isEmpty()) {
        if (!m_extensionSet.contains(fi.suffix().toLower())) {
            return false;
        }
    }

    // 4. Size filter. Compared in quint64 so a large size can never wrap
    // through a qint64 cast.
    const quint64 fileSize = static_cast<quint64>(fi.size());
    if (m_criteria.minSize.has_value() && fileSize < m_criteria.minSize.value()) {
        return false;
    }
    if (m_criteria.maxSize.has_value() && fileSize > m_criteria.maxSize.value()) {
        return false;
    }

    // 5. Date filters. When a created-date filter is set but the
    // filesystem reports no birth time, the file does NOT pass: passing
    // it would silently include files that may predate the filter.
    if (m_criteria.modifiedAfter.has_value() &&
        fi.lastModified() < m_criteria.modifiedAfter.value()) {
        return false;
    }
    if (m_criteria.modifiedBefore.has_value() &&
        fi.lastModified() > m_criteria.modifiedBefore.value()) {
        return false;
    }
    if (m_criteria.createdAfter.has_value()) {
        if (!fi.birthTime().isValid() ||
            fi.birthTime() < m_criteria.createdAfter.value()) {
            return false;
        }
    }
    if (m_criteria.createdBefore.has_value()) {
        if (!fi.birthTime().isValid() ||
            fi.birthTime() > m_criteria.createdBefore.value()) {
            return false;
        }
    }

    // 6. Category filter.
    if (!m_criteria.categories.isEmpty()) {
        if (!m_criteria.categories.contains(category, Qt::CaseInsensitive)) {
            return false;
        }
    }

    // 7. Content search (most expensive -- last).
    if (!m_criteria.containsText.isEmpty()) {
        if (!matchesContent(fi.absoluteFilePath())) {
            return false;
        }
    }

    return true;
}

bool SearchWorker::matchesContent(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    // Binary detection: a NUL byte in the first 8 KB means binary; text
    // search does not apply. The 10 MB cap counts BYTES read, and the
    // cancel flag is checked between lines so a long file cannot block
    // cancellation.
    const qint64 maxContentBytes = 10 * 1024 * 1024;
    const qint64 probeSize = 8 * 1024;
    QByteArray probe = file.peek(probeSize);
    if (probe.contains('\0')) {
        file.close();
        return false;
    }

    QTextStream stream(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
    qint64 bytesRead = 0;
    while (!stream.atEnd() && bytesRead < maxContentBytes) {
        if (isCancelled()) {
            file.close();
            return false;
        }
        const QString line = stream.readLine();
        bytesRead += line.toUtf8().size() + 1;
        if (m_criteria.regex) {
            if (m_contentRegex.match(line).hasMatch()) {
                file.close();
                return true;
            }
        } else {
            const Qt::CaseSensitivity cs = m_criteria.caseSensitive
                ? Qt::CaseSensitive : Qt::CaseInsensitive;
            if (line.contains(m_criteria.containsText, cs)) {
                file.close();
                return true;
            }
        }
    }
    file.close();
    return false;
}

QString SearchWorker::classifyCategory(const QString& ext) {
    static const QStringList images = {"jpg", "jpeg", "png", "gif", "bmp", "svg", "ico", "tiff", "tif", "webp", "heic", "avif", "raw", "cr2", "nef"};
    static const QStringList videos = {"mp4", "avi", "mkv", "mov", "wmv", "flv", "webm", "m4v", "mpg", "mpeg"};
    static const QStringList audio  = {"mp3", "wav", "flac", "aac", "ogg", "wma", "m4a", "opus", "aiff"};
    static const QStringList docs   = {"pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "rtf", "odt", "ods", "csv", "epub"};
    static const QStringList code   = {"cpp", "c", "h", "hpp", "py", "js", "ts", "java", "cs", "go", "rs", "rb", "php", "html", "css", "sql", "sh", "bat"};
    static const QStringList archives = {"zip", "rar", "7z", "tar", "gz", "bz2", "xz", "iso", "dmg"};
    static const QStringList exes   = {"exe", "msi", "dll", "so", "dylib", "app", "deb", "rpm", "apk"};
    static const QStringList fonts  = {"ttf", "otf", "woff", "woff2", "eot"};
    static const QStringList data   = {"json", "xml", "yaml", "yml", "toml", "ini", "cfg", "conf", "db", "sqlite"};

    if (images.contains(ext)) return "Images";
    if (videos.contains(ext)) return "Videos";
    if (audio.contains(ext))  return "Audio";
    if (docs.contains(ext))   return "Documents";
    if (code.contains(ext))   return "Code";
    if (archives.contains(ext)) return "Archives";
    if (exes.contains(ext))   return "Executables";
    if (fonts.contains(ext))  return "Fonts";
    if (data.contains(ext))   return "Data";
    return "Other";
}

// --- SearchService ---

SearchService::SearchService(QObject* parent) : QObject(parent) {}

SearchService::~SearchService() {
    cancelSearch();
}

void SearchService::startSearch(const QString& rootPath, const SearchCriteria& criteria) {
    cancelSearch();
    if (m_worker && m_worker->isRunning()) {
        // A previous worker is still stopping after the bounded wait in
        // cancelSearch(); do not start a second worker over it.
        emit searchError("A previous search is still stopping.");
        emit searchFinished(0, false);
        return;
    }

    m_worker = new SearchWorker(rootPath, criteria, this);
    // Reset the cancel flag BEFORE start(); run() never resets it.
    m_worker->resetCancel();
    connect(m_worker, &SearchWorker::resultsBatch, this, &SearchService::resultsBatch);
    connect(m_worker, &SearchWorker::progressUpdated, this, &SearchService::progressUpdated);
    connect(m_worker, &SearchWorker::searchFinished, this, &SearchService::searchFinished);
    connect(m_worker, &SearchWorker::searchError, this, &SearchService::searchError);
    connect(m_worker, &SearchWorker::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &SearchWorker::finished, this, [this]() { m_worker = nullptr; });
    m_worker->start();
}

void SearchService::cancelSearch() {
    if (m_worker && m_worker->isRunning()) {
        m_worker->cancel();
        // Bounded wait: never freeze the UI indefinitely. If the worker
        // does not stop in time, the finished() handler above deletes it
        // and clears m_worker; a new search refuses to start until then.
        m_worker->wait(5000);
    }
}

bool SearchService::isSearching() const {
    return m_worker && m_worker->isRunning();
}
