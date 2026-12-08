#pragma once

#include "core/DuplicateAndSearchEngine.h"
#include "core/FileSystemNode.h"
#include "core/Win32FastIO.h"

#include <QFutureWatcher>
#include <QWidget>
#include <atomic>
#include <memory>
#include <vector>

class QLabel;
class QPushButton;
class QTabWidget;
class QTreeWidget;

namespace disklens {

class TreemapWidget;

struct DeepAnalyticsResult {
    std::shared_ptr<FSNode> tree;
    std::vector<CategorySummary> categories;
    std::vector<std::shared_ptr<FSNode>> largeFiles;
    std::vector<DuplicateGroup> duplicates;
    FastOpStats scanStats;
};

/**
 * Storage Analytics Workspace:
 *   - Space Map (interactive squarified TreemapWidget with breadcrumb drill-down)
 *   - File Types distribution
 *   - Top Large Files
 *   - Exact SHA-256 Duplicate Finder with safe duplicate cleanup
 */
class StorageAnalyticsView : public QWidget {
    Q_OBJECT

public:
    explicit StorageAnalyticsView(QWidget* parent = nullptr);
    ~StorageAnalyticsView() override;

    void setTargetPath(const QString& path);
    void runDeepAnalysis();
    std::shared_ptr<FSNode> deepTree() const { return fullTree_; }

signals:
    void statusMessage(const QString& message);
    void deepTreeReady(const std::shared_ptr<FSNode>& tree);

private slots:
    void onAnalysisFinished();
    void onTreemapNodeActivated(const std::shared_ptr<FSNode>& node);
    void onDeleteSelectedDuplicate();

private:
    void populateTables(const DeepAnalyticsResult& res);

    QString targetPath_;
    std::shared_ptr<FSNode> fullTree_;
    std::vector<std::shared_ptr<FSNode>> treemapStack_;

    std::atomic<bool> cancelFlag_{false};
    QFutureWatcher<DeepAnalyticsResult> watcher_;

    QLabel* headerSummary_ = nullptr;
    QPushButton* analyzeBtn_ = nullptr;
    QPushButton* treemapBackBtn_ = nullptr;
    QLabel* treemapPathLabel_ = nullptr;

    QTabWidget* tabs_ = nullptr;
    TreemapWidget* treemap_ = nullptr;
    QTreeWidget* typesTable_ = nullptr;
    QTreeWidget* largeFilesTable_ = nullptr;
    QTreeWidget* duplicatesTable_ = nullptr;
    QPushButton* deleteDupBtn_ = nullptr;
};

} // namespace disklens
