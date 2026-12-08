#include "MainWindow.h"
#include "core/ByteFormatter.h"
#include "ui/views/DriveRepairView.h"
#include "ui/views/ExplorerView.h"
#include "ui/views/SearchAutomateView.h"
#include "ui/views/StorageAnalyticsView.h"

#include <QButtonGroup>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringConverter>
#include <QTextStream>
#include <QVBoxLayout>

namespace disklens {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {

    setWindowTitle(QStringLiteral("DiskLens Pro — Native Win32/Qt6 Developer File Manager & Drive Repair"));
    resize(1420, 880);
    setMinimumSize(1024, 680);

    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("RootCanvas"));
    auto* rootH = new QHBoxLayout(central);
    rootH->setContentsMargins(0, 0, 0, 0);
    rootH->setSpacing(0);

    // ── Left 248px Industrial Sidebar ──
    auto* sidebar = new QFrame(central);
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setFixedWidth(248);
    buildSidebar(sidebar);
    rootH->addWidget(sidebar);

    // ── Right Main Workspace Column ──
    auto* rightCol = new QWidget(central);
    auto* rightV = new QVBoxLayout(rightCol);
    rightV->setContentsMargins(0, 0, 0, 0);
    rightV->setSpacing(0);

    auto* topBar = new QFrame(rightCol);
    topBar->setObjectName(QStringLiteral("TopBar"));
    topBar->setFixedHeight(52);
    buildHeader(topBar);
    rightV->addWidget(topBar);

    stack_ = new QStackedWidget(rightCol);
    explorerView_ = new ExplorerView(stack_);
    analyticsView_ = new StorageAnalyticsView(stack_);
    searchAutomateView_ = new SearchAutomateView(stack_);
    repairView_ = new DriveRepairView(stack_);

    stack_->addWidget(explorerView_);
    stack_->addWidget(analyticsView_);
    stack_->addWidget(searchAutomateView_);
    stack_->addWidget(repairView_);
    rightV->addWidget(stack_, 1);

    rootH->addWidget(rightCol, 1);
    setCentralWidget(central);

    // Wire cross-view synchronization
    connect(explorerView_, &ExplorerView::activeFolderChanged, this,
            [this](const QString& path, const std::shared_ptr<FSNode>& folder) {
                analyticsView_->setTargetPath(path);
                searchAutomateView_->setActiveFolder(path, folder);
            });
    connect(analyticsView_, &StorageAnalyticsView::deepTreeReady,
            searchAutomateView_, &SearchAutomateView::setIndexedRoot);
    connect(searchAutomateView_, &SearchAutomateView::folderMutated, this, [this]() {
        if (!explorerView_->activePath().isEmpty()) {
            explorerView_->navigatePrimary(explorerView_->activePath());
        }
    });

    auto showStatus = [this](const QString& msg) {
        statusBar()->showMessage(msg, 6000);
        statusHintLabel_->setText(msg);
    };
    connect(explorerView_, &ExplorerView::statusMessage, this, showStatus);
    connect(analyticsView_, &StorageAnalyticsView::statusMessage, this, showStatus);
    connect(searchAutomateView_, &SearchAutomateView::statusMessage, this, showStatus);
    connect(repairView_, &DriveRepairView::statusMessage, this, showStatus);

    setupShortcuts();

    QSettings settings(QStringLiteral("DiskLensPro"), QStringLiteral("NativeQt6"));
    if (settings.contains(QStringLiteral("geometry"))) {
        restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
    }

    refreshVolumes();
    switchWorkspace(0);
}

MainWindow::~MainWindow() {
    QSettings settings(QStringLiteral("DiskLensPro"), QStringLiteral("NativeQt6"));
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
}

