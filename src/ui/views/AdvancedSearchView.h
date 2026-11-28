// DiskLens-Qt v2 — AdvancedSearchView
//
// v2.2: "Advanced Search" in the Tools menu used to land on the generic
// ToolsView page — there was no search page at all. This is the real
// one: a criteria form (name pattern, size min/max, modified before /
// after, extension) driving the existing SearchService (which searches
// the filesystem from the scan root — it does not reuse the in-memory
// tree, so it also finds files added since the scan). Results arrive in
// batches in a sortable table with Open and Delete actions; Delete goes
// through the parent (DeleteDialog + guarded FileOperationService).
// Search runs on a worker thread with Cancel; the UI never freezes.
//
// No scan loaded: the Search button shows "Scan a drive first."

#ifndef ADVANCEDSEARCHVIEW_H
#define ADVANCEDSEARCHVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/SearchService.h"
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QStandardItemModel>
#include <QProgressBar>
#include <QLineEdit>
#include <QSpinBox>
#include <QDateEdit>
#include <QCheckBox>
#include <memory>

class AdvancedSearchView : public QWidget {
    Q_OBJECT
public:
    explicit AdvancedSearchView(QWidget* parent = nullptr);

    void setScanResult(std::shared_ptr<FileSystemNode> root);

signals:
    void openFileRequested(const QString& path);
    void deleteFileRequested(const QString& path);
    void backRequested();

private slots:
    void onSearchClicked();
    void onCancelClicked();
    void onResultsBatch(QVector<std::shared_ptr<FileSystemNode>> results);
    void onSearchFinished(qint64 totalMatches, bool wasCancelled);
    void onSearchError(const QString& message);
    void onSelectionChanged();
    void onOpenClicked();
    void onDeleteClicked();
    void onRowDoubleClicked(const QModelIndex& index);

private:
    void setupUI();
    void appendResult(std::shared_ptr<FileSystemNode> node);
    QString selectedPath() const;
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_rootNode;
    SearchService m_searchService;

    QLineEdit* m_nameEdit = nullptr;
    QSpinBox* m_minSizeSpin = nullptr;   // KB, 0 = no minimum
    QSpinBox* m_maxSizeSpin = nullptr;   // KB, 0 = no maximum
    QDateEdit* m_afterEdit = nullptr;
    QDateEdit* m_beforeEdit = nullptr;
    QCheckBox* m_afterCheck = nullptr;
    QCheckBox* m_beforeCheck = nullptr;
    QLineEdit* m_extEdit = nullptr;

    QTableView* m_tableView = nullptr;
    QStandardItemModel* m_model = nullptr;
    QLabel* m_statusLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QPushButton* m_searchBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_openBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
    qint64 m_matchCount = 0;
};

#endif // ADVANCEDSEARCHVIEW_H
