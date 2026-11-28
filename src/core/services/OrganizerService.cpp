// DiskLens-Qt v2 — OrganizerService implementation.
// See OrganizerService.h for the safety contract and API changes vs. v1.
#include "core/services/OrganizerService.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QDirIterator>
#include <QRegularExpression>
#include <QSet>

OrganizerService::OrganizerService(QObject* parent) : QObject(parent) {}

QString OrganizerService::ruleToString(OrganizerRule rule) {
    switch (rule) {
        case OrganizerRule::ByExtensionCategory: return "By File Type Category";
        case OrganizerRule::ByYearMonth:         return "By Year/Month (Modified Date)";
        case OrganizerRule::BySizeTier:          return "By Size Tier";
        case OrganizerRule::ByFirstLetter:       return "By First Letter";
        case OrganizerRule::ByCustomGlob:        return "By Custom Pattern";
    }
    return "Unknown";
}

QStringList OrganizerService::availableRules() {
    return {
        ruleToString(OrganizerRule::ByExtensionCategory),
        ruleToString(OrganizerRule::ByYearMonth),
        ruleToString(OrganizerRule::BySizeTier),
        ruleToString(OrganizerRule::ByFirstLetter),
        ruleToString(OrganizerRule::ByCustomGlob)
    };
}

bool OrganizerService::isSafeTargetFolder(const QString& folder) {
    if (folder.isEmpty()) return false;
    if (folder.contains(QChar('\0'))) return false;
    // Absolute paths, drive letters and UNC roots are never a relative
    // target folder.
    if (QDir::isAbsolutePath(folder)) return false;
    if (folder.startsWith("\\\\")) return false;
    if (folder.length() >= 2 && folder[1] == QChar(':')) return false;
    const QString cleaned = QDir::cleanPath(folder);
    if (cleaned.isEmpty() || cleaned == "." || cleaned == "..") return false;
    if (cleaned.startsWith("../") || cleaned.endsWith("/..")) return false;
    for (const QString& segment : cleaned.split('/')) {
        if (segment.isEmpty() || segment == "." || segment == "..") return false;
    }
    return true;
}

bool OrganizerService::isPathUnder(const QString& parent, const QString& child) {
    const QString cleanParent = QDir::cleanPath(parent);
    QString cleanChild = QDir::cleanPath(child);
#ifdef Q_OS_WIN
    const QString p = cleanParent.toLower();
    const QString c = cleanChild.toLower();
#else
    const QString& p = cleanParent;
    const QString& c = cleanChild;
#endif
    if (c == p) return true;
    if (!p.endsWith('/')) return c.startsWith(p + '/');
    return c.startsWith(p);
}

QString OrganizerService::safeDestinationPath(const QString& sourceDir,
                                              const QString& targetFolder,
                                              const QString& fileName) {
    if (fileName.isEmpty() || fileName.contains('/')
        || fileName.contains('\\') || fileName == "." || fileName == "..")
        return QString();
    if (!isSafeTargetFolder(targetFolder)) return QString();
    const QString canonicalSource = QFileInfo(sourceDir).canonicalFilePath();
    if (canonicalSource.isEmpty()) return QString();
    const QString dest = QDir::cleanPath(canonicalSource + '/'
                                         + QDir::cleanPath(targetFolder)
                                         + '/' + fileName);
    if (!isPathUnder(canonicalSource, dest)) return QString();
    return dest;
}

