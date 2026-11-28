#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "ui/views/HomeView.h"
#include "ui/views/BrowserView.h"
#include "ui/views/TreemapView.h"
#include "ui/views/ToolsView.h"
#include "ui/views/CleanupView.h"
#include "ui/views/OrganizerView.h"
#include "ui/widgets/DetailsPane.h"
#include "core/services/ScanService.h"
#include "core/services/VolumeService.h"
#include "core/services/FileOperationService.h"
#include "platform/ShellIntegrationService.h"

#include <QMainWindow>
#include <QStackedWidget>
#include <QSplitter>
#include <QToolButton>
#include <QLineEdit>
#include <QProgressBar>
#include <QLabel>
#include <QVBoxLayout>
#include <memory>

// File-manager shell: 3-pane QSplitter (sidebar | centre | Details pane).
// The sidebar lists drives (VolumeService, used/free bars), Quick Access
// locations, and Tools entries. Tools are NOT implemented here: each Tools
// entry only emits toolRequested(toolId) for the coordinator to route to
// the Tools views. Likewise Details-pane and Browser actions are emitted
// as itemActionRequested(), except "open", which is handled locally via
// ShellIntegrationService.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

signals:
    void scanRequested(const QString& path);
    void exportRequested();
    void toolRequested(const QString& toolId);
    void itemActionRequested(const QString& action, const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onScanButtonClicked();
    void onDriveScanRequested(const QString& drivePath);
    void onScanProgress(const QString& currentPath, qint64 filesScanned, qint64 bytesScanned);
    void onScanCompleted(bool success);
    void onExportTriggered();
    void onViewModeChanged(int mode);
    void onGlobalSearchChanged(const QString& text);
    void onBreadcrumbClicked(const QString& path);
    void onBrowserPathChanged(const QString& path);
    void onBrowserSelectionChanged(const QString& path);
    void onBrowserItemAction(const QString& action, const QString& path);
    void onDetailsAction(const QString& action, const QString& path);
    void onOpenFileRequested(const QString& path);
    void onNavigateRequested(const QString& path);
    void onTreemapNodeSelected(std::shared_ptr<FileSystemNode> node);
    void onHomeAnalyseFolder(const QString& path);
    void onRefreshDrivesClicked();
    void onDetailsPaneToggled(bool visible);
    void onHistoryChanged();
    void onToolRequested(const QString& toolId);
    void onCleanupTrashRequested(const QStringList& paths);
    void onCleanupDeleteRequested(const QStringList& paths);

private:
    void setupUI();
    void setupMenuBar();
    void applyTheme();
    void rebuildDrives();
    void rebuildBreadcrumb(const QString& path);
    void setCentrePage(int index);
    void startScan(const QString& path);
    void showTool(const QString& toolId);
    // Shows DeleteDialog for one path and performs the chosen action
    // via the guarded FileOperationService (never direct remove).
    void performDelete(const QString& path);
    void saveWindowState();
    void restoreWindowState();
    static QString formatBytes(qint64 bytes);

    QSplitter* m_splitter = nullptr;
    QWidget* m_sidebar = nullptr;
    QVBoxLayout* m_drivesLayout = nullptr;
    QStackedWidget* m_stackedWidget = nullptr;
    QWidget* m_breadcrumbBar = nullptr;
    QHBoxLayout* m_breadcrumbLayout = nullptr;
    QLineEdit* m_globalSearch = nullptr;
    QToolButton* m_backBtn = nullptr;
    QToolButton* m_forwardBtn = nullptr;
    QToolButton* m_upBtn = nullptr;
    QToolButton* m_listBtn = nullptr;
    QToolButton* m_gridBtn = nullptr;
    QToolButton* m_treemapBtn = nullptr;
    QAction* m_detailsToggleAction = nullptr;

    HomeView* m_homeView = nullptr;
    BrowserView* m_browserView = nullptr;
    TreemapView* m_treemapView = nullptr;
    ToolsView* m_toolsView = nullptr;
    CleanupView* m_cleanupView = nullptr;
    OrganizerView* m_organizerView = nullptr;
    DetailsPane* m_detailsPane = nullptr;

    QProgressBar* m_scanProgressBar = nullptr;
    QLabel* m_scanStatusLabel = nullptr;

    ScanService m_scanService;
    VolumeService m_volumeService;
    FileOperationService m_fileOps;
    ShellIntegrationService m_shell;

    QString m_lastScanRoot;
    QString m_currentPath;
};

#endif // MAINWINDOW_H
