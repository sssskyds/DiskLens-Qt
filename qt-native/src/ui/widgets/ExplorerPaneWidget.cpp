#include "ExplorerPaneWidget.h"
#include "core/ByteFormatter.h"
#include "ui/delegates/DiskUsageBarDelegate.h"
#include "ui/models/FolderUsageModel.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <filesystem>

namespace fs = std::filesystem;

namespace disklens {

ExplorerPaneWidget::ExplorerPaneWidget(const QString& paneLabel, QWidget* parent)
    : QWidget(parent), paneLabel_(paneLabel) {

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(6);

    // ── Row 1: Drive selector, Up, Refresh, Path Jump, Instant Filter ──
    auto* navRow = new QHBoxLayout();
    navRow->setSpacing(6);

    auto* badge = new QLabel(paneLabel_, this);
    badge->setProperty("class", "MonoValue");
    badge->setStyleSheet("color: #60A5FA; font-weight: 700; padding: 0 4px;");
    navRow->addWidget(badge);

    driveCombo_ = new QComboBox(this);
    driveCombo_->setMinimumWidth(110);
    connect(driveCombo_, QOverload<int>::of(&QComboBox::activated), this, [this](int idx) {
        QString rootPath = driveCombo_->itemData(idx).toString();
        if (!rootPath.isEmpty()) navigateTo(rootPath);
    });
    navRow->addWidget(driveCombo_);

    upBtn_ = new QPushButton(QStringLiteral("Up"), this);
    connect(upBtn_, &QPushButton::clicked, this, &ExplorerPaneWidget::onNavigateUp);
    navRow->addWidget(upBtn_);

    refreshBtn_ = new QPushButton(QStringLiteral("Refresh"), this);
    connect(refreshBtn_, &QPushButton::clicked, this, &ExplorerPaneWidget::refresh);
    navRow->addWidget(refreshBtn_);

    pathInput_ = new QLineEdit(this);
    pathInput_->setPlaceholderText(QStringLiteral("Enter path (supports \\\\?\\ long paths) and press Enter..."));
    connect(pathInput_, &QLineEdit::returnPressed, this, [this]() {
        const QString target = pathInput_->text().trimmed();
        if (!target.isEmpty()) navigateTo(target);
    });
    navRow->addWidget(pathInput_, 3);

    filterInput_ = new QLineEdit(this);
    filterInput_->setPlaceholderText(QStringLiteral("Filter folder..."));
    filterInput_->setClearButtonEnabled(true);
    navRow->addWidget(filterInput_, 1);

    rootLayout->addLayout(navRow);

    // ── Row 2: Clickable Breadcrumbs + High-Speed Action Bar ──
    auto* actionRow = new QHBoxLayout();
    actionRow->setSpacing(6);

    auto* crumbContainer = new QWidget(this);
    breadcrumbLayout_ = new QHBoxLayout(crumbContainer);
    breadcrumbLayout_->setContentsMargins(0, 0, 0, 0);
    breadcrumbLayout_->setSpacing(2);
    actionRow->addWidget(crumbContainer, 1);

    auto* newFolderBtn = new QPushButton(QStringLiteral("New Folder"), this);
    connect(newFolderBtn, &QPushButton::clicked, this, &ExplorerPaneWidget::onCreateFolder);
    actionRow->addWidget(newFolderBtn);

    auto* renameBtn = new QPushButton(QStringLiteral("Rename"), this);
    connect(renameBtn, &QPushButton::clicked, this, &ExplorerPaneWidget::onRenameSelected);
    actionRow->addWidget(renameBtn);

    copyBtn_ = new QPushButton(QStringLiteral("Fast Copy ->"), this);
    connect(copyBtn_, &QPushButton::clicked, this, &ExplorerPaneWidget::onCopyToOtherPane);
    actionRow->addWidget(copyBtn_);

    deleteBtn_ = new QPushButton(QStringLiteral("Fast Delete"), this);
    deleteBtn_->setObjectName(QStringLiteral("DangerButton"));
    connect(deleteBtn_, &QPushButton::clicked, this, &ExplorerPaneWidget::onFastDeleteSelected);
    actionRow->addWidget(deleteBtn_);

    purgeBtn_ = new QPushButton(QStringLiteral("Purge Artifacts"), this);
    purgeBtn_->setObjectName(QStringLiteral("AmberButton"));
    connect(purgeBtn_, &QPushButton::clicked, this, &ExplorerPaneWidget::onPurgeDevArtifacts);
    actionRow->addWidget(purgeBtn_);

    rootLayout->addLayout(actionRow);

    // ── Row 3: Live Folder Storage Usage Strip (shown when Analyze Storage Mode is ON) ──
    usageStrip_ = new QFrame(this);
    usageStrip_->setObjectName(QStringLiteral("UsageSummaryStrip"));
    auto* stripLayout = new QHBoxLayout(usageStrip_);
    stripLayout->setContentsMargins(10, 6, 10, 6);
    stripLayout->setSpacing(18);

    usageTotalLabel_ = new QLabel(QStringLiteral("Folder Usage: --"), usageStrip_);
    usageTotalLabel_->setProperty("class", "MonoValue");
    usageTotalLabel_->setStyleSheet("color: #93C5FD; font-weight: 600;");
    stripLayout->addWidget(usageTotalLabel_);

    usageTopLabel_ = new QLabel(QStringLiteral("Largest: --"), usageStrip_);
    usageTopLabel_->setProperty("class", "MutedText");
    stripLayout->addWidget(usageTopLabel_);

    usageArtifactsLabel_ = new QLabel(QStringLiteral("Dev Artifacts: 0 B"), usageStrip_);
    usageArtifactsLabel_->setStyleSheet("color: #FBBF24; font-family: 'Cascadia Mono', monospace; font-size: 12px;");
    stripLayout->addWidget(usageArtifactsLabel_);

    stripLayout->addStretch(1);

    usageEngineLabel_ = new QLabel(QStringLiteral("Ready"), usageStrip_);
    usageEngineLabel_->setProperty("class", "MutedText");
    stripLayout->addWidget(usageEngineLabel_);

    rootLayout->addWidget(usageStrip_);

    // ── Row 4: Virtualized High-Speed QTreeView ──
    model_ = new FolderUsageModel(this);
    barDelegate_ = new DiskUsageBarDelegate(this);

    treeView_ = new QTreeView(this);
    treeView_->setModel(model_);
    treeView_->setRootIsDecorated(false);
    treeView_->setItemsExpandable(false);
    treeView_->setUniformRowHeights(true);
    treeView_->setAlternatingRowColors(true);
    treeView_->setSortingEnabled(true);
    treeView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->header()->setStretchLastSection(false);
    treeView_->header()->setSortIndicatorShown(true);

    configureColumns();
    rootLayout->addWidget(treeView_, 1);

    connect(filterInput_, &QLineEdit::textChanged, model_, &FolderUsageModel::setFilterText);
    connect(treeView_, &QTreeView::doubleClicked, this, &ExplorerPaneWidget::onItemDoubleClicked);
    connect(treeView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &ExplorerPaneWidget::onSelectionChanged);
    connect(&scanWatcher_, &QFutureWatcher<PaneScanResult>::finished,
            this, &ExplorerPaneWidget::onScanFinished);
}

ExplorerPaneWidget::~ExplorerPaneWidget() {
    cancelScan_.store(true);
    if (scanWatcher_.isRunning()) {
        scanWatcher_.waitForFinished();
    }
}

void ExplorerPaneWidget::configureColumns() {
    auto* header = treeView_->header();
    if (analyzeStorageMode_) {
        treeView_->setItemDelegateForColumn(FolderUsageModel::ColUsageBar, barDelegate_);
        header->setSectionResizeMode(0, QHeaderView::Stretch);
        header->setSectionResizeMode(1, QHeaderView::Interactive);
        header->setSectionResizeMode(2, QHeaderView::Interactive);
        header->setSectionResizeMode(3, QHeaderView::Interactive);
        header->setSectionResizeMode(4, QHeaderView::Interactive);
        header->setSectionResizeMode(5, QHeaderView::Interactive);
        treeView_->setColumnWidth(1, 195);
        treeView_->setColumnWidth(2, 105);
        treeView_->setColumnWidth(3, 95);
        treeView_->setColumnWidth(4, 72);
        treeView_->setColumnWidth(5, 132);
    } else {
        treeView_->setItemDelegateForColumn(1, nullptr);
        header->setSectionResizeMode(0, QHeaderView::Stretch);
        header->setSectionResizeMode(1, QHeaderView::Interactive);
        header->setSectionResizeMode(2, QHeaderView::Interactive);
        header->setSectionResizeMode(3, QHeaderView::Interactive);
        header->setSectionResizeMode(4, QHeaderView::Interactive);
        treeView_->setColumnWidth(1, 105);
        treeView_->setColumnWidth(2, 95);
        treeView_->setColumnWidth(3, 72);
        treeView_->setColumnWidth(4, 132);
    }
}

void ExplorerPaneWidget::setVolumes(const std::vector<VolumeSnapshot>& volumes) {
    driveCombo_->blockSignals(true);
    driveCombo_->clear();
    for (const auto& v : volumes) {
        QString label = QStringLiteral("%1 (%2)")
            .arg(QString::fromStdString(v.letter))
            .arg(QString::fromStdString(v.label));
        driveCombo_->addItem(label, QString::fromStdString(v.rootPath));
    }
    driveCombo_->blockSignals(false);
}

void ExplorerPaneWidget::setAnalyzeStorageMode(bool enabled) {
    if (analyzeStorageMode_ == enabled) return;
    analyzeStorageMode_ = enabled;
    model_->setAnalyzeStorageMode(enabled);
    usageStrip_->setVisible(enabled);
    configureColumns();
    if (!currentPath_.isEmpty()) {
        refresh();
    }
}

bool ExplorerPaneWidget::analyzeStorageMode() const {
    return analyzeStorageMode_;
}

void ExplorerPaneWidget::navigateTo(const QString& dirPath) {
    QString clean = QDir::toNativeSeparators(dirPath.trimmed());
    if (clean.isEmpty()) return;

    currentPath_ = clean;
    pathInput_->setText(clean);
    rebuildBreadcrumbs();
    refresh();
}

void ExplorerPaneWidget::refresh() {
    if (currentPath_.isEmpty()) return;

    // Cancel any in-flight scan before launching the next parallel Win32/POSIX scan
    cancelScan_.store(true);
    if (scanWatcher_.isRunning()) {
        scanWatcher_.waitForFinished();
    }
    cancelScan_.store(false);
    const uint64_t gen = ++scanGeneration_;

    const std::string targetPath = currentPath_.toStdString();
    const bool analyze = analyzeStorageMode_;
    usageEngineLabel_->setText(analyze
        ? QStringLiteral("Analyzing parallel folder usage...")
        : QStringLiteral("Listing directory..."));

    auto future = QtConcurrent::run([this, targetPath, analyze, gen]() -> PaneScanResult {
        ScanOptions opts;
        opts.analyzeStorageRecursively = analyze;
        opts.buildFullTree = false;
        opts.includeHidden = true;

        PaneScanResult res;
        res.generation = gen;
        res.root = Win32FastIO::scanDirectory(targetPath, opts, cancelScan_, &res.stats);
        return res;
    });

    scanWatcher_.setFuture(future);
}

void ExplorerPaneWidget::onScanFinished() {
    const PaneScanResult res = scanWatcher_.result();
    if (res.generation != scanGeneration_ || !res.root) return;

    currentFolder_ = res.root;
    model_->setFolder(currentFolder_);
    configureColumns();
    updateUsageSummaryStrip(&res.stats);

    emit pathChanged(currentPath_, currentFolder_);
    emit statusMessage(QStringLiteral("%1: %2 items analyzed in %3 ms (%4)")
        .arg(currentPath_)
        .arg(res.stats.itemsProcessed)
        .arg(QString::number(res.stats.elapsedMs, 'f', 1))
        .arg(QString::fromStdString(res.stats.enginePath)));
}

void ExplorerPaneWidget::updateUsageSummaryStrip(const FastOpStats* stats) {
    if (!currentFolder_) return;
    usageTotalLabel_->setText(QStringLiteral("Folder Usage: %1  (%2 files, %3 dirs)")
        .arg(QString::fromStdString(formatBytes(currentFolder_->size)))
        .arg(currentFolder_->fileCount)
        .arg(currentFolder_->folderCount));

    uint64_t artifactBytes = 0;
    std::shared_ptr<FSNode> biggest;
    for (const auto& c : currentFolder_->children) {
        if (!biggest || c->size > biggest->size) biggest = c;
        if (c->artifactKind != DevArtifactKind::None) artifactBytes += c->size;
    }

    if (biggest && biggest->size > 0) {
        usageTopLabel_->setText(QStringLiteral("Largest: %1 (%2)")
            .arg(QString::fromStdString(biggest->name))
            .arg(QString::fromStdString(formatBytes(biggest->size))));
    } else {
        usageTopLabel_->setText(QStringLiteral("Largest: --"));
    }

    usageArtifactsLabel_->setText(QStringLiteral("Dev Artifacts: %1")
        .arg(QString::fromStdString(formatBytes(artifactBytes))));
    purgeBtn_->setEnabled(artifactBytes > 0);

    if (stats) {
        usageEngineLabel_->setText(QStringLiteral("%1 ms | %2")
            .arg(QString::number(stats->elapsedMs, 'f', 1))
            .arg(QString::fromStdString(stats->enginePath)));
    }
}

void ExplorerPaneWidget::rebuildBreadcrumbs() {
    while (QLayoutItem* item = breadcrumbLayout_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    QString normalized = QDir::fromNativeSeparators(currentPath_);
    const QStringList parts = normalized.split('/', Qt::SkipEmptyParts);
    QString accum;
    if (normalized.startsWith('/')) accum = QStringLiteral("/");

    for (int i = 0; i < parts.size(); ++i) {
        const QString& part = parts[i];
        if (i == 0 && part.endsWith(':')) {
            accum = part + QStringLiteral("\\");
        } else {
            if (!accum.isEmpty() && !accum.endsWith('/') && !accum.endsWith('\\')) {
                accum += QDir::separator();
            }
            accum += part;
        }

        const QString target = accum;
        auto* btn = new QPushButton(part, this);
        btn->setProperty("class", "BreadcrumbBtn");
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, target]() {
            navigateTo(target);
        });
        breadcrumbLayout_->addWidget(btn);

        if (i + 1 < parts.size()) {
            auto* sep = new QLabel(QStringLiteral("/"), this);
            sep->setProperty("class", "MutedText");
            breadcrumbLayout_->addWidget(sep);
        }
    }
    breadcrumbLayout_->addStretch(1);
}