void MainWindow::buildSidebar(QWidget* host) {
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(14, 16, 14, 14);
    layout->setSpacing(6);

    auto* brand = new QLabel(QStringLiteral("DiskLens Pro"), host);
    brand->setObjectName(QStringLiteral("BrandTitle"));
    layout->addWidget(brand);

    auto* sub = new QLabel(QStringLiteral("WIN32 MFT / IOCP ENGINE"), host);
    sub->setObjectName(QStringLiteral("BrandSubtitle"));
    layout->addWidget(sub);

    auto* navHdr = new QLabel(QStringLiteral("WORKSPACES"), host);
    navHdr->setObjectName(QStringLiteral("SectionHeading"));
    layout->addWidget(navHdr);

    navGroup_ = new QButtonGroup(this);
    navGroup_->setExclusive(true);

    auto addNav = [&](const QString& text, int id) {
        auto* btn = new QPushButton(text, host);
        btn->setProperty("class", "NavButton");
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        navGroup_->addButton(btn, id);
        layout->addWidget(btn);
    };

    addNav(QStringLiteral("File Manager          Alt+1"), 0);
    addNav(QStringLiteral("Storage Analytics     Alt+2"), 1);
    addNav(QStringLiteral("Search & Automate     Alt+3"), 2);
    addNav(QStringLiteral("Drive Repair (15)     Alt+4"), 3);

    connect(navGroup_, &QButtonGroup::idClicked, this, &MainWindow::switchWorkspace);

    auto* volHeaderRow = new QHBoxLayout();
    auto* volHdr = new QLabel(QStringLiteral("MOUNTED VOLUMES"), host);
    volHdr->setObjectName(QStringLiteral("SectionHeading"));
    volHeaderRow->addWidget(volHdr);
    volHeaderRow->addStretch(1);

    auto* refVolBtn = new QPushButton(QStringLiteral("Refresh"), host);
    refVolBtn->setStyleSheet("padding: 2px 8px; font-size: 11px;");
    connect(refVolBtn, &QPushButton::clicked, this, &MainWindow::refreshVolumes);
    volHeaderRow->addWidget(refVolBtn);
    layout->addLayout(volHeaderRow);

    auto* volContainer = new QWidget(host);
    volumesLayout_ = new QVBoxLayout(volContainer);
    volumesLayout_->setContentsMargins(0, 0, 0, 0);
    volumesLayout_->setSpacing(8);
    layout->addWidget(volContainer);

    layout->addStretch(1);

    auto* footer = new QLabel(QStringLiteral("Qt 6 C++20 | \\\\?\\ Long Paths\nAlt+S: Usage Bars | Alt+D: Split"), host);
    footer->setProperty("class", "MutedText");
    footer->setStyleSheet("font-family: 'Cascadia Mono', monospace; font-size: 11px;");
    layout->addWidget(footer);
}

void MainWindow::buildHeader(QWidget* host) {
    auto* layout = new QHBoxLayout(host);
    layout->setContentsMargins(16, 0, 16, 0);
    layout->setSpacing(12);

    viewTitleLabel_ = new QLabel(QStringLiteral("File Manager"), host);
    viewTitleLabel_->setObjectName(QStringLiteral("ViewTitle"));
    layout->addWidget(viewTitleLabel_);

    statusHintLabel_ = new QLabel(QStringLiteral("Ready"), host);
    statusHintLabel_->setProperty("class", "MutedText");
    layout->addWidget(statusHintLabel_, 1);

    auto* exportBtn = new QPushButton(QStringLiteral("Export Report (Ctrl+E)"), host);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::exportCurrentFolderReport);
    layout->addWidget(exportBtn);
}

void MainWindow::setupShortcuts() {
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+1")), this), &QShortcut::activated, this, [this]() { switchWorkspace(0); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+2")), this), &QShortcut::activated, this, [this]() { switchWorkspace(1); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+3")), this), &QShortcut::activated, this, [this]() { switchWorkspace(2); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+4")), this), &QShortcut::activated, this, [this]() { switchWorkspace(3); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+S")), this), &QShortcut::activated, this, [this]() { explorerView_->toggleAnalyzeStorage(); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Alt+D")), this), &QShortcut::activated, this, [this]() { explorerView_->toggleDualPane(); });
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+E")), this), &QShortcut::activated, this, &MainWindow::exportCurrentFolderReport);
}

void MainWindow::switchWorkspace(int index) {
    if (index < 0 || index >= stack_->count()) return;
    stack_->setCurrentIndex(index);
    if (auto* btn = navGroup_->button(index)) btn->setChecked(true);

    switch (index) {
        case 0: viewTitleLabel_->setText(QStringLiteral("Developer File Manager")); break;
        case 1: viewTitleLabel_->setText(QStringLiteral("Storage Analytics & SHA-256 Duplicates")); break;
        case 2: viewTitleLabel_->setText(QStringLiteral("MFT Search, Organizer & Templates")); break;
        case 3: viewTitleLabel_->setText(QStringLiteral("Low-Level Windows Disk & Drive Repair")); break;
    }
}

void MainWindow::refreshVolumes() {
    volumes_ = Win32FastIO::enumerateVolumes();
    explorerView_->setVolumes(volumes_);
    repairView_->setVolumes(volumes_);
    rebuildVolumeCards();

    if (explorerView_->activePath().isEmpty()) {
        const QString startDir = !volumes_.empty()
            ? QString::fromStdString(volumes_[0].rootPath)
            : QDir::homePath();
        explorerView_->navigatePrimary(startDir);
    }
}

