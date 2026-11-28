// DiskLens-Qt v2 — OldFilesView
//
// v2.2: "Old & Unused" in the Tools menu used to land on the generic
// ToolsView page — there was no old-files page at all. This is the real
// one: files under the scan root not modified in the last 180 days
// (the same kOldFileDays rule Run All Checks already used), found by
// the existing SearchService (modifiedBefore = now - 180 days), shown
// in a sortable table with Open and Delete actions. Delete goes through
// the parent (DeleteDialog + guarded FileOperationService). Search runs
// on a worker thread with Cancel; the UI never freezes.
//
// No scan loaded: showResults() shows "Scan a drive first."

#ifndef OLDFILESVIEW_H
#define OLDFILESVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/SearchService.h"
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QStandardItemModel>
#include <QProgressBar>
#include <QStringList>
#include <memory>

class OldFilesView : public QWidget {
    Q_OBJECT
public:
    explicit OldFilesView(QWidget* parent = nullptr);

    void setScanResult(std::shared_ptr<FileSystemNode> root);

    // Files older than this are "old & unused" — same rule as
    // ToolsView::kOldFileDays and Run All Checks.
    static constexpr int kOldFileDays = 180;

public slots:
    // Starts the old-files search on the current scan root (no-op
    // while one is already running). Safe with no scan loaded.
    void showResults();

signals:
    void openFileRequested(const QString& path);
    void deleteFileRequested(const QString& path);
    void backRequested();
    // v2.3: right-click menu — same actions as the Browser menu, routed
    // to MainWindow::onBrowserItemAction like the Browser's.
    void itemActionRequested(const QString& action, const QString& path);
    // v2.3: batch (tick-and-select) — the checked rows. The parent
    // confirms ONCE for the whole batch (DeleteDialog::askBatch) and
    // runs the guarded FileOperationService per path.
    void batchTrashRequested(const QStringList& paths);
    void batchDeleteRequested(const QStringList& paths);

private slots:
    void onCancelClicked();
    void onResultsBatch(QVector<std::shared_ptr<FileSystemNode>> results);
    void onSearchFinished(qint64 totalMatches, bool wasCancelled);
    void onSearchError(const QString& message);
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
    void appendResult(std::shared_ptr<FileSystemNode> node);
    QString selectedPath() const;
    // v2.3 batch helpers: paths / bytes of the checked rows (column 0
    // is the checkable Name column; Size is column 1).
    QStringList checkedPaths() const;
    qint64 checkedBytes() const;
    void updateBatchState();
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_rootNode;
    SearchService m_searchService;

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
    qint64 m_matchCount = 0;
    qint64 m_matchBytes = 0;
};

#endif // OLDFILESVIEW_H