std::vector<std::string> ExplorerPaneWidget::selectedPaths() const {
    std::vector<std::string> paths;
    const auto indexes = treeView_->selectionModel()->selectedRows();
    paths.reserve(static_cast<size_t>(indexes.size()));
    for (const auto& idx : indexes) {
        if (auto n = model_->nodeAt(idx.row())) {
            paths.push_back(n->path);
        }
    }
    return paths;
}

std::shared_ptr<FSNode> ExplorerPaneWidget::selectedNode() const {
    const auto indexes = treeView_->selectionModel()->selectedRows();
    if (indexes.isEmpty()) return nullptr;
    return model_->nodeAt(indexes.first().row());
}

void ExplorerPaneWidget::onItemDoubleClicked(const QModelIndex& index) {
    auto node = model_->nodeAt(index.row());
    if (!node) return;
    if (node->isDir) {
        navigateTo(QString::fromStdString(node->path));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(node->path)));
    }
}

void ExplorerPaneWidget::onSelectionChanged() {
    emit nodeSelected(selectedNode());
}

void ExplorerPaneWidget::onNavigateUp() {
    if (currentPath_.isEmpty()) return;
    QDir dir(currentPath_);
    if (dir.cdUp()) {
        navigateTo(dir.absolutePath());
    }
}