void MainWindow::rebuildVolumeCards() {
    while (QLayoutItem* item = volumesLayout_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    for (const auto& vol : volumes_) {
        auto* card = new QFrame(this);
        card->setObjectName(QStringLiteral("PanelCard"));
        auto* vLayout = new QVBoxLayout(card);
        vLayout->setContentsMargins(10, 8, 10, 8);
        vLayout->setSpacing(4);

        auto* top = new QHBoxLayout();
        auto* btn = new QPushButton(QStringLiteral("%1  %2")
            .arg(QString::fromStdString(vol.letter))
            .arg(QString::fromStdString(vol.label)), card);
        btn->setStyleSheet("text-align: left; border: none; background: transparent; padding: 0; font-weight: 600;");
        btn->setCursor(Qt::PointingHandCursor);
        const QString rootP = QString::fromStdString(vol.rootPath);
        connect(btn, &QPushButton::clicked, this, [this, rootP]() {
            switchWorkspace(0);
            explorerView_->navigatePrimary(rootP);
        });
        top->addWidget(btn, 1);

        if (vol.dirtyBitSet) {
            auto* dirty = new QLabel(QStringLiteral("DIRTY"), card);
            dirty->setStyleSheet("color: #F87171; font-size: 10px; font-weight: 700;");
            top->addWidget(dirty);
        }
        vLayout->addLayout(top);

        auto* bar = new QProgressBar(card);
        bar->setTextVisible(false);
        bar->setRange(0, 100);
        int pct = vol.capacityBytes > 0
            ? static_cast<int>((static_cast<double>(vol.usedBytes) / static_cast<double>(vol.capacityBytes)) * 100.0)
            : 0;
        bar->setValue(pct);
        vLayout->addWidget(bar);

        auto* meta = new QLabel(QStringLiteral("%1 / %2  (%3)")
            .arg(QString::fromStdString(formatBytes(vol.usedBytes)))
            .arg(QString::fromStdString(formatBytes(vol.capacityBytes)))
            .arg(QString::fromStdString(vol.fileSystem)), card);
        meta->setStyleSheet("font-family: 'Cascadia Mono', monospace; font-size: 10px; color: #8B95A5;");
        vLayout->addWidget(meta);

        volumesLayout_->addWidget(card);
    }
}

void MainWindow::exportCurrentFolderReport() {
    auto folder = explorerView_->activeFolder();
    if (!folder) return;

    QString savePath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export Folder Storage Usage Report"),
        QStringLiteral("disklens_usage_report.csv"),
        QStringLiteral("CSV Spreadsheet (*.csv);;Markdown Report (*.md)"));
    if (savePath.isEmpty()) return;

    QFile file(savePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Could not open %1").arg(savePath));
        return;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);

    const auto rows = computeFolderUsage(folder, FolderSortColumn::Size, false);
    if (savePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        out << "# DiskLens Pro Storage Usage Report\n\n"
            << "- **Folder:** `" << QString::fromStdString(folder->path) << "`\n"
            << "- **Total Size:** " << QString::fromStdString(formatBytes(folder->size)) << "\n\n"
            << "| Name | Type | Size | Share % | Items |\n"
            << "|---|---|---:|---:|---:|\n";
        for (const auto& r : rows) {
            out << "| " << QString::fromStdString(r.node->name)
                << " | " << (r.node->isDir ? "Folder" : "File")
                << " | " << QString::fromStdString(r.formattedSize.text)
                << " | " << QString::number(r.shareOfParentPct, 'f', 2) << "%"
                << " | " << r.node->fileCount << " |\n";
        }
    } else {
        out << "Name,Type,SizeFormatted,SizeBytes,SharePercent,Files,Folders,FullPath\n";
        for (const auto& r : rows) {
            QString safeName = QString::fromStdString(r.node->name).replace('"', QStringLiteral("\"\""));
            QString safePath = QString::fromStdString(r.node->path).replace('"', QStringLiteral("\"\""));
            out << '"' << safeName << "\","
                << (r.node->isDir ? "Folder" : "File") << ','
                << '"' << QString::fromStdString(r.formattedSize.text) << "\","
                << r.bytes << ','
                << QString::number(r.shareOfParentPct, 'f', 2) << ','
                << r.node->fileCount << ','
                << r.node->folderCount << ','
                << '"' << safePath << "\"\n";
        }
    }
    file.close();
    statusBar()->showMessage(QStringLiteral("Exported storage report to %1").arg(savePath), 5000);
}

} // namespace disklens
