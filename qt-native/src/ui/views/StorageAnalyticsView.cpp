#include "StorageAnalyticsView.h"
#include "core/ByteFormatter.h"
#include "ui/widgets/TreemapWidget.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace disklens {

StorageAnalyticsView::StorageAnalyticsView(QWidget* parent)
    : QWidget(parent) {

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    auto* topBar = new QHBoxLayout();
    headerSummary_ = new QLabel(QStringLiteral("Select a folder or drive in File Manager, then run Deep Storage Analytics."), this);
    headerSummary_->setProperty("class", "MutedText");
    topBar->addWidget(headerSummary_, 1);

    analyzeBtn_ = new QPushButton(QStringLiteral("Run Full Parallel Scan + SHA-256 Duplicates"), this);
    analyzeBtn_->setObjectName(QStringLiteral("PrimaryButton"));
    connect(analyzeBtn_, &QPushButton::clicked, this, &StorageAnalyticsView::runDeepAnalysis);
    topBar->addWidget(analyzeBtn_);
    root->addLayout(topBar);

    tabs_ = new QTabWidget(this);

    // ── Tab 1: Space Map (Treemap) ──
    auto* treemapTab = new QWidget(this);
    auto* tmLayout = new QVBoxLayout(treemapTab);
    auto* tmBar = new QHBoxLayout();
    treemapBackBtn_ = new QPushButton(QStringLiteral("Drill Up"), treemapTab);
    treemapBackBtn_->setEnabled(false);
    connect(treemapBackBtn_, &QPushButton::clicked, this, [this]() {
        if (treemapStack_.size() > 1) {
            treemapStack_.pop_back();
            auto cur = treemapStack_.back();
            treemap_->setRootNode(cur);
            treemapPathLabel_->setText(QString::fromStdString(cur->path));
            treemapBackBtn_->setEnabled(treemapStack_.size() > 1);
        }
    });
    tmBar->addWidget(treemapBackBtn_);

    treemapPathLabel_ = new QLabel(QStringLiteral("--"), treemapTab);
    treemapPathLabel_->setProperty("class", "MonoValue");
    tmBar->addWidget(treemapPathLabel_, 1);
    tmLayout->addLayout(tmBar);

    treemap_ = new TreemapWidget(treemapTab);
    connect(treemap_, &TreemapWidget::nodeActivated, this, &StorageAnalyticsView::onTreemapNodeActivated);
    tmLayout->addWidget(treemap_, 1);
    tabs_->addTab(treemapTab, QStringLiteral("Space Map"));

    // ── Tab 2: File Types ──
    typesTable_ = new QTreeWidget(this);
    typesTable_->setHeaderLabels({QStringLiteral("Category"), QStringLiteral("Total Size"),
                                  QStringLiteral("Share %"), QStringLiteral("File Count")});
    typesTable_->setRootIsDecorated(false);
    typesTable_->setAlternatingRowColors(true);
    typesTable_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tabs_->addTab(typesTable_, QStringLiteral("File Types"));

    // ── Tab 3: Top Large Files ──
    largeFilesTable_ = new QTreeWidget(this);
    largeFilesTable_->setHeaderLabels({QStringLiteral("File"), QStringLiteral("Size"),
                                       QStringLiteral("Category"), QStringLiteral("Full Path")});
    largeFilesTable_->setRootIsDecorated(false);
    largeFilesTable_->setAlternatingRowColors(true);
    largeFilesTable_->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    tabs_->addTab(largeFilesTable_, QStringLiteral("Large Files"));

    // ── Tab 4: SHA-256 Duplicates ──
    auto* dupTab = new QWidget(this);
    auto* dupLayout = new QVBoxLayout(dupTab);
    auto* dupBar = new QHBoxLayout();
    auto* dupHint = new QLabel(QStringLiteral("Verified by exact byte size + FIPS 180-4 SHA-256 content hash (zero false positives)."), dupTab);
    dupHint->setProperty("class", "MutedText");
    dupBar->addWidget(dupHint, 1);

    deleteDupBtn_ = new QPushButton(QStringLiteral("Fast Delete Selected Duplicate"), dupTab);
    deleteDupBtn_->setObjectName(QStringLiteral("DangerButton"));
    connect(deleteDupBtn_, &QPushButton::clicked, this, &StorageAnalyticsView::onDeleteSelectedDuplicate);
    dupBar->addWidget(deleteDupBtn_);
    dupLayout->addLayout(dupBar);

    duplicatesTable_ = new QTreeWidget(dupTab);
    duplicatesTable_->setHeaderLabels({QStringLiteral("SHA-256 Group / File"), QStringLiteral("Size"),
                                       QStringLiteral("Reclaimable"), QStringLiteral("Path")});
    duplicatesTable_->setAlternatingRowColors(true);
    duplicatesTable_->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    dupLayout->addWidget(duplicatesTable_, 1);
    tabs_->addTab(dupTab, QStringLiteral("Duplicates (SHA-256)"));

    root->addWidget(tabs_, 1);

    connect(&watcher_, &QFutureWatcher<DeepAnalyticsResult>::finished,
            this, &StorageAnalyticsView::onAnalysisFinished);
}

StorageAnalyticsView::~StorageAnalyticsView() {
    cancelFlag_.store(true);
    if (watcher_.isRunning()) watcher_.waitForFinished();
}

void StorageAnalyticsView::setTargetPath(const QString& path) {
    targetPath_ = path;
    headerSummary_->setText(QStringLiteral("Target: %1").arg(path));
}

