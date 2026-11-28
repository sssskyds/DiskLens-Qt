#ifndef SHELLINTEGRATIONSERVICE_H
#define SHELLINTEGRATIONSERVICE_H

#include <QObject>
#include <QString>
#include <QStringList>

/**
 * @brief Platform-abstracted shell integration for file operations.
 * Handles reveal-in-explorer, open-file, trash operations, and drive classification.
 *
 * Delete guards: permanentDelete() applies the same guards as
 * FileOperationService (empty path, filesystem/drive root, home
 * directory, symlink removed as a link, protected scan root). There is
 * no undo for permanentDelete(); callers must confirm first.
 *
 * Windows trash uses SHFileOperationW with FOF_ALLOWUNDO and
 * FOF_WANTNUKEWARNING. NOTE: the modern replacement is IFileOperation,
 * which requires COM to be initialised (CoInitializeEx) on the calling
 * thread; this service deliberately stays on SHFileOperationW so it does
 * not impose COM apartment requirements on its callers. A future move to
 * IFileOperation must add CoInitializeEx/CoUninitialize handling.
 */
class ShellIntegrationService : public QObject {
    Q_OBJECT
public:
    explicit ShellIntegrationService(QObject* parent = nullptr);

    enum class DriveType {
        Fixed,
        Removable,
        Network,
        Optical,
        Unknown
    };
    Q_ENUM(DriveType)

    // --- Shell Actions ---
    bool revealInExplorer(const QString& filePath);
    bool openFile(const QString& filePath);
    bool openFolder(const QString& folderPath);

    // --- Trash / Delete ---
    bool moveToTrash(const QString& filePath);
    bool moveToTrash(const QStringList& filePaths);
    bool permanentDelete(const QString& filePath);
    bool permanentDelete(const QStringList& filePaths);

    // Extra root that permanentDelete() and moveToTrash() refuse to
    // touch (e.g. the current scan root). Empty by default.
    void setProtectedRoot(const QString& path);
    QString protectedRoot() const { return m_protectedRoot; }

    // Human-readable reason for the most recent failure, or empty.
    QString lastError() const { return m_lastError; }

    // --- Drive Classification ---
    DriveType classifyDrive(const QString& rootPath);
    bool isNetworkPath(const QString& path);
    QString driveTypeToString(DriveType type);

    // --- Clipboard ---
    void copyPathToClipboard(const QString& path);

signals:
    void operationCompleted(bool success, const QString& message);
    void operationFailed(const QString& errorMessage);

private:
    // True when the path must never be deleted or trashed: empty,
    // filesystem root, drive root, home directory, or the protected root.
    bool isProtectedPath(const QString& filePath) const;

    QString m_protectedRoot;
    QString m_lastError;
};

#endif // SHELLINTEGRATIONSERVICE_H
