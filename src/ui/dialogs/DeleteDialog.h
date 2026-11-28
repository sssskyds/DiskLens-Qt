// DiskLens-Qt v2 — DeleteDialog
//
// A confirmation dialog for deleting one file or folder. It explains
// both paths (Recycle Bin vs. permanent) and returns which one the
// user chose; it deletes NOTHING itself.
//
// Wiring contract (read this before using the PermanentDelete result):
// the caller must wire DeleteAction::PermanentDelete to the GUARDED
// FileOperationService::deletePermanently() — the P0 delete guard in
// ~/workspace/your_files/DiskLens-Qt-P0-delete-guard.patch (refuses
// filesystem roots, the home directory, and removes a symlink itself
// instead of following it to its target). Never wire the permanent
// path to QDir::removeRecursively() / QFile::remove() directly.
// MoveToTrash maps to FileOperationService::moveToTrash().
//
// Buttons: Cancel is the default button (Enter / Escape both cancel).
// "Move to Recycle Bin" is the primary safe action. "Delete
// Permanently" is visually distinct (red danger style) and carries
// the warning label "Skips the Recycle Bin — frees space immediately
// and cannot be undone".

#ifndef DELETEDIALOG_H
#define DELETEDIALOG_H

#include <QDialog>
#include <QPushButton>
#include <QLabel>
#include <QStringList>

enum class DeleteAction {
    Cancelled,
    MoveToTrash,
    PermanentDelete
};

/**
 * @brief Confirmation dialog for deleting a file or folder.
 *
 * Usage:
 *   DeleteDialog dialog(path, this);
 *   if (dialog.exec() == QDialog::Accepted) {
 *       switch (dialog.result()) {
 *           case DeleteAction::MoveToTrash: ... moveToTrash(path); break;
 *           case DeleteAction::PermanentDelete: ... guarded deletePermanently(path); break;
 *           case DeleteAction::Cancelled: break;
 *       }
 *   }
 * Or use the static helper DeleteDialog::ask(parent, path).
 */
class DeleteDialog : public QDialog {
    Q_OBJECT
public:
    explicit DeleteDialog(const QString& filePath, QWidget* parent = nullptr);

    // The action the user chose. Valid after exec() returns Accepted;
    // Cancelled when the dialog was dismissed without choosing.
    DeleteAction result() const { return m_result; }
    // Alias matching the task wording ("result() / accepted action").
    DeleteAction acceptedAction() const { return m_result; }

    // Convenience: shows the dialog and returns the chosen action.
    static DeleteAction ask(QWidget* parent, const QString& filePath);

    // v2.3 — batch confirmation: ONE dialog for a whole batch of paths.
    // `action` is the action the user asked for (Trash or Permanent);
    // the dialog confirms exactly that action for every path and
    // returns it, or Cancelled. Cancel is the default button (Enter /
    // Escape both cancel), so a batch can never be confirmed by an
    // accidental keypress; Trash is the safe default batch action —
    // the permanent path is only reached by deliberately choosing
    // "Delete Selected" and then the red confirm button.
    static DeleteAction askBatch(QWidget* parent, const QStringList& paths,
                                 qint64 totalBytes, DeleteAction action);

private:
    void chooseAction(DeleteAction action);

    QString m_filePath;
    DeleteAction m_result = DeleteAction::Cancelled;
    QPushButton* m_trashBtn = nullptr;
    QPushButton* m_permanentBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
};

#endif // DELETEDIALOG_H
