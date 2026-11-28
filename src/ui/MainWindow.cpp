#include "ui/MainWindow.h"
#include "ui/dialogs/DeleteDialog.h"
#include "ui/dialogs/ExportDialog.h"
#include "app/SettingsManager.h"

#include <QApplication>
#include <QInputDialog>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDebug>
#include <QEvent>
#include <QFileDialog>
#include <QMouseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QLocale>
#include <QGuiApplication>
#include <algorithm>

namespace {
// v2.2: scan depth is NO LONGER a hardcoded constant here (was 4, 2 for
// network — too shallow; a C: scan only totalled 258 GB of 889 GB used).
// It lives in SettingsManager (default 20, clamp 1..50) and is changed
// from the toolbar spinbox below, which persists it.
constexpr int kSidebarMinWidth = 200;
constexpr int kDetailsMinWidth = 220;
constexpr int kCentreMinWidth = 320;
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle("DiskLens — Storage Analyzer");
    // Initial size only (resizable); no fixed size is set anywhere.
    resize(1100, 700);
    setMinimumSize(760, 480);

    setupUI();
    setupMenuBar();
    applyTheme();
    restoreWindowState();
    rebuildDrives();

    connect(&m_scanService, &ScanService::progressReported,
            this, &MainWindow::onScanProgress);
    connect(&m_scanService, &ScanService::scanCompleted,
            this, &MainWindow::onScanCompleted);
    // Route tool requests internally (the signal is also public so an
    // embedding caller can observe them). Without this self-connection
    // the sidebar/menu Tools entries would emit into nothing.
    connect(this, &MainWindow::toolRequested,
            this, &MainWindow::onToolRequested);
}

void MainWindow::setupMenuBar() {
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* exportAction = fileMenu->addAction("Export Scan Results...");
    exportAction->setShortcut(QKeySequence("Ctrl+E"));
    connect(exportAction, &QAction::triggered, this, &MainWindow::onExportTriggered);
    fileMenu->addSeparator();
    QAction* exitAction = fileMenu->addAction("E&xit");
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    QMenu* viewMenu = menuBar()->addMenu("&View");
    m_detailsToggleAction = viewMenu->addAction("Details Pane");
    m_detailsToggleAction->setCheckable(true);
    m_detailsToggleAction->setChecked(true);
    connect(m_detailsToggleAction, &QAction::toggled,
            this, &MainWindow::onDetailsPaneToggled);

    QMenu* toolsMenu = menuBar()->addMenu("&Tools");
    const QList<QPair<QString, QString>> tools = {
        {"tools", "All Tools"},
        {"duplicates", "Duplicate Finder"},
        {"large-files", "Large Files"},
        {"cleanup", "Cleanup Centre"},
        {"organise", "Organiser"},
        {"advanced-search", "Advanced Search"},
        {"templates", "Templates"},
    };
    for (const auto& tool : tools) {
        QAction* action = toolsMenu->addAction(tool.second);
        connect(action, &QAction::triggered, this, [this, tool] {
            emit toolRequested(tool.first);
        });
    }

    QMenu* helpMenu = menuBar()->addMenu("&Help");
    QAction* aboutAction = helpMenu->addAction("&About DiskLens");
    connect(aboutAction, &QAction::triggered, this, [this] {
        QMessageBox::about(this, "About DiskLens",
            QString("<h2>DiskLens %1</h2><p>Storage analyzer and file manager.</p>"
                    "<p>Native C++ / Qt Widgets.</p>")
                .arg(QCoreApplication::applicationVersion()));
    });
}

