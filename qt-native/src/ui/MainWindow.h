#pragma once

#include "core/Win32FastIO.h"

#include <QMainWindow>
#include <vector>

class QButtonGroup;
class QLabel;
class QStackedWidget;
class QVBoxLayout;

namespace disklens {

class ExplorerView;
class StorageAnalyticsView;
class SearchAutomateView;
class DriveRepairView;

/**
 * DiskLens Pro Native Qt 6 MainWindow:
 *   - 248px precision dark industrial sidebar (4 primary workspaces + live volumes)
 *   - Unified top header with active context & CSV/Markdown/JSON report exporter (Ctrl+E)
 *   - Keyboard shortcuts: Alt+1..4 switch workspaces, Alt+S toggles Analyze Storage Mode,
 *     Alt+D toggles Dual-Pane File Manager.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void switchWorkspace(int index);
    void refreshVolumes();
    void exportCurrentFolderReport();

private:
    void buildSidebar(QWidget* host);
    void buildHeader(QWidget* host);
    void setupShortcuts();
    void rebuildVolumeCards();

    std::vector<VolumeSnapshot> volumes_;

    QButtonGroup* navGroup_ = nullptr;
    QVBoxLayout* volumesLayout_ = nullptr;
    QLabel* viewTitleLabel_ = nullptr;
    QLabel* statusHintLabel_ = nullptr;
    QStackedWidget* stack_ = nullptr;

    ExplorerView* explorerView_ = nullptr;
    StorageAnalyticsView* analyticsView_ = nullptr;
    SearchAutomateView* searchAutomateView_ = nullptr;
    DriveRepairView* repairView_ = nullptr;
};

} // namespace disklens
