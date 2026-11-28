#ifndef FILEOPERATIONSERVICE_H
#define FILEOPERATIONSERVICE_H

#include <QString>
#include <QObject>

class FileOperationService : public QObject {
    Q_OBJECT
public:
    explicit FileOperationService(QObject* parent = nullptr);
    ~FileOperationService() = default;

    // Moves a file or folder to the trash / Recycle Bin. On Qt versions
    // older than 5.15 there is no QFile::moveToTrash(); this returns
    // false and sets the error string instead of silently deleting the
    // file permanently. Refuses protected paths (see isProtectedPath()).
    bool moveToTrash(const QString& filePath);
    // Permanently deletes a file or folder. Applies the delete guards:
    // refuses empty paths, filesystem roots, drive roots, the home
    // directory and the protected root; a symlink is removed as a link
    // (its target is never touched). Returns false with an error string
    // on any refusal. There is no undo; callers must confirm first.
    bool deletePermanently(const QString& filePath);
    bool renameFile(const QString& filePath, const QString& newName);
    bool showInExplorer(const QString& filePath);
    bool openFile(const QString& filePath);

    // Extra root that deletePermanently() and moveToTrash() refuse to
    // touch (e.g. the current scan root). Empty by default.
    void setProtectedRoot(const QString& path);
    QString protectedRoot() const { return m_protectedRoot; }

    // Human-readable reason for the most recent failure, or empty.
    QString lastError() const { return m_lastError; }

    // True when the path must never be deleted or trashed: empty,
    // filesystem root, drive root, home directory, or the protected root.
    bool isProtectedPath(const QString& filePath) const;

private:
    QString m_protectedRoot;
    QString m_lastError;
};

#endif // FILEOPERATIONSERVICE_H
