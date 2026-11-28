#include "core/services/FileOperationService.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>

#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

FileOperationService::FileOperationService(QObject* parent)
    : QObject(parent)
{
}

void FileOperationService::setProtectedRoot(const QString& path) {
    m_protectedRoot = QDir::cleanPath(path);
}

bool FileOperationService::isProtectedPath(const QString& filePath) const {
    if (filePath.isEmpty()) {
        return true;
    }
    const QFileInfo info(filePath);
    // A symlink is checked by its own path, not its target: deleting
    // the link is allowed unless the link itself sits at a protected
    // location. canonicalFilePath() resolves the link, so for symlinks
    // use the absolute path instead.
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    const QString canonical = info.isSymLink()
        ? absolute
        : QDir::cleanPath(info.canonicalFilePath());

    // Filesystem root ("/", "C:\") and drive roots.
    if (QDir(canonical).isRoot() || QDir(absolute).isRoot()) {
        return true;
    }
    // Home directory (compare canonical forms so "/home/user" and
    // "/home/user/" or a symlinked home both match).
    if (!canonical.isEmpty() &&
        canonical == QDir::cleanPath(QDir::homePath())) {
        return true;
    }
    if (!absolute.isEmpty() &&
        absolute == QDir::cleanPath(QDir::homePath())) {
        return true;
    }
    // Protected (scan) root, if one was set.
    if (!m_protectedRoot.isEmpty() &&
        (canonical == m_protectedRoot || absolute == m_protectedRoot)) {
        return true;
    }
    return false;
}

bool FileOperationService::moveToTrash(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot move an empty path to trash.";
        return false;
    }
    if (isProtectedPath(filePath)) {
        m_lastError = "Refusing to move a protected path to trash.";
        return false;
    }
    if (!QFileInfo::exists(filePath) && !QFileInfo(filePath).isSymLink()) {
        m_lastError = "Path does not exist.";
        return false;
    }

#ifdef Q_OS_WIN
    // Double null termination is required for SHFileOperationW.
    std::wstring wpath = QDir::toNativeSeparators(filePath).toStdWString();
    wpath.append(L"\0\0", 2);

    SHFILEOPSTRUCTW fileOp;
    memset(&fileOp, 0, sizeof(SHFILEOPSTRUCTW));
    fileOp.wFunc = FO_DELETE;
    fileOp.pFrom = wpath.c_str();
    // FOF_WANTNUKEWARNING: warn (rather than silently permanently
    // delete) when the item is too large for the Recycle Bin or on a
    // drive with no Recycle Bin. fAnyOperationsAborted is checked so a
    // user-cancelled or aborted operation is not reported as success.
    fileOp.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI |
                    FOF_SILENT | FOF_WANTNUKEWARNING;

    const int result = SHFileOperationW(&fileOp);
    if (result != 0 || fileOp.fAnyOperationsAborted) {
        m_lastError = "Failed to move to the Recycle Bin.";
        return false;
    }
    return true;
#else
    // QFile::moveToTrash() exists only from Qt 5.15. On older Qt there
    // is NO fallback to permanent delete: silently deleting a file the
    // user asked to trash would be data loss, so this fails instead.
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    if (!QFile::moveToTrash(filePath)) {
        m_lastError = "Failed to move to trash.";
        return false;
    }
    return true;
#else
    m_lastError = "Moving to trash requires Qt 5.15 or later.";
    return false;
#endif
#endif
}

bool FileOperationService::deletePermanently(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot delete an empty path.";
        return false;
    }

    const QFileInfo info(filePath);

    // A symlink must never be followed: remove the link itself, never
    // the target's contents. QFileInfo::exists() follows the link, so
    // this check comes BEFORE the existence check -- a broken symlink
    // still has a link to remove, and removeRecursively() on a symlinked
    // directory would delete the target's contents.
    if (info.isSymLink()) {
        if (isProtectedPath(filePath)) {
            m_lastError = "Refusing to delete a protected path.";
            return false;
        }
        if (!QFile::remove(filePath)) {
            m_lastError = "Failed to remove the symlink.";
            return false;
        }
        return true;
    }

    if (!info.exists()) {
        m_lastError = "Path does not exist.";
        return false;
    }

    // Refuse to delete a filesystem root, a Windows drive root, the
    // user's home directory, or the protected (scan) root.
    // QDir::removeRecursively() on any of these wipes a whole drive or
    // home with no confirmation and no undo.
    if (isProtectedPath(filePath)) {
        m_lastError = "Refusing to permanently delete a protected path.";
        return false;
    }

    if (info.isDir()) {
        QDir dir(filePath);
        if (!dir.removeRecursively()) {
            m_lastError = "Failed to delete the directory.";
            return false;
        }
        return true;
    }
    if (!QFile::remove(filePath)) {
        m_lastError = "Failed to delete the file.";
        return false;
    }
    return true;
}

bool FileOperationService::renameFile(const QString& filePath, const QString& newName) {
    m_lastError.clear();
    if (filePath.isEmpty() || newName.isEmpty()) {
        m_lastError = "Source path and new name must not be empty.";
        return false;
    }
    // The new name must be a plain name, not a path: separators would
    // move the file elsewhere, and ".." would escape the directory.
    if (newName.contains('/') || newName.contains('\\') ||
        newName == "." || newName == "..") {
        m_lastError = "New name must be a plain file name, not a path.";
        return false;
    }
    const QFileInfo info(filePath);
    if (!info.exists()) {
        m_lastError = "Path does not exist.";
        return false;
    }
    const QString newPath = info.absoluteDir().filePath(newName);
    if (QFileInfo::exists(newPath)) {
        m_lastError = "A file with the new name already exists.";
        return false;
    }
    if (!QFile::rename(filePath, newPath)) {
        m_lastError = "Failed to rename the file.";
        return false;
    }
    return true;
}

bool FileOperationService::showInExplorer(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot reveal an empty path.";
        return false;
    }
    if (!QFileInfo::exists(filePath)) {
        m_lastError = "Path does not exist.";
        return false;
    }
#ifdef Q_OS_WIN
    const QString nativePath = QDir::toNativeSeparators(filePath);
    // "/select,<path>" must be ONE argument: passing "/select," and the
    // path as two arguments selects nothing (or the wrong target).
    const QStringList args = { QString("/select,%1").arg(nativePath) };
    if (!QProcess::startDetached("explorer.exe", args)) {
        m_lastError = "Failed to launch Explorer.";
        return false;
    }
    return true;
#else
    // Fallback for macOS / Linux: open the containing folder.
    const QFileInfo info(filePath);
    const QString dirPath = info.absoluteDir().absolutePath();
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
#endif
}

bool FileOperationService::openFile(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot open an empty path.";
        return false;
    }
    if (!QFileInfo::exists(filePath)) {
        m_lastError = "Path does not exist.";
        return false;
    }
    return QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
}
