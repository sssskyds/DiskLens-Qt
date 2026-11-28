#include "platform/ShellIntegrationService.h"

#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <QClipboard>
#include <QGuiApplication>
#include <QStorageInfo>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

ShellIntegrationService::ShellIntegrationService(QObject* parent)
    : QObject(parent)
{
}

void ShellIntegrationService::setProtectedRoot(const QString& path) {
    m_protectedRoot = QDir::cleanPath(path);
}

bool ShellIntegrationService::isProtectedPath(const QString& filePath) const {
    if (filePath.isEmpty()) {
        return true;
    }
    const QFileInfo info(filePath);
    // For symlinks use the link's own absolute path, not the target's
    // canonical path: removing the link is safe unless the link itself
    // sits at a protected location.
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    const QString canonical = info.isSymLink()
        ? absolute
        : QDir::cleanPath(info.canonicalFilePath());

    if (QDir(canonical).isRoot() || QDir(absolute).isRoot()) {
        return true;
    }
    if ((!canonical.isEmpty() &&
         canonical == QDir::cleanPath(QDir::homePath())) ||
        (!absolute.isEmpty() &&
         absolute == QDir::cleanPath(QDir::homePath()))) {
        return true;
    }
    if (!m_protectedRoot.isEmpty() &&
        (canonical == m_protectedRoot || absolute == m_protectedRoot)) {
        return true;
    }
    return false;
}

// --- Shell Actions ---

bool ShellIntegrationService::revealInExplorer(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot reveal an empty path.";
        emit operationFailed(m_lastError);
        return false;
    }
    // A double quote in the path would break out of Explorer's quoting
    // and select or open a different target, so it is rejected outright.
    if (filePath.contains('"')) {
        m_lastError = "Path contains a double quote and cannot be revealed safely.";
        emit operationFailed(m_lastError);
        return false;
    }
    if (!QFileInfo::exists(filePath)) {
        m_lastError = "Path does not exist.";
        emit operationFailed(m_lastError);
        return false;
    }

#ifdef Q_OS_WIN
    const QString nativePath = QDir::toNativeSeparators(filePath);
    // "/select,<path>" must be ONE argument. Passing "/select," and the
    // path as two arguments selects nothing (or the wrong target).
    if (!QProcess::startDetached("explorer.exe",
                                 QStringList() << QString("/select,%1").arg(nativePath))) {
        m_lastError = "Failed to launch Explorer.";
        emit operationFailed(m_lastError);
        return false;
    }
    emit operationCompleted(true, QString("Revealed in Explorer: %1").arg(filePath));
    return true;
#elif defined(Q_OS_MACOS)
    if (!QProcess::startDetached("open", QStringList() << "-R" << filePath)) {
        m_lastError = "Failed to reveal in Finder.";
        emit operationFailed(m_lastError);
        return false;
    }
    emit operationCompleted(true, QString("Revealed in Finder: %1").arg(filePath));
    return true;
#else
    const QFileInfo fi(filePath);
    const bool ok = QDesktopServices::openUrl(
        QUrl::fromLocalFile(fi.absolutePath()));
    if (!ok) {
        m_lastError = "Failed to open the containing folder.";
        emit operationFailed(m_lastError);
        return false;
    }
    emit operationCompleted(true, QString("Opened containing folder: %1").arg(filePath));
    return true;
#endif
}

bool ShellIntegrationService::openFile(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty() || !QFileInfo::exists(filePath)) {
        m_lastError = "Path does not exist.";
        emit operationFailed(m_lastError);
        return false;
    }
    const bool ok = QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
    if (!ok) {
        m_lastError = "Failed to open the file.";
        emit operationFailed(m_lastError);
    }
    return ok;
}

bool ShellIntegrationService::openFolder(const QString& folderPath) {
    m_lastError.clear();
    if (folderPath.isEmpty() || !QFileInfo(folderPath).isDir()) {
        m_lastError = "Folder does not exist.";
        emit operationFailed(m_lastError);
        return false;
    }
    const bool ok = QDesktopServices::openUrl(QUrl::fromLocalFile(folderPath));
    if (!ok) {
        m_lastError = "Failed to open the folder.";
        emit operationFailed(m_lastError);
    }
    return ok;
}