QVector<OrganizeAction> OrganizerService::preview(const QString& sourceDir,
                                                    OrganizerRule rule,
                                                    bool recursive,
                                                    const QString& customGlob,
                                                    const QString& customFolder) {
    m_lastError.clear();
    QVector<OrganizeAction> actions;

    const QString canonicalSource = QFileInfo(sourceDir).canonicalFilePath();
    if (canonicalSource.isEmpty()) {
        m_lastError = QString("Source directory does not exist: %1").arg(sourceDir);
        emit error(m_lastError);
        return actions;
    }
    if (rule == OrganizerRule::ByCustomGlob && !customFolder.isEmpty()
        && !isSafeTargetFolder(customFolder)) {
        m_lastError = QString("Target folder escapes the source folder and was rejected: %1")
                          .arg(customFolder);
        emit error(m_lastError);
        return actions;
    }

    QDir::Filters filters = QDir::Files | QDir::NoDotAndDotDot;
    QDirIterator::IteratorFlags itFlags = recursive
        ? QDirIterator::Subdirectories
        : QDirIterator::NoIteratorFlags;

    QSet<QString> seenDestinations;
    QDirIterator it(canonicalSource, filters, itFlags);
    while (it.hasNext()) {
        if (m_cancelRequested.load()) break;
        it.next();
        QFileInfo fi = it.fileInfo();
        // Never organise a symlink itself by following it; a symlinked
        // file is moved as a link by QFile::rename, which is safe, but a
        // symlinked directory is not enumerated by QDir::Files here.
        QString targetFolder;

        switch (rule) {
            case OrganizerRule::ByExtensionCategory:
                targetFolder = classifyByExtension(fi.suffix().toLower());
                break;
            case OrganizerRule::ByYearMonth:
                targetFolder = classifyByYearMonth(fi.lastModified());
                break;
            case OrganizerRule::BySizeTier:
                targetFolder = classifyBySizeTier(fi.size());
                break;
            case OrganizerRule::ByFirstLetter:
                targetFolder = classifyByFirstLetter(fi.fileName());
                break;
            case OrganizerRule::ByCustomGlob: {
                if (!customGlob.isEmpty()) {
                    QRegularExpression rx(QRegularExpression::wildcardToRegularExpression(customGlob),
                                          QRegularExpression::CaseInsensitiveOption);
                    if (rx.match(fi.fileName()).hasMatch()) {
                        targetFolder = customFolder.isEmpty() ? "Matched" : customFolder;
                    } else {
                        continue; // Skip non-matching files
                    }
                } else {
                    targetFolder = "Matched";
                }
                break;
            }
        }

        if (targetFolder.isEmpty()) continue;

        const QString destPath = safeDestinationPath(canonicalSource, targetFolder, fi.fileName());
        if (destPath.isEmpty()) {
            // Generated folders are safe by construction; this only fires
            // for a rejected custom folder that slipped past validation.
            m_lastError = QString("Unsafe destination for %1").arg(fi.fileName());
            emit error(m_lastError);
            continue;
        }

        OrganizeAction action;
        action.sourcePath = fi.absoluteFilePath();
        action.destinationPath = destPath;
        action.ruleApplied = ruleToString(rule) + " -> " + targetFolder;
        action.sizeBytes = fi.size();

        // Self-move: the file is already where the rule would put it.
        // Keep the row (the UI shows it as staying put) but mark it so
        // apply() counts it as skipped, never as a move or a failure.
        if (QDir::cleanPath(action.sourcePath) == destPath) {
            action.skippedReason = "Already in target folder";
            actions.append(action);
            continue;
        }

        // Duplicate destination inside this batch (v1 P0: two same-named
        // files from different folders both passed preview and the second
        // rename overwrote the first on POSIX).
        const QString destKey =
#ifdef Q_OS_WIN
            destPath.toLower();
#else
            destPath;
#endif
        if (seenDestinations.contains(destKey)) {
            action.hasConflict = true;
            action.conflictInfo = "Duplicate destination in this batch: another file in this preview targets the same path";
        }
        seenDestinations.insert(destKey);

        // Stale-snapshot check: existence is recorded for display only.
        // apply() re-checks it immediately before moving.
        if (QFile::exists(destPath)) {
            action.hasConflict = true;
            action.conflictInfo = "File already exists at destination";
        }

        actions.append(action);
    }

    return actions;
}

