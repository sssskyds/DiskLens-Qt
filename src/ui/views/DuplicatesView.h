// DiskLens-Qt v2 — DuplicatesView
//
// v2.2: "Duplicate Finder" in the Tools menu used to land on the generic
// ToolsView page — there was no duplicates page at all. This is the real
// results page: it runs DuplicateService on the scan root (full-file
// SHA-256, hardlinks never grouped — see DuplicateService.h) and shows
// one row per duplicate file, grouped by a group number, with the size
// and wasted space per group. Open inspects a copy; Delete removes one
// copy through the parent (DeleteDialog + guarded FileOperationService).
// Keep one copy of each group: deleting every row of a group removes
// the file entirely, so the summary reminds the user of that.
//
// No scan loaded: showResults() shows "Scan a drive first." Hashing is
// async (worker thread) with a Cancel button; the UI never freezes.

#ifndef DUPLICATESVIEW_H
#define DUPLICATESVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/DuplicateService.h"
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QStandardItemModel>
#include <QProgressBar>
#include <QStringList>
#include <memory>

class DuplicatesView : public QWidget {
    Q_OBJECT
public:
    explicit DuplicatesView(QWidget* parent = nullptr);

    void setScanResult(std::shared_ptr<FileSystemNode> root);

public slots:
    // Starts a duplicate search on the current scan root (no-op while
    // one is already running). Safe to call with no scan loaded.
    void showResults();

signals:
    void openFileRequested(const QString& path);
    void deleteFileRequested(const QString& path);
    void backRequested();
    // v2.3: right-click menu — same actions as the Browser menu, routed
    // to MainWindow::onBrowserItemAction like the Browser's.
    void itemActionRequested(const QString& action, const QString& path);
    // v2.3: batch (tick-and-select) — the checked rows, AFTER the
    // keep-one-copy-per-group rule (see checkedBatch()). The parent
    // confirms ONCE for the whole batch (DeleteDialog::askBatch) and
    // runs the guarded FileOperationService per path.
    void batchTrashRequested(const QStringList& paths);
    void batchDeleteRequested(const QStringList& paths);

private slots:
    void onSearchFinished(bool success);
    void onProgress(const QString& currentFile, int processed, int total);
    void onCancelClicked();
    void onSelectionChanged();
    void onOpenClicked();
    void onDeleteClicked();
    void onRowDoubleClicked(const QModelIndex& index);
    void onCustomContextMenu(const QPoint& pos);
    void onSelectAllClicked();
    void onSelectNoneClicked();
    void onBatchTrashClicked();
    void onBatchDeleteClicked();
    void onCheckStateChanged(QStandardItem* item);

private:
    void setupUI();
    QString selectedPath() const;
    // v2.3 batch helpers. Column 0 (Group) is the checkable tick
    // column; Name is column 1, Size column 2. checkedBatch() applies
    // the keep-one rule: if every row of a group is checked, the first
    // row of that group (the copy that survives) is left out, so a
    // batch delete can never remove a file entirely.
    struct CheckedBatch {
        QStringList paths;      // effective batch (kept copies excluded)
        qint64 bytes = 0;       // bytes of the effective batch
        int keptGroups = 0;     // groups where one copy was kept back
        int checkedRows = 0;    // rows actually ticked
    };
    CheckedBatch checkedBatch() const;
    QStringList checkedPaths() const;
    qint64 checkedBytes() const;
    int keptBackGroups() const;
    void updateBatchState();
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_rootNode;
    DuplicateService m_duplicateService;

    QTableView* m_tableView = nullptr;
    QStandardItemModel* m_model = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_checkedLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QPushButton* m_findBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_openBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
    QPushButton* m_trashSelectedBtn = nullptr;
    QPushButton* m_deleteSelectedBtn = nullptr;
};

#endif // DUPLICATESVIEW_H