void ExplorerPaneWidget::onCreateFolder() {
    if (currentPath_.isEmpty()) return;
    bool ok = false;
    QString name = QInputDialog::getText(
        this, QStringLiteral("New Folder"), QStringLiteral("Folder name:"), QLineEdit::Normal, {}, &ok);
    if (!ok) return;

    auto val = validateWindowsName(name.toStdString());
    if (!val.valid) {
        QMessageBox::warning(this, QStringLiteral("Invalid Folder Name"), QString::fromStdString(val.error));
        return;
    }

    fs::path next = fs::path(currentPath_.toStdString()) / name.toStdString();
    std::string err;
    if (!Win32FastIO::createDirectory(next.string(), &err)) {
        QMessageBox::critical(this, QStringLiteral("Create Folder Failed"), QString::fromStdString(err));
        return;
    }
    refresh();
}

void ExplorerPaneWidget::onRenameSelected() {
    auto node = selectedNode();
    if (!node) return;

    bool ok = false;
    QString nextName = QInputDialog::getText(
        this,
        QStringLiteral("Rename Item"),
        QStringLiteral("New name:"),
        QLineEdit::Normal,
        QString::fromStdString(node->name),
        &ok);
    if (!ok || nextName.toStdString() == node->name) return;

    auto val = validateWindowsName(nextName.toStdString());
    if (!val.valid) {
        QMessageBox::warning(this, QStringLiteral("Invalid Name"), QString::fromStdString(val.error));
        return;
    }

    fs::path oldP(node->path);
    fs::path newP = oldP.parent_path() / nextName.toStdString();
    std::string err;
    if (!Win32FastIO::renamePath(oldP.string(), newP.string(), &err)) {
        QMessageBox::critical(this, QStringLiteral("Rename Failed"), QString::fromStdString(err));
        return;
    }
    refresh();
}