QVector<OrganizeAction> OrganizerService::previewFromTemplate(const OrganizerTemplate& tmpl,
                                                               const QString& sourceDir,
                                                               bool recursive) {
    m_lastError.clear();
    QVector<OrganizeAction> actions;

    QString validationError;
    if (!TemplateService::validateTemplate(tmpl, &validationError)) {
        m_lastError = validationError;
        emit error(m_lastError);
        return actions;
    }
    const QString canonicalSource = QFileInfo(sourceDir).canonicalFilePath();
    if (canonicalSource.isEmpty()) {
        m_lastError = QString("Source directory does not exist: %1").arg(sourceDir);
        emit error(m_lastError);
        return actions;
    }

    QDir::Filters filters = QDir::Files | QDir::NoDotAndDotDot;
    QDirIterator::IteratorFlags itFlags = recursive
        ? QDirIterator::Subdirectories
        : QDirIterator::NoIteratorFlags;

    QSet<QString> seenDestinations;
    QDirIterator it(canonicalSource, filters, itFlags);
    while (it.hasNext()) {
        if (m_cancelRequested.load()) break;
        it.next();
        QFileInfo fi = it.fileInfo();
        const QString ext = fi.suffix().toLower();

        const OrganizerTemplate::Rule* matchedRule = nullptr;
        for (const auto& rule : tmpl.rules) {
            if (rule.extension.toLower() == ext) { matchedRule = &rule; break; }
        }

        OrganizeAction action;
        action.sourcePath = fi.absoluteFilePath();
        action.sizeBytes = fi.size();

        if (!matchedRule) {
            // Files with no rule are shown as "stays put", not dropped.
            action.destinationPath.clear();
            action.ruleApplied = "No rule — stays put";
            action.skippedReason = "No matching rule (stays put)";
            actions.append(action);
            continue;
        }

        QString folder = matchedRule->folder;
        if (!tmpl.targetFolder.isEmpty())
            folder = tmpl.targetFolder + '/' + folder;
        const QString destPath = safeDestinationPath(canonicalSource, folder, fi.fileName());
        if (destPath.isEmpty()) {
            action.destinationPath.clear();
            action.ruleApplied = QString("Template \"%1\"").arg(tmpl.name);
            action.skippedReason = "Target folder rejected (escapes source folder)";
            actions.append(action);
            continue;
        }
        action.destinationPath = destPath;
        action.ruleApplied = QString("Template \"%1\": .%2 -> %3")
                                 .arg(tmpl.name, ext, folder);

        if (QDir::cleanPath(action.sourcePath) == destPath) {
            action.skippedReason = "Already in target folder";
            actions.append(action);
            continue;
        }

        const QString destKey =
#ifdef Q_OS_WIN
            destPath.toLower();
#else
            destPath;
#endif
        if (seenDestinations.contains(destKey)) {
            action.hasConflict = true;
            action.conflictInfo = "Duplicate destination in this batch: another file in this preview targets the same path";
        }
        seenDestinations.insert(destKey);
        if (QFile::exists(destPath)) {
            action.hasConflict = true;
            action.conflictInfo = "File already exists at destination";
        }
        actions.append(action);
    }

    return actions;
}

