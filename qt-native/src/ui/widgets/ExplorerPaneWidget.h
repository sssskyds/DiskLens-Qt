#pragma once

#include "core/FileSystemNode.h"
#include "core/Win32FastIO.h"

#include <QFutureWatcher>
#include <QWidget>
#include <atomic>
#include <memory>
#include <vector>

class QComboBox;
class QFrame;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeView;

namespace disklens {

class FolderUsageModel;
class DiskUsageBarDelegate;

struct PaneScanResult {
    std::shared_ptr<FSNode> root;
    FastOpStats stats;
    uint64_t generation = 0;
};

/**
 * Self-contained high-speed File Manager pane backed by:
 *   - Virtualized QTreeView + FolderUsageModel + DiskUsageBarDelegate
 *   - Background QtConcurrent::run Win32FastIO parallel folder scanning
 *   - Instant cancellation on navigation so UI stays 100% responsive
 */
class ExplorerPaneWidget : public QWidget {
    Q_OBJECT

public:
    explicit ExplorerPaneWidget(const QString& paneLabel, QWidget* parent = nullptr);
    ~ExplorerPaneWidget() override;

    void setVolumes(const std::vector<VolumeSnapshot>& volumes);
    void navigateTo(const QString& dirPath);
    void refresh();
    void setAnalyzeStorageMode(bool enabled);
    bool analyzeStorageMode() const;

    QString currentPath() const { return currentPath_; }
    std::shared_ptr<FSNode> currentFolder() const { return currentFolder_; }
    std::vector<std::string> selectedPaths() const;
    std::shared_ptr<FSNode> selectedNode() const;

signals:
    void pathChanged(const QString& newPath, const std::shared_ptr<FSNode>& folder);
    void nodeSelected(const std::shared_ptr<FSNode>& node);
    void copyRequested(const std::vector<std::string>& sourcePaths);
    void statusMessage(const QString& message);

private slots:
    void onScanFinished();
    void onItemDoubleClicked(const QModelIndex& index);
    void onSelectionChanged();
    void onNavigateUp();
    void onCreateFolder();
    void onRenameSelected();
    void onFastDeleteSelected();
    void onPurgeDevArtifacts();
    void onCopyToOtherPane();

private:
    void rebuildBreadcrumbs();
    void updateUsageSummaryStrip(const FastOpStats* stats = nullptr);
    void configureColumns();

    QString paneLabel_;
    QString currentPath_;
    std::shared_ptr<FSNode> currentFolder_;
    bool analyzeStorageMode_ = true;

    std::atomic<bool> cancelScan_{false};
    uint64_t scanGeneration_ = 0;
    QFutureWatcher<PaneScanResult> scanWatcher_;

    QComboBox* driveCombo_ = nullptr;
    QPushButton* upBtn_ = nullptr;
    QPushButton* refreshBtn_ = nullptr;
    QLineEdit* pathInput_ = nullptr;
    QLineEdit* filterInput_ = nullptr;
    QHBoxLayout* breadcrumbLayout_ = nullptr;

    QFrame* usageStrip_ = nullptr;
    QLabel* usageTotalLabel_ = nullptr;
    QLabel* usageTopLabel_ = nullptr;
    QLabel* usageArtifactsLabel_ = nullptr;
    QLabel* usageEngineLabel_ = nullptr;

    QPushButton* copyBtn_ = nullptr;
    QPushButton* deleteBtn_ = nullptr;
    QPushButton* purgeBtn_ = nullptr;

    QTreeView* treeView_ = nullptr;
    FolderUsageModel* model_ = nullptr;
    DiskUsageBarDelegate* barDelegate_ = nullptr;
};

} // namespace disklens