void MainWindow::setupUI() {
    auto centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    auto centralLayout = new QHBoxLayout(centralWidget);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);

    // ---- Left: sidebar (drives, quick access, tools) ----
    m_sidebar = new QWidget(this);
    m_sidebar->setObjectName("sidebarFrame");
    m_sidebar->setMinimumWidth(kSidebarMinWidth);
    auto sidebarOuter = new QVBoxLayout(m_sidebar);
    sidebarOuter->setContentsMargins(0, 0, 0, 0);
    sidebarOuter->setSpacing(0);
    // v2.3: the whole sidebar scrolls (vertical only). The drives list
    // already had its own scroll area, but Quick Access / Tools are a
    // fixed button stack — at short window heights they clipped with
    // no way to reach them. This outer scroll only engages when the
    // sidebar content is taller than the window; the drives area still
    // scrolls independently inside it.
    auto sidebarScroll = new QScrollArea(this);
    sidebarScroll->setWidgetResizable(true);
    sidebarScroll->setFrameShape(QFrame::NoFrame);
    sidebarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    sidebarOuter->addWidget(sidebarScroll);
    auto sidebarContent = new QWidget(sidebarScroll);
    auto sidebarLayout = new QVBoxLayout(sidebarContent);
    sidebarLayout->setContentsMargins(12, 16, 12, 16);
    sidebarLayout->setSpacing(8);

    auto logoLabel = new QLabel("DISKLENS", this);
    logoLabel->setObjectName("logoLabel");
    logoLabel->setAlignment(Qt::AlignCenter);
    // v2.3: hard minimum height — the 20 px bold label was clipped at
    // the top in the v2.2 screenshot (its height collapsed below the
    // font line height + 15 px QSS padding, ~57 px).
    logoLabel->setMinimumHeight(58);
    logoLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    sidebarLayout->addWidget(logoLabel);
    auto subLogo = new QLabel("STORAGE ANALYZER", this);
    subLogo->setAlignment(Qt::AlignCenter);
    subLogo->setProperty("class", "muted-text");
    sidebarLayout->addWidget(subLogo);

    auto drivesTitle = new QLabel("Drives", this);
    drivesTitle->setProperty("class", "heading-2");
    sidebarLayout->addWidget(drivesTitle);

    auto drivesScroll = new QScrollArea(this);
    drivesScroll->setWidgetResizable(true);
    drivesScroll->setFrameShape(QFrame::NoFrame);
    auto drivesContainer = new QWidget(drivesScroll);
    drivesContainer->setObjectName("drivesContainer"); // v2.3: dark QSS rule
    m_drivesLayout = new QVBoxLayout(drivesContainer);
    m_drivesLayout->setContentsMargins(0, 0, 0, 0);
    m_drivesLayout->setSpacing(8);
    drivesScroll->setWidget(drivesContainer);
    sidebarLayout->addWidget(drivesScroll, 1);

    auto refreshBtn = new QPushButton("Refresh Drives", this);
    refreshBtn->setProperty("class", "secondary-btn");
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshDrivesClicked);
    sidebarLayout->addWidget(refreshBtn);

    auto quickTitle = new QLabel("Quick Access", this);
    quickTitle->setProperty("class", "heading-2");
    sidebarLayout->addWidget(quickTitle);
    const QList<QPair<QStandardPaths::StandardLocation, QString>> quickAccess = {
        {QStandardPaths::HomeLocation, "Home"},
        {QStandardPaths::DocumentsLocation, "Documents"},
        {QStandardPaths::DownloadLocation, "Downloads"},
        {QStandardPaths::DesktopLocation, "Desktop"},
        {QStandardPaths::PicturesLocation, "Pictures"},
        {QStandardPaths::MusicLocation, "Music"},
        {QStandardPaths::MoviesLocation, "Videos"},
    };
    for (const auto& entry : quickAccess) {
        const QString path = QStandardPaths::writableLocation(entry.first);
        if (path.isEmpty() || !QDir(path).exists()) {
            continue;
        }
        auto btn = new QPushButton(entry.second, this);
        btn->setProperty("class", "sidebar-btn");
        btn->setToolTip(path);
        connect(btn, &QPushButton::clicked, this, [this, path] {
            onNavigateRequested(path);
        });
        sidebarLayout->addWidget(btn);
    }

    auto toolsTitle = new QLabel("Tools", this);
    toolsTitle->setProperty("class", "heading-2");
    sidebarLayout->addWidget(toolsTitle);
    const QList<QPair<QString, QString>> tools = {
        {"tools", "All Tools"},
        {"duplicates", "Duplicate Finder"},
        {"large-files", "Large Files"},
        {"cleanup", "Cleanup Centre"},
        {"organise", "Organiser"},
        {"advanced-search", "Advanced Search"},
        {"templates", "Templates"},
    };
    for (const auto& tool : tools) {
        auto btn = new QPushButton(tool.second, this);
        btn->setProperty("class", "sidebar-btn");
        connect(btn, &QPushButton::clicked, this, [this, tool] {
            emit toolRequested(tool.first);
        });
        sidebarLayout->addWidget(btn);
    }
    sidebarLayout->addStretch();
    auto footerLabel = new QLabel(QCoreApplication::applicationVersion(), this);
    footerLabel->setAlignment(Qt::AlignCenter);
    footerLabel->setProperty("class", "muted-text");
    sidebarLayout->addWidget(footerLabel);
    sidebarScroll->setWidget(sidebarContent);
    m_splitter->addWidget(m_sidebar);

    // ---- Centre: toolbar + stacked views ----
    auto centre = new QWidget(this);
    centre->setMinimumWidth(kCentreMinWidth);
    auto centreLayout = new QVBoxLayout(centre);
    centreLayout->setContentsMargins(0, 0, 0, 0);
    centreLayout->setSpacing(0);

    auto toolbar = new QToolBar(this);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    auto style = QApplication::style();
    m_backBtn = new QToolButton(this);
    m_backBtn->setIcon(style->standardIcon(QStyle::SP_ArrowBack));
    m_backBtn->setToolTip("Back");
    m_backBtn->setEnabled(false);
    // Navigation buttons are wired to m_browserView after it is created below.
    m_forwardBtn = new QToolButton(this);
    m_forwardBtn->setIcon(style->standardIcon(QStyle::SP_ArrowForward));
    m_forwardBtn->setToolTip("Forward");
    m_forwardBtn->setEnabled(false);
    m_upBtn = new QToolButton(this);
    m_upBtn->setIcon(style->standardIcon(QStyle::SP_ArrowUp));
    m_upBtn->setToolTip("Up one level");
    toolbar->addWidget(m_backBtn);
    toolbar->addWidget(m_forwardBtn);
    toolbar->addWidget(m_upBtn);
    toolbar->addSeparator();

    m_breadcrumbBar = new QWidget(this);
    // v2.3: the breadcrumb takes the slack so the toolbar fits a narrow
    // window instead of pushing the search box and Scan button out.
    m_breadcrumbBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_breadcrumbLayout = new QHBoxLayout(m_breadcrumbBar);
    m_breadcrumbLayout->setContentsMargins(0, 0, 0, 0);
    m_breadcrumbLayout->setSpacing(0);
    toolbar->addWidget(m_breadcrumbBar);
    toolbar->addSeparator();

    m_globalSearch = new QLineEdit(this);
    m_globalSearch->setPlaceholderText("Search in this folder...");
    m_globalSearch->setClearButtonEnabled(true);
    m_globalSearch->setMinimumWidth(140);
    m_globalSearch->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_globalSearch, &QLineEdit::textChanged,
            this, &MainWindow::onGlobalSearchChanged);
    toolbar->addWidget(m_globalSearch);
    toolbar->addSeparator();

    m_listBtn = new QToolButton(this);
    m_listBtn->setText("List");
    m_listBtn->setCheckable(true);
    m_listBtn->setChecked(true);
    m_gridBtn = new QToolButton(this);
    m_gridBtn->setText("Grid");
    m_gridBtn->setCheckable(true);
    m_treemapBtn = new QToolButton(this);
    m_treemapBtn->setText("Treemap");
    m_treemapBtn->setCheckable(true);
    auto viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(m_listBtn, 0);
    viewGroup->addButton(m_gridBtn, 1);
    viewGroup->addButton(m_treemapBtn, 2);
    connect(viewGroup, &QButtonGroup::idClicked, this, &MainWindow::onViewModeChanged);
    toolbar->addWidget(m_listBtn);
    toolbar->addWidget(m_gridBtn);
    toolbar->addWidget(m_treemapBtn);
    toolbar->addSeparator();

    // v2.2: visible scan settings, right next to the Scan button that
    // uses them. Depth 1..50 (SettingsManager clamps on read and write);
    // 20 is the new default, 50 is a full-depth scan. Deeper scans see
    // more of the drive but take longer — progress stays in the status
    // bar and the scan runs on its worker thread, so the UI does not
    // freeze. "Hidden" includes hidden/system folders, which hold a
    // large share of a system drive.
    toolbar->addWidget(new QLabel("Depth:", this));
    m_depthSpinBox = new QSpinBox(this);
    m_depthSpinBox->setRange(1, 50);
    // v2.3: minimum width fits "50" + the 16 px up/down buttons from
    // the QSS. In v2.2 it had no minimum width and showed "(" instead
    // of "20" — the spinbox was squeezed narrower than its content.
    m_depthSpinBox->setMinimumWidth(64);
    m_depthSpinBox->setValue(SettingsManager::instance().defaultScanDepth());
    m_depthSpinBox->setToolTip("Scan depth in folder levels (1-50). "
                               "Deeper = more complete sizes, slower scan. "
                               "Applies to the next scan.");
    connect(m_depthSpinBox, &QSpinBox::valueChanged, this, [](int depth) {
        SettingsManager::instance().setDefaultScanDepth(depth);
    });
    toolbar->addWidget(m_depthSpinBox);
    m_hiddenCheckBox = new QCheckBox("Hidden", this);
    m_hiddenCheckBox->setChecked(SettingsManager::instance().scanIncludeHidden());
    m_hiddenCheckBox->setToolTip("Include hidden and system folders in the scan. "
                                 "Applies to the next scan.");
    connect(m_hiddenCheckBox, &QCheckBox::toggled, this, [](bool include) {
        SettingsManager::instance().setScanIncludeHidden(include);
    });
    toolbar->addWidget(m_hiddenCheckBox);
    toolbar->addSeparator();

    auto scanBtn = new QPushButton("Scan", this);
    scanBtn->setProperty("class", "primary-btn");
    connect(scanBtn, &QPushButton::clicked, this, &MainWindow::onScanButtonClicked);
    toolbar->addWidget(scanBtn);
    auto exportBtn = new QPushButton("Export", this);
    exportBtn->setProperty("class", "secondary-btn");
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportTriggered);
    toolbar->addWidget(exportBtn);
    centreLayout->addWidget(toolbar);

    m_stackedWidget = new QStackedWidget(this);
    m_homeView = new HomeView(this);
    connect(m_homeView, &HomeView::scanRequested,
            this, &MainWindow::onDriveScanRequested);
    connect(m_homeView, &HomeView::openToolsRequested, this, [this] {
        emit toolRequested("duplicates"); // default tools landing target
    });
    connect(m_homeView, &HomeView::analyseFolderRequested,
            this, &MainWindow::onHomeAnalyseFolder);
    // v2.3: Home treemap right-click menu actions.
    connect(m_homeView, &HomeView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_homeView, &HomeView::navigateRequested,
            this, &MainWindow::onNavigateRequested);
    connect(m_homeView, &HomeView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    m_stackedWidget->addWidget(m_homeView);

    m_browserView = new BrowserView(this);
    connect(m_browserView, &BrowserView::currentPathChanged,
            this, &MainWindow::onBrowserPathChanged);
    connect(m_browserView, &BrowserView::selectionChanged,
            this, &MainWindow::onBrowserSelectionChanged);
    connect(m_browserView, &BrowserView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    connect(m_browserView, &BrowserView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_browserView, &BrowserView::navigateRequested,
            this, &MainWindow::onNavigateRequested);
    connect(m_browserView, &BrowserView::historyChanged,
            this, &MainWindow::onHistoryChanged);
    m_stackedWidget->addWidget(m_browserView);

    m_treemapView = new TreemapView(this);
    connect(m_treemapView, &TreemapView::nodeSelected,
            this, &MainWindow::onTreemapNodeSelected);
    connect(m_treemapView, &TreemapView::navigateRequested,
            this, &MainWindow::onNavigateRequested);
    connect(m_treemapView, &TreemapView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    // v2.3: treemap right-click menu actions.
    connect(m_treemapView, &TreemapView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    m_stackedWidget->addWidget(m_treemapView);

    // Centre pages 3-5: Tools, Cleanup, Organiser (template editor).
    m_toolsView = new ToolsView(this);
    connect(m_toolsView, &ToolsView::toolSelected,
            this, &MainWindow::onToolRequested);
    m_stackedWidget->addWidget(m_toolsView);

    m_cleanupView = new CleanupView(this);
    connect(m_cleanupView, &CleanupView::moveToTrashRequested,
            this, &MainWindow::onCleanupTrashRequested);
    connect(m_cleanupView, &CleanupView::deletePermanentlyRequested,
            this, &MainWindow::onCleanupDeleteRequested);
    // v2.3: Cleanup tree right-click menu actions.
    connect(m_cleanupView, &CleanupView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_cleanupView, &CleanupView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    m_stackedWidget->addWidget(m_cleanupView);

    m_organizerView = new OrganizerView(this);
    m_stackedWidget->addWidget(m_organizerView);

    // Centre pages 6-9 (v2.2): dedicated results pages for the tools
    // that used to dead-end on the generic ToolsView menu page.
    // Each view only emits open/delete/back signals; MainWindow owns
    // the guarded delete and the open action, as with the Browser.
    m_largeFilesView = new LargeFilesView(this);
    connect(m_largeFilesView, &LargeFilesView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_largeFilesView, &LargeFilesView::deleteFileRequested,
            this, &MainWindow::performDelete);
    // v2.3: right-click menu actions + batch (tick-and-select) actions.
    connect(m_largeFilesView, &LargeFilesView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    connect(m_largeFilesView, &LargeFilesView::batchTrashRequested,
            this, &MainWindow::onBatchTrashRequested);
    connect(m_largeFilesView, &LargeFilesView::batchDeleteRequested,
            this, &MainWindow::onBatchDeleteRequested);
    connect(m_largeFilesView, &LargeFilesView::backRequested, this, [this] {
        showTool("tools");
    });
    m_stackedWidget->addWidget(m_largeFilesView);

    m_duplicatesView = new DuplicatesView(this);
    connect(m_duplicatesView, &DuplicatesView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_duplicatesView, &DuplicatesView::deleteFileRequested,
            this, &MainWindow::performDelete);
    // v2.3: right-click menu actions + batch (tick-and-select) actions.
    connect(m_duplicatesView, &DuplicatesView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    connect(m_duplicatesView, &DuplicatesView::batchTrashRequested,
            this, &MainWindow::onBatchTrashRequested);
    connect(m_duplicatesView, &DuplicatesView::batchDeleteRequested,
            this, &MainWindow::onBatchDeleteRequested);
    connect(m_duplicatesView, &DuplicatesView::backRequested, this, [this] {
        showTool("tools");
    });
    m_stackedWidget->addWidget(m_duplicatesView);

    m_advancedSearchView = new AdvancedSearchView(this);
    connect(m_advancedSearchView, &AdvancedSearchView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_advancedSearchView, &AdvancedSearchView::deleteFileRequested,
            this, &MainWindow::performDelete);
    // v2.3: right-click menu actions + batch (tick-and-select) actions.
    connect(m_advancedSearchView, &AdvancedSearchView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    connect(m_advancedSearchView, &AdvancedSearchView::batchTrashRequested,
            this, &MainWindow::onBatchTrashRequested);
    connect(m_advancedSearchView, &AdvancedSearchView::batchDeleteRequested,
            this, &MainWindow::onBatchDeleteRequested);
    connect(m_advancedSearchView, &AdvancedSearchView::backRequested, this, [this] {
        showTool("tools");
    });
    m_stackedWidget->addWidget(m_advancedSearchView);

    m_oldFilesView = new OldFilesView(this);
    connect(m_oldFilesView, &OldFilesView::openFileRequested,
            this, &MainWindow::onOpenFileRequested);
    connect(m_oldFilesView, &OldFilesView::deleteFileRequested,
            this, &MainWindow::performDelete);
    // v2.3: right-click menu actions + batch (tick-and-select) actions.
    connect(m_oldFilesView, &OldFilesView::itemActionRequested,
            this, &MainWindow::onBrowserItemAction);
    connect(m_oldFilesView, &OldFilesView::batchTrashRequested,
            this, &MainWindow::onBatchTrashRequested);
    connect(m_oldFilesView, &OldFilesView::batchDeleteRequested,
            this, &MainWindow::onBatchDeleteRequested);
    connect(m_oldFilesView, &OldFilesView::backRequested, this, [this] {
        showTool("tools");
    });
    m_stackedWidget->addWidget(m_oldFilesView);

    centreLayout->addWidget(m_stackedWidget, 1);
    m_splitter->addWidget(centre);

    // Wire navigation buttons now that m_browserView exists.
    connect(m_backBtn, &QToolButton::clicked, m_browserView, &BrowserView::goBack);
    connect(m_forwardBtn, &QToolButton::clicked, m_browserView, &BrowserView::goForward);
    connect(m_upBtn, &QToolButton::clicked, m_browserView, &BrowserView::goUp);

    // ---- Right: Details pane ----
    m_detailsPane = new DetailsPane(this);
    m_detailsPane->setObjectName("detailsPane"); // v2.3: dark QSS rule
    m_detailsPane->setMinimumWidth(kDetailsMinWidth);
    connect(m_detailsPane, &DetailsPane::actionRequested,
            this, &MainWindow::onDetailsAction);
    m_splitter->addWidget(m_detailsPane);

    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setStretchFactor(2, 0);
    m_splitter->setCollapsible(0, false);
    m_splitter->setCollapsible(1, false);
    m_splitter->setCollapsible(2, true);
    centralLayout->addWidget(m_splitter);

    // Status bar: non-modal scan progress + scan-finished messages.
    m_scanStatusLabel = new QLabel("Ready", this);
    statusBar()->addWidget(m_scanStatusLabel, 1);
    // v2.3: determinate during a scan (range 0..1000, see startScan /
    // onScanProgress), wide enough to read the amount text, stretched
    // in the status bar. No maximum width — the old 220 px cap clipped
    // the text.
    m_scanProgressBar = new QProgressBar(this);
    m_scanProgressBar->setRange(0, 0);
    m_scanProgressBar->setTextVisible(false);
    m_scanProgressBar->setVisible(false);
    m_scanProgressBar->setMinimumWidth(300);
    statusBar()->addPermanentWidget(m_scanProgressBar, 1);

    setCentrePage(0);
    rebuildBreadcrumb(QString());
}

void MainWindow::applyTheme() {
    // v2.2: the v2.1 build ran light, not dark, because the resource
    // path was wrong (see resources.qrc: without an alias the resource
    // is :/styles/styles/dark_theme.qss, not :/styles/dark_theme.qss).
    // Try the embedded resource first, then a copy beside the exe
    // (build-windows.bat copies styles/dark_theme.qss there), and say
    // so VISIBLY if neither works — a qDebug line alone is invisible
    // to the user, which is how the light build shipped unnoticed.
    QString styleSheet;
    QFile resourceFile(":/styles/dark_theme.qss");
    if (resourceFile.open(QFile::ReadOnly | QFile::Text)) {
        styleSheet = QLatin1String(resourceFile.readAll());
        resourceFile.close();
    } else {
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList fallbacks = {
            appDir + "/styles/dark_theme.qss",
            appDir + "/dark_theme.qss",
            QDir::currentPath() + "/styles/dark_theme.qss",
        };
        for (const QString& path : fallbacks) {
            QFile diskFile(path);
            if (diskFile.open(QFile::ReadOnly | QFile::Text)) {
                styleSheet = QLatin1String(diskFile.readAll());
                diskFile.close();
                qWarning() << "Dark theme loaded from disk fallback:" << path
                           << "(not from resources — check resources.qrc)";
                break;
            }
        }
    }
    if (!styleSheet.isEmpty()) {
        qApp->setStyleSheet(styleSheet);
    } else {
        qWarning() << "Warning: could not open dark_theme.qss from "
                      "resources or from disk — running with the default theme.";
        statusBar()->showMessage(
            "Warning: dark theme file not found — running with the default light theme.",
            15000);
    }
}

void MainWindow::rebuildDrives() {
    QLayoutItem* child = nullptr;
    while ((child = m_drivesLayout->takeAt(0)) != nullptr) {
        delete child->widget();
        delete child;
    }

    const QVector<VolumeInfo> volumes = m_volumeService.getMountedVolumes();
    if (volumes.isEmpty()) {
        auto empty = new QLabel("No drives found.", this);
        empty->setProperty("class", "muted-text");
        m_drivesLayout->addWidget(empty);
        return;
    }
    for (const VolumeInfo& vol : volumes) {
        if (!vol.isReady) {
            continue;
        }
        auto card = new QFrame(this);
        card->setProperty("class", "card");
        // v2.2: the whole card is clickable. In v2.1 only the small
        // "Scan" button did anything — clicking the card, its name, its
        // bar or its info line did nothing at all. The QSS already has a
        // QFrame.card:hover state; the pointing-hand cursor + tooltip
        // make the affordance visible, and eventFilter() (installed on
        // the card and its non-button children below) routes the click
        // to onDriveCardClicked(). The Scan button is deliberately NOT
        // filtered, so it keeps scanning instead of navigating.
        card->setCursor(Qt::PointingHandCursor);
        card->setProperty("drivePath", vol.path);
        card->setToolTip(QString("Open %1 — click to browse it").arg(vol.path));
        auto cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(10, 8, 10, 8);
        cardLayout->setSpacing(4);

        const QString label = vol.label.isEmpty() ? vol.path : vol.label;
        auto nameLabel = new QLabel(QString("%1 (%2)").arg(label, vol.path), this);
        nameLabel->setWordWrap(true);
        nameLabel->setCursor(Qt::PointingHandCursor);
        cardLayout->addWidget(nameLabel);

        auto bar = new QProgressBar(this);
        bar->setRange(0, 1000);
        qint64 used = vol.usedBytes;
        qint64 total = vol.totalBytes;
        if (total <= 0) {
            // Derive from free when total is missing; never divide by zero.
            total = vol.freeBytes + vol.usedBytes;
        }
        if (total <= 0) {
            bar->setValue(0);
        } else {
            double fraction = static_cast<double>(used) / static_cast<double>(total);
            fraction = std::clamp(fraction, 0.0, 1.0);
            bar->setValue(static_cast<int>(fraction * 1000.0));
        }
        bar->setTextVisible(false);
        bar->setCursor(Qt::PointingHandCursor);
        cardLayout->addWidget(bar);

        auto infoLabel = new QLabel(
            QString("%1 used of %2 — %3 free").arg(formatBytes(used), formatBytes(total),
                                                  formatBytes(vol.freeBytes)), this);
        infoLabel->setProperty("class", "muted-text");
        infoLabel->setWordWrap(true);
        infoLabel->setCursor(Qt::PointingHandCursor);
        cardLayout->addWidget(infoLabel);

        auto scanBtn = new QPushButton("Scan", this);
        scanBtn->setProperty("class", "primary-btn");
        const QString path = vol.path;
        connect(scanBtn, &QPushButton::clicked, this, [this, path] {
            onDriveScanRequested(path);
        });
        cardLayout->addWidget(scanBtn);

        // Clicks land on the child under the mouse, not the frame, so
        // the filter must be installed on the card and on each
        // non-button child. The Scan button keeps its own click.
        card->installEventFilter(this);
        nameLabel->installEventFilter(this);
        bar->installEventFilter(this);
        infoLabel->installEventFilter(this);

        m_drivesLayout->addWidget(card);
    }
    m_drivesLayout->addStretch();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            const QString path = watched->property("drivePath").toString();
            if (!path.isEmpty()) {
                onDriveCardClicked(path);
                return true;
            }
            // Children carry no property themselves; fall back to the
            // parent card (the filter is only ever installed on a drive
            // card or one of its non-button children).
            if (auto* widget = qobject_cast<QWidget*>(watched)) {
                if (auto* parent = widget->parentWidget()) {
                    const QString parentPath = parent->property("drivePath").toString();
                    if (!parentPath.isEmpty()) {
                        onDriveCardClicked(parentPath);
                        return true;
                    }
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onDriveCardClicked(const QString& drivePath) {
    if (drivePath.isEmpty()) {
        return;
    }
    // If this drive is already scanned, open the Browser at it.
    // Otherwise a click has to scan it first — browsing needs a scan
    // tree, and silently doing nothing (the v2.1 behaviour) is the bug.
    auto result = m_scanService.getScanResult();
    if (result && QDir::cleanPath(result->getPath()) == QDir::cleanPath(drivePath)) {
        onNavigateRequested(drivePath);
        return;
    }
    statusBar()->showMessage(QString("Scanning %1 — click the drive again to browse it when the scan finishes.").arg(drivePath), 8000);
    onDriveScanRequested(drivePath);
}

void MainWindow::rebuildBreadcrumb(const QString& path) {
    QLayoutItem* child = nullptr;
    while ((child = m_breadcrumbLayout->takeAt(0)) != nullptr) {
        delete child->widget();
        delete child;
    }
    if (path.isEmpty()) {
        auto homeBtn = new QPushButton("Home", this);
        homeBtn->setFlat(true);
        connect(homeBtn, &QPushButton::clicked, this, [this] { setCentrePage(0); });
        m_breadcrumbLayout->addWidget(homeBtn);
        m_breadcrumbLayout->addStretch();
        return;
    }

    const QString clean = QDir::cleanPath(path);
    const QStringList segments = clean.split('/', Qt::SkipEmptyParts);
    QString accumulated;
    const bool isAbsolute = clean.startsWith('/');
    const bool isWindowsRoot = segments.size() > 0 && segments[0].endsWith(':');
    if (isAbsolute) {
        accumulated = "/";
        auto rootBtn = new QPushButton("/", this);
        rootBtn->setFlat(true);
        connect(rootBtn, &QPushButton::clicked, this, [this] { onBreadcrumbClicked("/"); });
        m_breadcrumbLayout->addWidget(rootBtn);
    }
    for (int i = 0; i < segments.size(); ++i) {
        if (i > 0 || isAbsolute) {
            auto sep = new QLabel("/", this);
            sep->setProperty("class", "muted-text");
            m_breadcrumbLayout->addWidget(sep);
        }
        if (isWindowsRoot && i == 0) {
            accumulated = segments[0] + "/";
        } else if (accumulated == "/") {
            accumulated += segments[i];
        } else if (accumulated.isEmpty()) {
            accumulated = segments[i];
        } else {
            accumulated += "/" + segments[i];
        }
        const QString segmentPath = accumulated;
        auto btn = new QPushButton(segments[i], this);
        btn->setFlat(true);
        connect(btn, &QPushButton::clicked, this, [this, segmentPath] {
            onBreadcrumbClicked(segmentPath);
        });
        m_breadcrumbLayout->addWidget(btn);
    }
    m_breadcrumbLayout->addStretch();
}

void MainWindow::setCentrePage(int index) {
    m_stackedWidget->setCurrentIndex(index);
    m_listBtn->setChecked(index == 1 && !m_gridBtn->isChecked());
    if (index == 2) {
        m_treemapBtn->setChecked(true);
    }
}

void MainWindow::onViewModeChanged(int mode) {
    if (mode == 2) {
        setCentrePage(2);
        return;
    }
    setCentrePage(1);
    m_browserView->setViewMode(mode);
}

void MainWindow::onGlobalSearchChanged(const QString& text) {
    if (m_stackedWidget->currentIndex() != 1) {
        setCentrePage(1);
        m_listBtn->setChecked(true);
    }
    m_browserView->setFilter(text);
}

void MainWindow::onBreadcrumbClicked(const QString& path) {
    onNavigateRequested(path);
}

void MainWindow::onNavigateRequested(const QString& path) {
    if (path.isEmpty()) {
        setCentrePage(0);
        return;
    }
    setCentrePage(1);
    m_browserView->navigateToPath(path);
    m_currentPath = path;
    rebuildBreadcrumb(path);
}

void MainWindow::onBrowserPathChanged(const QString& path) {
    m_currentPath = path;
    rebuildBreadcrumb(path);
}

void MainWindow::onBrowserSelectionChanged(const QString& path) {
    if (path.isEmpty()) {
        m_detailsPane->clear();
        return;
    }
    // Resolve the selected node from the current folder's children.
    std::shared_ptr<FileSystemNode> selected;
    if (auto folder = m_browserView->currentFolder()) {
        for (const auto& child : folder->getChildren()) {
            if (child && child->getPath() == path) {
                selected = child;
                break;
            }
        }
    }
    if (selected) {
        m_detailsPane->setNode(selected);
    } else {
        m_detailsPane->clear();
    }
}

void MainWindow::onTreemapNodeSelected(std::shared_ptr<FileSystemNode> node) {
    if (node) {
        m_detailsPane->setNode(node);
    }
}

void MainWindow::onHomeAnalyseFolder(const QString& path) {
    emit itemActionRequested("analyse", path);
    Q_UNUSED(path);
    showTool("analyse-folder");
}

void MainWindow::onOpenFileRequested(const QString& path) {
    if (!path.isEmpty()) {
        m_shell.openFile(path);
    }
}

void MainWindow::onBrowserItemAction(const QString& action, const QString& path) {
    if (action == "open") {
        onOpenFileRequested(path);
        return;
    }
    if (action == "delete") {
        performDelete(path);
        return;
    }
    if (action == "rename") {
        const QFileInfo info(path);
        bool ok = false;
        const QString newName = QInputDialog::getText(this, "Rename",
            QString("New name for %1:").arg(info.fileName()),
            QLineEdit::Normal, info.fileName(), &ok);
        if (ok && !newName.isEmpty() && newName != info.fileName()) {
            if (!m_fileOps.renameFile(path, newName)) {
                statusBar()->showMessage(m_fileOps.lastError(), 8000);
            }
        }
        return;
    }
    if (action == "organise" || action == "duplicates" || action == "cleanup"
        || action == "analyse" || action == "large-files") {
        showTool(action);
        return;
    }
    emit itemActionRequested(action, path);
}

void MainWindow::onDetailsAction(const QString& action, const QString& path) {
    if (action == "open") {
        if (auto node = m_detailsPane->node()) {
            if (node->isDirectory()) {
                onNavigateRequested(path);
                return;
            }
        }
        onOpenFileRequested(path);
        return;
    }
    // Details-pane actions share the browser's handling.
    onBrowserItemAction(action, path);
}

void MainWindow::onScanButtonClicked() {
    QString target = m_currentPath;
    if (target.isEmpty()) {
        target = m_lastScanRoot;
    }
    if (target.isEmpty()) {
        const QVector<VolumeInfo> volumes = m_volumeService.getMountedVolumes();
        for (const VolumeInfo& vol : volumes) {
            if (vol.isReady) {
                target = vol.path;
                break;
            }
        }
    }
    if (target.isEmpty()) {
        statusBar()->showMessage("No drive available to scan.", 5000);
        return;
    }
    onDriveScanRequested(target);
}

void MainWindow::onDriveScanRequested(const QString& drivePath) {
    if (drivePath.isEmpty()) {
        return;
    }
    if (m_scanService.isScanning()) {
        statusBar()->showMessage("A scan is already in progress.", 5000);
        return;
    }
    emit scanRequested(drivePath);
    startScan(drivePath);
}

void MainWindow::startScan(const QString& path) {
    m_lastScanRoot = path;
    const bool isNetwork = m_shell.isNetworkPath(path);
    // v2.2: depth comes from SettingsManager (toolbar spinbox), not a
    // hardcoded constant. Network drives use the (lower) network depth.
    const int depth = isNetwork ? SettingsManager::instance().networkScanDepth()
                                : SettingsManager::instance().defaultScanDepth();
    if (m_depthSpinBox) {
        m_depthSpinBox->setEnabled(false);
    }
    if (m_hiddenCheckBox) {
        m_hiddenCheckBox->setEnabled(false);
    }
    m_scanStatusLabel->setText(QString("Scanning %1... (depth %2)").arg(path).arg(depth));
    // v2.3: determinate progress — the drive total for this scan root,
    // from VolumeService (longest matching mount wins, so a subfolder
    // scan still gets its drive's total). 0 = no volume matched (e.g.
    // a network path): the bar stays indeterminate, as before.
    m_scanTotalBytes = 0;
    {
        const QString cleanRoot = QDir::cleanPath(path);
        qint64 bestLen = -1;
        for (const VolumeInfo& vol : m_volumeService.getMountedVolumes()) {
            if (!vol.isReady || vol.totalBytes <= 0) {
                continue;
            }
            const QString vpath = QDir::cleanPath(vol.path);
            QString prefix = vpath;
            if (!prefix.endsWith('/')) {
                prefix += '/';
            }
            if ((cleanRoot == vpath || cleanRoot.startsWith(prefix))
                && vpath.length() > bestLen) {
                bestLen = vpath.length();
                m_scanTotalBytes = vol.totalBytes;
            }
        }
    }
    m_scanProgressBar->setVisible(true);
    if (m_scanTotalBytes > 0) {
        m_scanProgressBar->setRange(0, 1000);
        m_scanProgressBar->setValue(0);
        m_scanProgressBar->setTextVisible(true);
        m_scanProgressBar->setFormat(
            QString("0 of %1 (0.0%) • 0 files").arg(formatBytes(m_scanTotalBytes)));
    } else {
        m_scanProgressBar->setRange(0, 0);
        m_scanProgressBar->setTextVisible(false);
    }
    if (isNetwork) {
        statusBar()->showMessage("Network drive detected — reduced-depth scan.", 5000);
    }
    m_scanService.startScan(path, depth);
}

void MainWindow::onScanProgress(const QString& currentPath, qint64 filesScanned, qint64 bytesScanned) {
    QFileInfo info(currentPath);
    QString snippet = info.fileName();
    if (snippet.isEmpty()) {
        snippet = currentPath;
    }
    if (snippet.length() > 30) {
        snippet = snippet.left(27) + "...";
    }
    m_scanStatusLabel->setText(QString("Indexing: %1 | %2 files (%3)")
                                   .arg(snippet)
                                   .arg(filesScanned)
                                   .arg(formatBytes(bytesScanned)));
    // v2.3: the bar shows the amount scanned against the drive total.
    // bytesScanned counts only files reached so far, so the fraction is
    // a lower bound on drive usage, not a share of the scan — that is
    // what the text says ("X of Y").
    if (m_scanTotalBytes > 0) {
        const double fraction = std::clamp(
            static_cast<double>(bytesScanned) / static_cast<double>(m_scanTotalBytes),
            0.0, 1.0);
        m_scanProgressBar->setValue(static_cast<int>(fraction * 1000.0));
        m_scanProgressBar->setFormat(
            QString("%1 of %2 (%3%) • %4 files")
                .arg(formatBytes(bytesScanned), formatBytes(m_scanTotalBytes),
                     QString::number(fraction * 100.0, 'f', 1),
                     QLocale().toString(filesScanned)));
    }
}

void MainWindow::onScanCompleted(bool success) {
    if (m_depthSpinBox) {
        m_depthSpinBox->setEnabled(true);
    }
    if (m_hiddenCheckBox) {
        m_hiddenCheckBox->setEnabled(true);
    }
    if (!success) {
        m_scanProgressBar->setVisible(false);
        m_scanStatusLabel->setText("Scan interrupted or failed.");
        statusBar()->showMessage("Scan interrupted or failed.", 8000);
        return;
    }
    auto result = m_scanService.getScanResult();
    if (!result) {
        m_scanProgressBar->setVisible(false);
        m_scanStatusLabel->setText("Scan finished with no result.");
        statusBar()->showMessage("Scan finished with no result.", 8000);
        return;
    }
    m_homeView->setScanResult(result);
    m_browserView->setRoot(result);
    m_treemapView->setScanResult(result);
    m_toolsView->setScanResult(result);
    m_cleanupView->setScanResult(result);
    m_largeFilesView->setScanResult(result);
    m_duplicatesView->setScanResult(result);
    m_advancedSearchView->setScanResult(result);
    m_oldFilesView->setScanResult(result);
    m_organizerView->setRootPath(m_lastScanRoot);
    // The scan root itself must never be deletable via the guarded
    // delete/trash paths while it is the active scan root.
    m_fileOps.setProtectedRoot(m_lastScanRoot);
    m_shell.setProtectedRoot(m_lastScanRoot);

    // v2.2: a partial scan must never be presented as a complete total.
    // Skipped entries = depth-pruned directories, symlinks, hidden
    // (when excluded) / ignored entries, non-regular files. A
    // permission-denied directory is NOT counted here — QDirIterator
    // cannot detect it, so it still looks empty (see ScanService).
    const qint64 skipped = m_scanService.getSkippedCount();
    m_homeView->setPartialScanNotice(skipped);
    QString finished = QString("Scan finished: %1 files, %2 folders, %3.")
                           .arg(m_scanService.getFilesCount())
                           .arg(m_scanService.getFoldersCount())
                           .arg(formatBytes(result->getSize()));
    if (skipped > 0) {
        finished += QString(" PARTIAL SCAN: %1 entries not fully scanned "
                            "(depth limit / skipped) — totals are lower bounds. "
                            "Raise the scan depth and rescan.")
                        .arg(skipped);
    }
    m_scanStatusLabel->setText(finished);
    statusBar()->showMessage(skipped > 0 ? "Scan finished (partial — see status bar)."
                                         : "Scan finished.", 8000);
    // v2.3: leave the bar full with the finished totals for a few
    // seconds before hiding it, so the result stays visible. The
    // single-shot checks isScanning() so a new scan started inside
    // those 5 s is never hidden mid-scan. The bar shows the short form
    // (the status label above carries the full text incl. the partial
    // warning, which is too long for the bar).
    const QString finishedShort =
        QString("Scan finished: %1 files, %2 folders, %3")
            .arg(QLocale().toString(m_scanService.getFilesCount()))
            .arg(QLocale().toString(m_scanService.getFoldersCount()))
            .arg(formatBytes(result->getSize()));
    m_scanProgressBar->setRange(0, 1000);
    m_scanProgressBar->setValue(1000);
    m_scanProgressBar->setTextVisible(true);
    m_scanProgressBar->setFormat(finishedShort);
    m_scanProgressBar->setVisible(true);
    QTimer::singleShot(5000, this, [this] {
        if (!m_scanService.isScanning()) {
            m_scanProgressBar->setVisible(false);
        }
    });

    // v2.2: land on Home after a scan. The donut, by-type breakdown and
    // treemap live there — the whole point of the redesign is seeing
    // where the space goes first, not a bare file list. The user stays
    // one click from List / Treemap via the toolbar buttons.
    setCentrePage(0);
}

void MainWindow::onExportTriggered() {
    auto result = m_scanService.getScanResult();
    if (!result) {
        statusBar()->showMessage("Scan a drive first before exporting.", 5000);
        return;
    }
    emit exportRequested();
    ExportDialog dialog(result, this);
    dialog.exec();
}

void MainWindow::showTool(const QString& toolId) {
    // v2.2: every Tools menu entry now opens a working dedicated page.
    // Before this, only cleanup (page 4) and organise/templates
    // (page 5) did; duplicates, large-files, advanced-search,
    // old-unused and analyse-folder all just landed on the generic
    // ToolsView menu page (page 3) — which is why only Cleanup Centre
    // felt like a working tool. Each results view (re-)runs its check
    // on the current scan root when opened, so the numbers are never
    // stale from a previous scan; with no scan loaded the view says
    // "Scan a drive first." instead of showing an empty page.
    if (toolId == "organise" || toolId == "templates") {
        setCentrePage(5); // OrganizerView (template editor)
    } else if (toolId == "cleanup") {
        setCentrePage(4); // CleanupView
    } else if (toolId == "large-files") {
        setCentrePage(6); // LargeFilesView
        m_largeFilesView->showResults();
    } else if (toolId == "duplicates") {
        setCentrePage(7); // DuplicatesView
        m_duplicatesView->showResults();
    } else if (toolId == "advanced-search") {
        setCentrePage(8); // AdvancedSearchView (criteria form; user runs it)
    } else if (toolId == "old-unused") {
        setCentrePage(9); // OldFilesView
        m_oldFilesView->showResults();
    } else if (toolId == "analyse-folder") {
        // Not a page: pick a folder and scan it with the normal scan
        // flow (lands on Home with the visualisation when it finishes).
        const QString dir = QFileDialog::getExistingDirectory(
            this, "Analyse Folder",
            m_lastScanRoot.isEmpty() ? QDir::homePath() : m_lastScanRoot);
        if (!dir.isEmpty()) {
            onDriveScanRequested(dir);
        }
    } else {
        setCentrePage(3); // ToolsView (menu) — "tools" and unknown ids
    }
}

void MainWindow::onToolRequested(const QString& toolId) {
    showTool(toolId);
}

void MainWindow::performDelete(const QString& path) {
    if (path.isEmpty()) {
        return;
    }
    const DeleteAction action = DeleteDialog::ask(this, path);
    bool ok = false;
    QString message;
    switch (action) {
    case DeleteAction::MoveToTrash:
        ok = m_fileOps.moveToTrash(path);
        message = ok ? "Moved to Recycle Bin." : m_fileOps.lastError();
        break;
    case DeleteAction::PermanentDelete:
        // Guarded service only — never QDir::removeRecursively() here.
        ok = m_fileOps.deletePermanently(path);
        message = ok ? "Deleted permanently." : m_fileOps.lastError();
        break;
    case DeleteAction::Cancelled:
        return;
    }
    statusBar()->showMessage(message.isEmpty() ? "Delete failed." : message, 8000);
    if (ok) {
        // The in-memory scan tree is now stale for this path; a rescan
        // is the honest refresh (see QA_REPORT.md, known limitation).
        m_scanStatusLabel->setText("Item deleted — rescan to refresh the tree.");
    }
}

void MainWindow::onBatchTrashRequested(const QStringList& paths) {
    performBatchDelete(paths, DeleteAction::MoveToTrash);
}

void MainWindow::onBatchDeleteRequested(const QStringList& paths) {
    performBatchDelete(paths, DeleteAction::PermanentDelete);
}

void MainWindow::performBatchDelete(const QStringList& paths, DeleteAction action) {
    if (paths.isEmpty()) {
        return;
    }
    // One confirmation for the whole batch (never one dialog per file).
    // The dialog totals the batch size from the live filesystem; a file
    // that vanished since the scan simply contributes 0.
    qint64 totalBytes = 0;
    for (const QString& path : paths) {
        totalBytes += QFileInfo(path).size();
    }
    const DeleteAction chosen = DeleteDialog::askBatch(this, paths, totalBytes, action);
    if (chosen == DeleteAction::Cancelled) {
        return;
    }
    // Guarded service only — never QDir::removeRecursively() here. The
    // P0 guard (root / home / symlink refusal, protected scan root)
    // applies per file, exactly as for single deletes.
    int done = 0;
    int failed = 0;
    QString firstError;
    for (const QString& path : paths) {
        const bool ok = (chosen == DeleteAction::MoveToTrash)
                            ? m_fileOps.moveToTrash(path)
                            : m_fileOps.deletePermanently(path);
        if (ok) {
            ++done;
        } else {
            ++failed;
            if (firstError.isEmpty()) {
                firstError = m_fileOps.lastError();
            }
        }
    }
    const QString summary = (chosen == DeleteAction::MoveToTrash)
        ? QString("Moved %1 file(s) to Recycle Bin").arg(done)
        : QString("Deleted %1 file(s) permanently").arg(done);
    QString message = summary;
    if (failed > 0) {
        message += QString(", %1 failed").arg(failed);
        if (!firstError.isEmpty()) {
            message += QString(" — %1").arg(firstError);
        }
    }
    statusBar()->showMessage(message, 10000);
    m_scanStatusLabel->setText(message + " — rescan to refresh the tree.");
}

void MainWindow::onCleanupTrashRequested(const QStringList& paths) {
    int done = 0;
    for (const QString& path : paths) {
        if (m_fileOps.moveToTrash(path)) {
            ++done;
        }
    }
    statusBar()->showMessage(QString("Moved %1 of %2 items to Recycle Bin.")
                                 .arg(done).arg(paths.size()), 8000);
}

void MainWindow::onCleanupDeleteRequested(const QStringList& paths) {
    // One DeleteDialog per path: the permanent choice must never be
    // taken silently for a batch.
    for (const QString& path : paths) {
        performDelete(path);
    }
}

void MainWindow::onRefreshDrivesClicked() {
    rebuildDrives();
}

void MainWindow::onDetailsPaneToggled(bool visible) {
    m_detailsPane->setVisible(visible);
}

void MainWindow::onHistoryChanged() {
    m_backBtn->setEnabled(m_browserView->canGoBack());
    m_forwardBtn->setEnabled(m_browserView->canGoForward());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_scanService.isScanning()) {
        // Do not cancel silently and do not block close with a modal loop
        // here: ask once, then honour the answer.
        auto reply = QMessageBox::question(this, "Scan in progress",
            "A scan is in progress. Stop the scan and close?",
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_scanService.cancelScan();
    }
    saveWindowState();
    event->accept();
}

void MainWindow::saveWindowState() {
    QSettings settings("DiskLens", "DiskLens");
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue("window/state", saveState());
    settings.setValue("window/splitter", m_splitter->saveState());
    settings.setValue("scan/lastPath", m_lastScanRoot);
}

void MainWindow::restoreWindowState() {
    QSettings settings("DiskLens", "DiskLens");
    const QByteArray geometry = settings.value("window/geometry").toByteArray();
    const QByteArray state = settings.value("window/state").toByteArray();
    const QByteArray splitterState = settings.value("window/splitter").toByteArray();
    m_lastScanRoot = settings.value("scan/lastPath").toString();

    bool restoredOnScreen = false;
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
        // Off-screen check: the restored frame must intersect at least one
        // screen's available geometry, otherwise fall back to a default.
        const QRect frame = frameGeometry();
        for (QScreen* screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().intersects(frame)) {
                restoredOnScreen = true;
                break;
            }
        }
    }
    if (!restoredOnScreen) {
        resize(1100, 700);
        move(40, 40);
    }
    if (!state.isEmpty()) {
        restoreState(state);
    }
    if (!splitterState.isEmpty()) {
        m_splitter->restoreState(splitterState);
    }
}

QString MainWindow::formatBytes(qint64 bytes) {
    if (bytes < 0) {
        bytes = 0;
    }
    double size = static_cast<double>(bytes);
    const QStringList units = {"B", "KB", "MB", "GB", "TB", "PB"};
    int u = 0;
    while (size >= 1024.0 && u < units.size() - 1) {
        size /= 1024.0;
        ++u;
    }
    return QString::number(size, 'f', u > 0 ? 1 : 0) + " " + units[u];
}
