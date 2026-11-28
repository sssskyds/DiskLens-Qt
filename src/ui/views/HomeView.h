#ifndef HOMEVIEW_H
#define HOMEVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/FileTypeService.h"
#include "ui/widgets/DonutChartWidget.h"
#include "ui/widgets/TreemapWidget.h"
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <memory>

// "Understand Your Drive": by-type breakdown, age/freshness buckets,
// health and clutter signals, and an embedded Space Map treemap.
// No tools grid: tools live in the sidebar / Tools menu, reached via the
// small "Open Tools" link, which only emits openToolsRequested().
class HomeView : public QWidget {
    Q_OBJECT
public:
    explicit HomeView(QWidget* parent = nullptr);
    ~HomeView() override = default;

    void setScanResult(std::shared_ptr<FileSystemNode> root);
    // v2.2: call after setScanResult() when the scan skipped entries
    // (depth-pruned directories, symlinks, hidden/ignored entries).
    // 0 clears the notice. The summary line then says the totals are
    // lower bounds instead of presenting a partial total as the drive
    // total. Permission-denied directories cannot be detected by the
    // scanner (see ScanService), so they are NOT counted here — the
    // notice can only cover what the scanner knows it skipped.
    void setPartialScanNotice(qint64 skippedCount);
    void clear();

signals:
    void scanRequested(const QString& path);
    void openToolsRequested();
    void analyseFolderRequested(const QString& path);
    // v2.3: embedded treemap right-click menu — same actions as the
    // Browser menu, routed to MainWindow::onBrowserItemAction. Open is
    // split: a folder navigates, a file opens.
    void openFileRequested(const QString& path);
    void navigateRequested(const QString& path);
    void itemActionRequested(const QString& action, const QString& path);

private slots:
    void onCategoryHovered(const QString& categoryName, qint64 size, double percentage);
    void onTreemapNodeClicked(std::shared_ptr<FileSystemNode> node);
    void onTreemapContextMenu(const QPoint& pos);

private:
    void setupUI();
    void refreshStats();
    static QString formatBytes(qint64 bytes);
    static void collectFiles(std::shared_ptr<FileSystemNode> root,
                             QVector<std::shared_ptr<FileSystemNode>>& files,
                             QVector<std::shared_ptr<FileSystemNode>>& folders);

    FileTypeService m_fileTypeService;
    std::shared_ptr<FileSystemNode> m_root;
    qint64 m_partialSkipped = 0;

    DonutChartWidget* m_donut = nullptr;
    TreemapWidget* m_treemap = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_typeLabel = nullptr;
    QLabel* m_ageLabel = nullptr;
    QLabel* m_healthLabel = nullptr;
    QLabel* m_hoverLabel = nullptr;
    QPushButton* m_toolsLink = nullptr;
};

#endif // HOMEVIEW_H
