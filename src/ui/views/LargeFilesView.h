// DiskLens-Qt v2 — LargeFilesView
//
// v2.2: the "Large Files Hunter" tool was a dead button. Sidebar / Tools
// menu / the ToolsView card all routed to ToolsView again, and
// LargeFileService::findLargeFiles() was only ever called by Run All
// Checks, which printed one summary line — no file list, no paths, no
// actions. This view is the real results page: the top 100 largest files
// under the scan root as a sortable table (Name, Size, Path, Modified)
// with Open and Delete actions. Delete goes through the parent
// (MainWindow::performDelete: DeleteDialog + guarded
// FileOperationService) — this view deletes nothing itself.
//
// No scan loaded: showResults() shows "Scan a drive first." instead of
// an empty or dead page. After a delete the in-memory tree is stale
// (same known limitation as the Browser); rescan to refresh.

#ifndef LARGEFILESVIEW_H
#define LARGEFILESVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/LargeFileService.h"
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QStandardItemModel>
#include <memory>

class LargeFilesView : public QWidget {
    Q_OBJECT
public:
    explicit LargeFilesView(QWidget* parent = nullptr);

    void setScanResult(std::shared_ptr<FileSystemNode> root);

public slots:
    // Runs findLargeFiles() on the current scan root and fills the
    // table (top 100, largest first). Safe to call with no scan loaded.
    void showResults();

signals:
    void openFileRequested(const QString& path);
    void deleteFileRequested(const QString& path);
    void backRequested();

private slots:
    void onSelectionChanged();
    void onOpenClicked();
    void onDeleteClicked();
    void onRowDoubleClicked(const QModelIndex& index);

private:
    void setupUI();
    QString selectedPath() const;
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_rootNode;
    LargeFileService m_largeFileService;

    QTableView* m_tableView = nullptr;
    QStandardItemModel* m_model = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_openBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;
};

#endif // LARGEFILESVIEW_H
