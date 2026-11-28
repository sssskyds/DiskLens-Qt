// DiskLens-Qt v2 — CleanupView
//
// Groups clutter by safety and lets the user choose what to clear.
// This view DELETES NOTHING ITSELF: the "Move to Trash" and "Delete
// Permanently" buttons only emit signals carrying the checked paths.
// The parent (MainWindow) must show DeleteDialog for the permanent
// path and call the guarded FileOperationService::deletePermanently()
// (P0 delete guard: symlink / root / home refusal) for it, and
// FileOperationService::moveToTrash() for the trash path.
//
// Classification rules (documented here so the grouping is reviewable):
//   Safe to clear:
//     * Temp files: *.tmp, *.temp, *.log (in a Temp/tmp folder), *~
//     * Empty folders (0 files, 0 subfolders, size 0)
//   Review first:
//     * Installer files (.msi, .exe) found under a folder named
//       "Downloads" (case-insensitive) — installers are often needed
//       again, so they are never in "Safe".
//     * Old archives (.zip, .rar, .7z, .tar, .gz, .bz2, .xz, .iso)
//       not modified in the last kOldDays (180) days.
//     * Screenshots (name contains "screenshot" or "screen shot",
//       .png/.jpg) not modified in the last kOldDays days.
//   Archive, don't delete:
//     * Screenshots modified within the last kOldDays days.
//     * Archives modified within the last kOldDays days.
//     These rows are shown for awareness and are UNCHECKED and
//     uncheckable for deletion by default — the group checkbox is
//     disabled and the rows carry no action. They exist so the user
//     sees what was deliberately left alone.
//
// Reclaimable bytes = the summed size of CHECKED items only (empty
// folders contribute 0). The total updates whenever a checkbox changes.

#ifndef CLEANUPVIEW_H
#define CLEANUPVIEW_H

#include "core/models/FileSystemNode.h"
#include <QWidget>
#include <QTreeWidget>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <memory>

class CleanupView : public QWidget {
    Q_OBJECT
public:
    explicit CleanupView(QWidget* parent = nullptr);

    // Rebuilds the groups from a scan tree. Passing nullptr clears.
    void setScanResult(std::shared_ptr<FileSystemNode> root);
    void clear();

    // Files older than this count as "old" for archives/screenshots.
    static constexpr int kOldDays = 180;

signals:
    // The parent performs the action (after DeleteDialog for the
    // permanent path). Paths are the currently checked, actionable
    // items only — "Archive, don't delete" rows are never included.
    void moveToTrashRequested(const QStringList& paths);
    void deletePermanentlyRequested(const QStringList& paths);
    // v2.3: right-click menu — Open goes to the shell (a folder opens
    // in Explorer); the rest route to MainWindow::onBrowserItemAction
    // like the Browser menu.
    void openFileRequested(const QString& path);
    void itemActionRequested(const QString& action, const QString& path);

private slots:
    void onItemCheckChanged(QTreeWidgetItem* item, int column);
    void onMoveToTrashClicked();
    void onDeleteClicked();
    void onCustomContextMenu(const QPoint& pos);

private:
    enum class SafetyGroup { Safe, Review, Archive };

    struct ClutterItem {
        QString path;
        QString name;
        qint64 size = 0;
        QString reason;
        SafetyGroup group = SafetyGroup::Review;
    };

    void setupUI();
    QVector<ClutterItem> classify(std::shared_ptr<FileSystemNode> root) const;
    void populate(const QVector<ClutterItem>& items);
    void setGroupChecked(SafetyGroup group, bool checked);
    static QString groupTitle(SafetyGroup group);
    void updateReclaimable();
    QStringList checkedActionablePaths() const;
    static QString formatBytes(qint64 bytes);
    static bool isOld(const std::shared_ptr<FileSystemNode>& node);
    static bool isUnderDownloads(const std::shared_ptr<FileSystemNode>& node);

    std::shared_ptr<FileSystemNode> m_rootNode;
    QVector<ClutterItem> m_items;

    QTreeWidget* m_tree = nullptr;
    QCheckBox* m_safeCheck = nullptr;
    QCheckBox* m_reviewCheck = nullptr;
    QLabel* m_reclaimableLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_trashBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
    bool m_updatingChecks = false;
};

#endif // CLEANUPVIEW_H