// --- Trash / Delete ---

bool ShellIntegrationService::moveToTrash(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot move an empty path to trash.";
        emit operationFailed(m_lastError);
        return false;
    }
    if (isProtectedPath(filePath)) {
        m_lastError = "Refusing to move a protected path to trash.";
        emit operationFailed(m_lastError);
        return false;
    }
    if (!QFileInfo::exists(filePath) && !QFileInfo(filePath).isSymLink()) {
        m_lastError = "Path does not exist.";
        emit operationFailed(m_lastError);
        return false;
    }

#ifdef Q_OS_WIN
    // Use SHFileOperationW with FOF_ALLOWUNDO to send to the Recycle Bin.
    // FOF_WANTNUKEWARNING warns instead of silently permanently deleting
    // an item that is too large for the Recycle Bin or on a drive with no
    // Recycle Bin; fAnyOperationsAborted is checked so an aborted
    // operation is not reported as success.
    std::wstring wpath = QDir::toNativeSeparators(filePath).toStdWString();
    wpath.append(L"\0\0", 2); // Double null termination is required.

    SHFILEOPSTRUCTW fileOp = {};
    fileOp.wFunc = FO_DELETE;
    fileOp.pFrom = wpath.c_str();
    fileOp.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI |
                    FOF_SILENT | FOF_WANTNUKEWARNING;

    const int result = SHFileOperationW(&fileOp);
    if (result != 0 || fileOp.fAnyOperationsAborted) {
        m_lastError = QString("Failed to move to Recycle Bin: error code %1").arg(result);
        emit operationFailed(m_lastError);
        return false;
    }
    emit operationCompleted(true, QString("Moved to Recycle Bin: %1").arg(filePath));
    return true;
#else
    // QFile::moveToTrash() exists only from Qt 5.15. On older Qt there is
    // NO fallback to permanent delete: that would silently destroy a file
    // the user asked to trash.
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    if (QFile::moveToTrash(filePath)) {
        emit operationCompleted(true, QString("Moved to trash: %1").arg(filePath));
        return true;
    }
    m_lastError = QString("Failed to move to trash: %1").arg(filePath);
    emit operationFailed(m_lastError);
    return false;
#else
    m_lastError = "Moving to trash requires Qt 5.15 or later.";
    emit operationFailed(m_lastError);
    return false;
#endif
#endif
}

bool ShellIntegrationService::moveToTrash(const QStringList& filePaths) {
    int success = 0, fail = 0;
    for (const QString& path : filePaths) {
        if (moveToTrash(path)) {
            ++success;
        } else {
            ++fail;
        }
    }
    emit operationCompleted(fail == 0,
        QString("Moved %1 files to trash, %2 failed").arg(success).arg(fail));
    return fail == 0;
}

bool ShellIntegrationService::permanentDelete(const QString& filePath) {
    m_lastError.clear();
    if (filePath.isEmpty()) {
        m_lastError = "Cannot delete an empty path.";
        emit operationFailed(m_lastError);
        return false;
    }

    const QFileInfo fi(filePath);

    // A symlink is removed as a link, before any existence check: the
    // check must not follow the link, and removeRecursively() on a
    // symlinked directory would delete the target's contents.
    if (fi.isSymLink()) {
        if (isProtectedPath(filePath)) {
            m_lastError = "Refusing to delete a protected path.";
            emit operationFailed(m_lastError);
            return false;
        }
        if (!QFile::remove(filePath)) {
            m_lastError = QString("Failed to delete: %1").arg(filePath);
            emit operationFailed(m_lastError);
            return false;
        }
        emit operationCompleted(true, QString("Permanently deleted: %1").arg(filePath));
        return true;
    }

    if (!fi.exists()) {
        m_lastError = QString("Failed to delete: %1").arg(filePath);
        emit operationFailed(m_lastError);
        return false;
    }

    // Same guards as FileOperationService: never a filesystem root, a
    // drive root, the home directory, or the protected (scan) root.
    if (isProtectedPath(filePath)) {
        m_lastError = "Refusing to permanently delete a protected path.";
        emit operationFailed(m_lastError);
        return false;
    }

    const bool ok = fi.isDir() ? QDir(filePath).removeRecursively()
                               : QFile::remove(filePath);
    if (ok) {
        emit operationCompleted(true, QString("Permanently deleted: %1").arg(filePath));
    } else {
        m_lastError = QString("Failed to delete: %1").arg(filePath);
        emit operationFailed(m_lastError);
    }
    return ok;
}