void OrganizerService::apply(const QVector<OrganizeAction>& actions,
                              ConflictResolution conflictMode) {
    m_cancelRequested.store(false);
    m_lastError.clear();
    int succeeded = 0, failed = 0, skipped = 0;

    QSet<QString> seenDestinations;
    for (int i = 0; i < actions.size(); i++) {
        if (m_cancelRequested.load()) {
            skipped += actions.size() - i;
            break;
        }

        const OrganizeAction& action = actions[i];
        emit applyProgress(i + 1, actions.size(), action.sourcePath);

        // "Stays put" rows from previewFromTemplate(): no destination.
        if (action.destinationPath.isEmpty() || !action.skippedReason.isEmpty()
            || action.sourcePath.isEmpty()) {
            skipped++;
            continue;
        }

        QFileInfo sourceInfo(action.sourcePath);
        if (!sourceInfo.exists()) {
            failed++;
            emit error(QString("Source no longer exists, skipped: %1").arg(action.sourcePath));
            continue;
        }

        const QString destPath = QDir::cleanPath(action.destinationPath);
        const QString sourceClean = QDir::cleanPath(action.sourcePath);

        // Self-move re-check at apply time: canonical paths when the
        // destination exists, cleaned paths otherwise. Never delete the
        // source as part of a no-op re-run (v1 P0: Overwrite mode removed
        // the destination — which was the source — then rename failed).
        const QString sourceCanonical = sourceInfo.canonicalFilePath();
        const QString destCanonical = QFileInfo(destPath).canonicalFilePath();
        if (sourceClean == destPath
            || (!sourceCanonical.isEmpty() && sourceCanonical == destCanonical)) {
            skipped++;
            continue;
        }

        const QString destKey =
#ifdef Q_OS_WIN
            destPath.toLower();
#else
            destPath;
#endif

        QString finalDest = destPath;
        // Re-check existence at apply time (v1 P0: preview was a stale
        // snapshot). hasConflict from preview is advisory only.
        const bool destExistsNow = QFile::exists(destPath);
        const bool duplicateInBatch = seenDestinations.contains(destKey);

        if (duplicateInBatch) {
            // A second file targeting a destination this batch already
            // claimed must never overwrite it, even in Overwrite mode:
            // forced to AutoRename, or Skip when the mode is Skip.
            if (conflictMode == ConflictResolution::Skip) {
                skipped++;
                continue;
            }
            finalDest = resolveConflict(destPath, ConflictResolution::AutoRename);
            if (finalDest.isEmpty()) {
                failed++;
                emit error(QString("No free name for duplicate destination: %1").arg(destPath));
                continue;
            }
        } else if (destExistsNow) {
            switch (conflictMode) {
                case ConflictResolution::Skip:
                    skipped++;
                    continue;
                case ConflictResolution::Overwrite: {
                    // The destination exists and is not the source (checked
                    // above). Remove it only after that check, and fail
                    // the action if the removal itself fails.
                    if (!QFile::remove(finalDest)) {
                        failed++;
                        emit error(QString("Could not remove existing destination: %1").arg(finalDest));
                        continue;
                    }
                    break;
                }
                case ConflictResolution::AutoRename:
                    finalDest = resolveConflict(finalDest, conflictMode);
                    if (finalDest.isEmpty()) {
                        failed++;
                        emit error(QString("No free name for conflicting destination: %1").arg(destPath));
                        continue;
                    }
                    break;
            }
        }

        QFileInfo destInfo(finalDest);
        if (!QDir().mkpath(destInfo.absolutePath())) {
            failed++;
            emit error(QString("Could not create destination folder: %1").arg(destInfo.absolutePath()));
            continue;
        }

        // Record the final destination before renaming so a later action
        // targeting the same path is caught as a duplicate in this batch.
        seenDestinations.insert(
#ifdef Q_OS_WIN
            finalDest.toLower()
#else
            finalDest
#endif
        );

        if (QFile::rename(action.sourcePath, finalDest)) {
            succeeded++;
        } else {
            // QFile::rename has no cross-filesystem fallback; report the
            // failure instead of silently claiming success.
            failed++;
            emit error(QString("Failed to move: %1 -> %2").arg(action.sourcePath, finalDest));
        }
    }

    emit applyFinished(succeeded, failed, skipped);
}

bool OrganizerService::applyTemplate(const OrganizerTemplate& tmpl,
                                      const QString& sourceDir,
                                      ConflictResolution conflictMode,
                                      bool recursive) {
    QVector<OrganizeAction> actions = previewFromTemplate(tmpl, sourceDir, recursive);
    if (actions.isEmpty()) {
        if (m_lastError.isEmpty())
            m_lastError = "Template preview produced no actions.";
        emit error(m_lastError);
        return false;
    }
    apply(actions, conflictMode);
    return true;
}

