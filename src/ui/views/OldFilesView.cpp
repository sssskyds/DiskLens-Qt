// DiskLens-Qt v2 — OldFilesView implementation (v2.2).
#include "ui/views/OldFilesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QStandardItem>
#include <QLocale>

OldFilesView::OldFilesView(QWidget* parent) : QWidget(parent) {
    setupUI();
    connect(&m_searchService, &SearchService::resultsBatch,
            this, &OldFilesView::onResultsBatch);
    connect(&m_searchService, &SearchService::searchFinished,
            this, &OldFilesView::onSearchFinished);
    connect(&m_searchService, &SearchService::searchError,
            this, &OldFilesView::onSearchError);
}

void OldFilesView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    if (m_searchService.isSearching()) {
        m_searchService.cancelSearch();
    }
    m_rootNode = root;
    m_model->removeRows(0, m_model->rowCount());
    m_statusLabel->setText(root ? QString("Scan root: %1 — click Find Old Files.")
                                        .arg(root->getPath())
                                : QString("No scan loaded. Scan a drive first."));
    m_findBtn->setEnabled(root != nullptr);
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    onSelectionChanged();
}

void OldFilesView::setupUI() {
    auto* main = new QVBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);

    auto* title = new QLabel("Old & Unused");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    auto* desc = new QLabel(QString("Files not modified in the last %1 days. "
                                     "Review them before deleting — old does not mean "
                                     "unneeded; installers and archives often live here.")
                                .arg(kOldFileDays));
    desc->setWordWrap(true);
    main->addWidget(desc);

    auto* bar = new QHBoxLayout();
    auto* backBtn = new QPushButton("Back to Tools", this);
    connect(backBtn, &QPushButton::clicked, this, &OldFilesView::backRequested);
    bar->addWidget(backBtn);
    m_findBtn = new QPushButton("Find Old Files", this);
    m_findBtn->setEnabled(false);
    connect(m_findBtn, &QPushButton::clicked, this, &OldFilesView::showResults);
    bar->addWidget(m_findBtn);
    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setEnabled(false);
    connect(m_cancelBtn, &QPushButton::clicked, this, &OldFilesView::onCancelClicked);
    bar->addWidget(m_cancelBtn);
    bar->addStretch();
    m_openBtn = new QPushButton("Open", this);
    m_openBtn->setEnabled(false);
    connect(m_openBtn, &QPushButton::clicked, this, &OldFilesView::onOpenClicked);
    bar->addWidget(m_openBtn);
    m_deleteBtn = new QPushButton("Delete", this);
    m_deleteBtn->setEnabled(false);
    connect(m_deleteBtn, &QPushButton::clicked, this, &OldFilesView::onDeleteClicked);
    bar->addWidget(m_deleteBtn);
    main->addLayout(bar);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 0);
    m_progressBar->setVisible(false);
    main->addWidget(m_progressBar);

    m_statusLabel = new QLabel("No scan loaded. Scan a drive first.", this);
    m_statusLabel->setWordWrap(true);
    main->addWidget(m_statusLabel);

    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({"Name", "Size", "Path", "Modified"});
    m_model->setSortRole(Qt::UserRole);
    m_tableView = new QTableView(this);
    m_tableView->setModel(m_model);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableView->horizontalHeader()->setStretchLastSection(true);
    m_tableView->setColumnWidth(0, 220);
    m_tableView->setColumnWidth(1, 100);
    m_tableView->setColumnWidth(2, 320);
    connect(m_tableView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &OldFilesView::onSelectionChanged);
    connect(m_tableView, &QTableView::doubleClicked,
            this, &OldFilesView::onRowDoubleClicked);
    main->addWidget(m_tableView, 1);
}

void OldFilesView::showResults() {
    if (!m_rootNode || m_searchService.isSearching()) {
        if (!m_rootNode) {
            m_statusLabel->setText("No scan loaded. Scan a drive first.");
        }
        return;
    }
    SearchCriteria criteria;
    criteria.modifiedBefore = QDateTime::currentDateTime().addDays(-kOldFileDays);
    criteria.includeHidden = false;
    m_model->removeRows(0, m_model->rowCount());
    m_matchCount = 0;
    m_matchBytes = 0;
    m_findBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progressBar->setVisible(true);
    m_statusLabel->setText(QString("Finding files not modified in %1 days...").arg(kOldFileDays));
    m_searchService.startSearch(m_rootNode->getPath(), criteria);
}

void OldFilesView::onCancelClicked() {
    m_searchService.cancelSearch();
}

void OldFilesView::appendResult(std::shared_ptr<FileSystemNode> node) {
    if (!node || node->isDirectory()) {
        return;
    }
    ++m_matchCount;
    m_matchBytes += node->getSize();
    auto* nameItem = new QStandardItem(node->getName());
    nameItem->setData(node->getPath(), Qt::UserRole);
    auto* sizeItem = new QStandardItem(formatBytes(node->getSize()));
    sizeItem->setData(node->getSize(), Qt::UserRole);
    sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto* pathItem = new QStandardItem(node->getPath());
    pathItem->setData(node->getPath(), Qt::UserRole);
    auto* modItem = new QStandardItem(
        node->getLastModified().isValid()
            ? QLocale().toString(node->getLastModified(), QLocale::ShortFormat)
            : QStringLiteral("Unknown"));
    modItem->setData(node->getLastModified(), Qt::UserRole);
    m_model->appendRow({nameItem, sizeItem, pathItem, modItem});
}

void OldFilesView::onResultsBatch(QVector<std::shared_ptr<FileSystemNode>> results) {
    for (const auto& node : results) {
        appendResult(node);
    }
    m_statusLabel->setText(QString("Searching... %1 old files so far (%2)")
                               .arg(m_matchCount).arg(formatBytes(m_matchBytes)));
}

void OldFilesView::onSearchFinished(qint64 totalMatches, bool wasCancelled) {
    Q_UNUSED(totalMatches);
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_findBtn->setEnabled(m_rootNode != nullptr);
    m_statusLabel->setText(wasCancelled
        ? QString("Search cancelled — %1 old files shown (%2, partial).")
              .arg(m_matchCount).arg(formatBytes(m_matchBytes))
        : QString("%1 files not modified in %2 days under %3 — %4 total.")
              .arg(m_matchCount).arg(kOldFileDays)
              .arg(m_rootNode ? m_rootNode->getPath() : QString())
              .arg(formatBytes(m_matchBytes)));
    onSelectionChanged();
}

void OldFilesView::onSearchError(const QString& message) {
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_findBtn->setEnabled(m_rootNode != nullptr);
    m_statusLabel->setText(QString("Search could not start: %1").arg(message));
}

QString OldFilesView::selectedPath() const {
    const auto indexes = m_tableView->selectionModel()->selectedRows();
    if (indexes.isEmpty()) {
        return QString();
    }
    return m_model->data(m_model->index(indexes.first().row(), 0), Qt::UserRole).toString();
}

void OldFilesView::onSelectionChanged() {
    const bool hasSelection = !selectedPath().isEmpty();
    m_openBtn->setEnabled(hasSelection);
    m_deleteBtn->setEnabled(hasSelection);
}

void OldFilesView::onOpenClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

void OldFilesView::onDeleteClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit deleteFileRequested(path);
    }
}

void OldFilesView::onRowDoubleClicked(const QModelIndex& index) {
    if (index.isValid()) {
        const QString path = m_model->data(m_model->index(index.row(), 0), Qt::UserRole).toString();
        if (!path.isEmpty()) {
            emit openFileRequested(path);
        }
    }
}

QString OldFilesView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}