bool ShellIntegrationService::permanentDelete(const QStringList& filePaths) {
    int success = 0, fail = 0;
    for (const QString& path : filePaths) {
        if (permanentDelete(path)) {
            ++success;
        } else {
            ++fail;
        }
    }
    emit operationCompleted(fail == 0,
        QString("Deleted %1 files, %2 failed").arg(success).arg(fail));
    return fail == 0;
}

// --- Drive Classification ---

ShellIntegrationService::DriveType ShellIntegrationService::classifyDrive(const QString& rootPath) {
#ifdef Q_OS_WIN
    // GetDriveTypeW requires a root path ("C:\"); pass the root portion.
    const std::wstring wpath = QDir::toNativeSeparators(rootPath).toStdWString();
    const UINT type = GetDriveTypeW(wpath.c_str());
    switch (type) {
        case DRIVE_FIXED:     return DriveType::Fixed;
        case DRIVE_REMOVABLE: return DriveType::Removable;
        case DRIVE_REMOTE:    return DriveType::Network;
        case DRIVE_CDROM:     return DriveType::Optical;
        default:              return DriveType::Unknown;
    }
#else
    // On Linux/macOS, check if it is a network mount first.
    if (isNetworkPath(rootPath)) {
        return DriveType::Network;
    }

    // Heuristic only (documented): QStorageInfo exposes no portable
    // "removable" flag. A device whose name mentions USB/MMC, or a mount
    // under the usual removable-media locations, counts as Removable.
    // A fixed disk mounted under /mnt is misreported by this heuristic.
    const QStorageInfo si(rootPath);
    const QString device = si.device();
    if (device.contains("usb") || device.contains("removable") ||
        device.contains("mmcblk") || rootPath.startsWith("/Volumes") ||
        rootPath.startsWith("/media") || rootPath.startsWith("/mnt") ||
        rootPath.startsWith("/run/media")) {
        return DriveType::Removable;
    }
    return DriveType::Fixed;
#endif
}

bool ShellIntegrationService::isNetworkPath(const QString& path) {
#ifdef Q_OS_WIN
    // UNC paths (\\server\share) or mapped drives pointing to network.
    if (path.startsWith("\\\\") || path.startsWith("//")) {
        return true;
    }
    const std::wstring wpath = QDir::toNativeSeparators(path.left(3)).toStdWString();
    return GetDriveTypeW(wpath.c_str()) == DRIVE_REMOTE;
#else
    // Filesystem type covers NFS, CIFS/SMB, SSHFS, DAVFS and FUSE mounts.
    const QStorageInfo si(path);
    const QString fsType = si.fileSystemType().toLower();
    return fsType.contains("nfs") || fsType.contains("cifs") ||
           fsType.contains("smb") || fsType.contains("sshfs") ||
           fsType.contains("davfs") || fsType.contains("afp") ||
           fsType.contains("fuse");
#endif
}

QString ShellIntegrationService::driveTypeToString(DriveType type) {
    switch (type) {
        case DriveType::Fixed:     return "Fixed";
        case DriveType::Removable: return "Removable";
        case DriveType::Network:   return "Network";
        case DriveType::Optical:   return "Optical";
        default:                   return "Unknown";
    }
}

// --- Clipboard ---

void ShellIntegrationService::copyPathToClipboard(const QString& path) {
    if (path.isEmpty()) {
        return;
    }
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard) {
        clipboard->setText(QDir::toNativeSeparators(path));
    }
}
