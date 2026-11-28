// DiskLens-Qt v2 — LargeFilesView implementation (v2.2).
// Table style follows BrowserView: QTableView, raw numbers on
// Qt::UserRole for sorting, formatted text on DisplayRole.
#include "ui/views/LargeFilesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QStandardItem>
#include <QLocale>
#include <algorithm>

LargeFilesView::LargeFilesView(QWidget* parent) : QWidget(parent) {
    setupUI();
}

void LargeFilesView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    m_rootNode = root;
    if (!root) {
        m_model->removeRows(0, m_model->rowCount());
        m_statusLabel->setText("No scan loaded. Scan a drive first.");
        m_refreshBtn->setEnabled(false);
    } else {
        m_refreshBtn->setEnabled(true);
    }
    onSelectionChanged();
}

void LargeFilesView::setupUI() {
    auto* main = new QVBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);

    auto* title = new QLabel("Large Files Hunter");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    auto* desc = new QLabel("The largest files under the scan root, largest first. "
                             "Open a file to inspect it, or delete it (Recycle Bin or "
                             "permanent, with confirmation) to reclaim space.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    auto* bar = new QHBoxLayout();
    auto* backBtn = new QPushButton("Back to Tools", this);
    connect(backBtn, &QPushButton::clicked, this, &LargeFilesView::backRequested);
    bar->addWidget(backBtn);
    m_refreshBtn = new QPushButton("Refresh", this);
    m_refreshBtn->setEnabled(false);
    connect(m_refreshBtn, &QPushButton::clicked, this, &LargeFilesView::showResults);
    bar->addWidget(m_refreshBtn);
    bar->addStretch();
    m_openBtn = new QPushButton("Open", this);
    m_openBtn->setEnabled(false);
    connect(m_openBtn, &QPushButton::clicked, this, &LargeFilesView::onOpenClicked);
    bar->addWidget(m_openBtn);
    m_deleteBtn = new QPushButton("Delete", this);
    m_deleteBtn->setEnabled(false);
    connect(m_deleteBtn, &QPushButton::clicked, this, &LargeFilesView::onDeleteClicked);
    bar->addWidget(m_deleteBtn);
    main->addLayout(bar);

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
            this, &LargeFilesView::onSelectionChanged);
    connect(m_tableView, &QTableView::doubleClicked,
            this, &LargeFilesView::onRowDoubleClicked);
    main->addWidget(m_tableView, 1);
}

void LargeFilesView::showResults() {
    m_model->removeRows(0, m_model->rowCount());
    if (!m_rootNode) {
        m_statusLabel->setText("No scan loaded. Scan a drive first.");
        onSelectionChanged();
        return;
    }
    // Synchronous and bounded: the service keeps a min-heap of at most
    // `limit` entries, so this is O(files) time and O(100) memory.
    const auto large = m_largeFileService.findLargeFiles(m_rootNode, 100);
    qint64 totalBytes = 0;
    for (const auto& f : large) {
        totalBytes += f.size;
        auto* nameItem = new QStandardItem(f.name);
        nameItem->setData(f.path, Qt::UserRole);
        auto* sizeItem = new QStandardItem(formatBytes(f.size));
        sizeItem->setData(f.size, Qt::UserRole);
        sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto* pathItem = new QStandardItem(f.path);
        pathItem->setData(f.path, Qt::UserRole);
        auto* modItem = new QStandardItem(
            f.lastModified.isValid()
                ? QLocale().toString(f.lastModified, QLocale::ShortFormat)
                : QStringLiteral("Unknown"));
        modItem->setData(f.lastModified, Qt::UserRole);
        m_model->appendRow({nameItem, sizeItem, pathItem, modItem});
    }
    m_tableView->sortByColumn(1, Qt::DescendingOrder);
    m_statusLabel->setText(large.isEmpty()
        ? QString("No files found under %1.").arg(m_rootNode->getPath())
        : QString("Top %1 largest files under %2 — %3 total.")
              .arg(large.size()).arg(m_rootNode->getPath()).arg(formatBytes(totalBytes)));
    onSelectionChanged();
}

QString LargeFilesView::selectedPath() const {
    const auto indexes = m_tableView->selectionModel()->selectedRows();
    if (indexes.isEmpty()) {
        return QString();
    }
    return m_model->data(indexes.first(), Qt::UserRole).toString();
}

void LargeFilesView::onSelectionChanged() {
    const bool hasSelection = !selectedPath().isEmpty();
    m_openBtn->setEnabled(hasSelection);
    m_deleteBtn->setEnabled(hasSelection);
}

void LargeFilesView::onOpenClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

void LargeFilesView::onDeleteClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit deleteFileRequested(path);
    }
}

void LargeFilesView::onRowDoubleClicked(const QModelIndex& index) {
    if (index.isValid()) {
        const QString path = m_model->data(m_model->index(index.row(), 0), Qt::UserRole).toString();
        if (!path.isEmpty()) {
            emit openFileRequested(path);
        }
    }
}

QString LargeFilesView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}