void ExplorerPaneWidget::onFastDeleteSelected() {
    auto targets = selectedPaths();
    if (targets.empty()) return;

    auto reply = QMessageBox::warning(
        this,
        QStringLiteral("Confirm High-Speed Permanent Delete"),
        QStringLiteral("Permanently delete %1 selected item(s) using parallel Win32 POSIX unlink (\\\\?\\ long-path safe)?\n\nThis bypasses the Recycle Bin for raw speed.")
            .arg(targets.size()),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (reply != QMessageBox::Yes) return;

    std::atomic<bool> cancel{false};
    FastOpStats stats = Win32FastIO::fastDeletePaths(targets, cancel);
    emit statusMessage(QStringLiteral("Fast Delete removed %1 items (%2) in %3 ms")
        .arg(stats.itemsProcessed)
        .arg(QString::fromStdString(formatBytes(stats.bytesProcessed)))
        .arg(QString::number(stats.elapsedMs, 'f', 1)));
    refresh();
}

void ExplorerPaneWidget::onPurgeDevArtifacts() {
    if (!currentFolder_) return;
    std::vector<std::string> artifacts;
    uint64_t bytes = 0;
    for (const auto& child : currentFolder_->children) {
        if (child->artifactKind != DevArtifactKind::None && child->artifactKind != DevArtifactKind::GitDir) {
            artifacts.push_back(child->path);
            bytes += child->size;
        }
    }
    if (artifacts.empty()) return;

    auto reply = QMessageBox::warning(
        this,
        QStringLiteral("Purge Developer Artifacts"),
        QStringLiteral("Permanently delete %1 build/dependency artifact folder(s) (reclaiming %2)?\n(.git directories are automatically protected.)")
            .arg(artifacts.size())
            .arg(QString::fromStdString(formatBytes(bytes))),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (reply != QMessageBox::Yes) return;

    std::atomic<bool> cancel{false};
    FastOpStats stats = Win32FastIO::fastDeletePaths(artifacts, cancel);
    emit statusMessage(QStringLiteral("Purged %1 artifact items in %2 ms")
        .arg(stats.itemsProcessed)
        .arg(QString::number(stats.elapsedMs, 'f', 1)));
    refresh();
}

void ExplorerPaneWidget::onCopyToOtherPane() {
    auto targets = selectedPaths();
    if (!targets.empty()) {
        emit copyRequested(targets);
    }
}

} // namespace disklens