void StorageAnalyticsView::runDeepAnalysis() {
    if (targetPath_.isEmpty()) return;
    cancelFlag_.store(true);
    if (watcher_.isRunning()) watcher_.waitForFinished();
    cancelFlag_.store(false);

    analyzeBtn_->setEnabled(false);
    headerSummary_->setText(QStringLiteral("Scanning %1 across hardware threads + computing SHA-256 hashes...").arg(targetPath_));

    const std::string path = targetPath_.toStdString();
    auto future = QtConcurrent::run([this, path]() -> DeepAnalyticsResult {
        DeepAnalyticsResult res;
        ScanOptions opts;
        opts.analyzeStorageRecursively = true;
        opts.buildFullTree = true;
        opts.includeHidden = true;

        res.tree = Win32FastIO::scanDirectory(path, opts, cancelFlag_, &res.scanStats);
        if (res.tree && !cancelFlag_.load()) {
            res.categories = DuplicateAndSearchEngine::analyzeCategories(res.tree);
            res.largeFiles = DuplicateAndSearchEngine::topLargeFiles(res.tree, 100);
            res.duplicates = DuplicateAndSearchEngine::findDuplicates(res.tree, cancelFlag_);
        }
        return res;
    });
    watcher_.setFuture(future);
}

void StorageAnalyticsView::onAnalysisFinished() {
    analyzeBtn_->setEnabled(true);
    const DeepAnalyticsResult res = watcher_.result();
    if (!res.tree) return;

    fullTree_ = res.tree;
    treemapStack_.clear();
    treemapStack_.push_back(fullTree_);
    treemap_->setRootNode(fullTree_);
    treemapPathLabel_->setText(QString::fromStdString(fullTree_->path));
    treemapBackBtn_->setEnabled(false);

    populateTables(res);

    headerSummary_->setText(QStringLiteral("Analyzed %1 (%2 files, %3 duplicate groups) in %4 ms")
        .arg(QString::fromStdString(formatBytes(fullTree_->size)))
        .arg(fullTree_->fileCount)
        .arg(res.duplicates.size())
        .arg(QString::number(res.scanStats.elapsedMs, 'f', 1)));

    emit deepTreeReady(fullTree_);
    emit statusMessage(headerSummary_->text());
}

void StorageAnalyticsView::populateTables(const DeepAnalyticsResult& res) {
    typesTable_->clear();
    for (const auto& c : res.categories) {
        auto* item = new QTreeWidgetItem(typesTable_);
        item->setText(0, QString::fromStdString(categoryToString(c.category)));
        item->setText(1, QString::fromStdString(formatBytes(c.totalBytes)));
        item->setText(2, QString::number(c.sharePct, 'f', 1) + "%");
        item->setText(3, QString::number(c.fileCount));
    }

    largeFilesTable_->clear();
    for (const auto& f : res.largeFiles) {
        auto* item = new QTreeWidgetItem(largeFilesTable_);
        item->setText(0, QString::fromStdString(f->name));
        item->setText(1, QString::fromStdString(formatBytes(f->size)));
        item->setText(2, QString::fromStdString(categoryToString(f->category)));
        item->setText(3, QString::fromStdString(f->path));
    }

    duplicatesTable_->clear();
    for (const auto& grp : res.duplicates) {
        auto* parent = new QTreeWidgetItem(duplicatesTable_);
        parent->setText(0, QStringLiteral("SHA-256: %1... (%2 copies)")
            .arg(QString::fromStdString(grp.sha256.substr(0, 16)))
            .arg(grp.files.size()));
        parent->setText(1, QString::fromStdString(formatBytes(grp.fileSize)));
        parent->setText(2, QString::fromStdString(formatBytes(grp.reclaimableBytes)));
        parent->setText(3, QStringLiteral("Expand to pick redundant copy"));

        for (size_t i = 0; i < grp.files.size(); ++i) {
            const auto& f = grp.files[i];
            auto* child = new QTreeWidgetItem(parent);
            child->setText(0, QString::fromStdString(f->name) + (i == 0 ? QStringLiteral("  [KEEP]") : QStringLiteral("  [DUP]")));
            child->setText(1, QString::fromStdString(formatBytes(f->size)));
            child->setText(2, i == 0 ? QStringLiteral("--") : QStringLiteral("Reclaimable"));
            child->setText(3, QString::fromStdString(f->path));
            child->setData(0, Qt::UserRole, QString::fromStdString(f->path));
        }
        parent->setExpanded(true);
    }
}

void StorageAnalyticsView::onTreemapNodeActivated(const std::shared_ptr<FSNode>& node) {
    if (!node || !node->isDir || node->children.empty()) return;
    treemapStack_.push_back(node);
    treemap_->setRootNode(node);
    treemapPathLabel_->setText(QString::fromStdString(node->path));
    treemapBackBtn_->setEnabled(treemapStack_.size() > 1);
}

void StorageAnalyticsView::onDeleteSelectedDuplicate() {
    auto* item = duplicatesTable_->currentItem();
    if (!item || !item->parent()) return; // Must select a specific file row, not the group header
    QString path = item->data(0, Qt::UserRole).toString();
    if (path.isEmpty()) return;

    auto reply = QMessageBox::warning(
        this,
        QStringLiteral("Delete Duplicate Copy"),
        QStringLiteral("Permanently remove duplicate file:\n%1").arg(path),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (reply != QMessageBox::Yes) return;

    std::atomic<bool> cancel{false};
    Win32FastIO::fastDeletePaths({path.toStdString()}, cancel);
    delete item;
    emit statusMessage(QStringLiteral("Removed duplicate file: %1").arg(path));
}

} // namespace disklens
