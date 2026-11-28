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

private slots:
    void onSearchFinished(bool success);
    void onProgress(const QString& currentFile, int processed, int total);
    void onCancelClicked();
    void onSelectionChanged();
    void onOpenClicked();
    void onDeleteClicked();
    void onRowDoubleClicked(const QModelIndex& index);

private:
    void setupUI();
    QString selectedPath() const;
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_rootNode;
    DuplicateService m_duplicateService;

    QTableView* m_tableView = nullptr;
    QStandardItemModel* m_model = nullptr;
    QLabel* m_statusLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QPushButton* m_findBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_openBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
};

#endif // DUPLICATESVIEW_H