void OrganizerService::cancel() {
    m_cancelRequested.store(true);
}

// ─── Classification Helpers ──────────────────────────────────────

QString OrganizerService::classifyByExtension(const QString& ext) {
    static const QStringList images = {"jpg","jpeg","png","gif","bmp","svg","ico","tiff","webp","raw","cr2","nef","heic","avif"};
    static const QStringList videos = {"mp4","avi","mkv","mov","wmv","flv","webm","m4v"};
    static const QStringList audio  = {"mp3","wav","flac","aac","ogg","wma","m4a","opus"};
    static const QStringList docs   = {"pdf","doc","docx","xls","xlsx","ppt","pptx","txt","rtf","odt","csv","epub"};
    static const QStringList code   = {"cpp","c","h","hpp","py","js","ts","java","cs","go","rs","rb","php","html","css","sql"};
    static const QStringList archives = {"zip","rar","7z","tar","gz","bz2","xz","iso"};
    static const QStringList exes   = {"exe","msi","dll","so","dylib","app"};
    static const QStringList fonts  = {"ttf","otf","woff","woff2"};
    static const QStringList data   = {"json","xml","yaml","yml","toml","ini","db","sqlite"};

    if (images.contains(ext))   return "Images";
    if (videos.contains(ext))   return "Videos";
    if (audio.contains(ext))    return "Audio";
    if (docs.contains(ext))     return "Documents";
    if (code.contains(ext))     return "Code";
    if (archives.contains(ext)) return "Archives";
    if (exes.contains(ext))     return "Executables";
    if (fonts.contains(ext))    return "Fonts";
    if (data.contains(ext))     return "Data";
    return "Other";
}

QString OrganizerService::classifyBySizeTier(qint64 bytes) {
    if (bytes < 1024)                return "Tiny (under 1 KB)";
    if (bytes < 1024 * 1024)         return "Small (1 KB - 1 MB)";
    if (bytes < 100 * 1024 * 1024)   return "Medium (1 MB - 100 MB)";
    if (bytes < 1024LL * 1024 * 1024) return "Large (100 MB - 1 GB)";
    return "Huge (over 1 GB)";
}

QString OrganizerService::classifyByYearMonth(const QDateTime& modified) {
    // Numeric yyyy/MM only: the v1 "MM - MMMM" form was locale-dependent
    // and produced folder names containing spaces.
    if (!modified.isValid()) return "Unknown Date";
    return modified.toString("yyyy/MM");
}

QString OrganizerService::classifyByFirstLetter(const QString& name) {
    if (name.isEmpty()) return "#";
    QChar first = name[0].toUpper();
    if (first.isLetter()) return QString(first);
    if (first.isDigit()) return "0-9";
    return "#";
}

QString OrganizerService::resolveConflict(const QString& destPath, ConflictResolution mode) {
    if (mode != ConflictResolution::AutoRename) return destPath;
    if (!QFile::exists(destPath)) return destPath;

    QFileInfo fi(destPath);
    QString baseName = fi.completeBaseName();
    QString suffix = fi.suffix();
    QString dir = fi.absolutePath();

    for (int i = 2; i < 10000; i++) {
        // Extensionless files get "name (2)", never "name (2)." (v1 bug).
        QString newName = suffix.isEmpty()
            ? QString("%1/%2 (%3)").arg(dir, baseName).arg(i)
            : QString("%1/%2 (%3).%4").arg(dir, baseName).arg(i).arg(suffix);
        if (!QFile::exists(newName)) return newName;
    }
    // Exhausted: NEVER return the occupied path (v1 P0 — the caller
    // would silently overwrite). Empty means "could not resolve".
    return QString();
}
