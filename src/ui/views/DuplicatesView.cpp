// DiskLens-Qt v2 — DuplicatesView implementation (v2.2).
#include "ui/views/DuplicatesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QStandardItem>
#include <QFileInfo>
#include <QLocale>

DuplicatesView::DuplicatesView(QWidget* parent) : QWidget(parent) {
    setupUI();
    connect(&m_duplicateService, &DuplicateService::searchCompleted,
            this, &DuplicatesView::onSearchFinished);
    connect(&m_duplicateService, &DuplicateService::progressReported,
            this, &DuplicatesView::onProgress);
}

void DuplicatesView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    if (m_duplicateService.isSearching()) {
        m_duplicateService.cancelSearch();
    }
    m_rootNode = root;
    m_model->removeRows(0, m_model->rowCount());
    m_statusLabel->setText(root ? QString("Scan root: %1 — click Find Duplicates.")
                                        .arg(root->getPath())
                                : QString("No scan loaded. Scan a drive first."));
    m_findBtn->setEnabled(root != nullptr);
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    onSelectionChanged();
}

void DuplicatesView::setupUI() {
    auto* main = new QVBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);

    auto* title = new QLabel("Duplicate Finder");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    auto* desc = new QLabel("Files with identical content (full-file SHA-256 — "
                             "same name or same size alone never counts as a duplicate). "
                             "Keep one copy of each group; deleting a copy frees the space "
                             "shown as wasted. Hardlinks are never listed as duplicates.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    auto* bar = new QHBoxLayout();
    auto* backBtn = new QPushButton("Back to Tools", this);
    connect(backBtn, &QPushButton::clicked, this, &DuplicatesView::backRequested);
    bar->addWidget(backBtn);
    m_findBtn = new QPushButton("Find Duplicates", this);
    m_findBtn->setEnabled(false);
    connect(m_findBtn, &QPushButton::clicked, this, &DuplicatesView::showResults);
    bar->addWidget(m_findBtn);
    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setEnabled(false);
    connect(m_cancelBtn, &QPushButton::clicked, this, &DuplicatesView::onCancelClicked);
    bar->addWidget(m_cancelBtn);
    bar->addStretch();
    m_openBtn = new QPushButton("Open", this);
    m_openBtn->setEnabled(false);
    connect(m_openBtn, &QPushButton::clicked, this, &DuplicatesView::onOpenClicked);
    bar->addWidget(m_openBtn);
    m_deleteBtn = new QPushButton("Delete", this);
    m_deleteBtn->setEnabled(false);
    connect(m_deleteBtn, &QPushButton::clicked, this, &DuplicatesView::onDeleteClicked);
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
    m_model->setHorizontalHeaderLabels({"Group", "Name", "Size", "Path", "Modified"});
    m_model->setSortRole(Qt::UserRole);
    m_tableView = new QTableView(this);
    m_tableView->setModel(m_model);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableView->horizontalHeader()->setStretchLastSection(true);
    m_tableView->setColumnWidth(0, 60);
    m_tableView->setColumnWidth(1, 200);
    m_tableView->setColumnWidth(2, 100);
    m_tableView->setColumnWidth(3, 320);
    connect(m_tableView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &DuplicatesView::onSelectionChanged);
    connect(m_tableView, &QTableView::doubleClicked,
            this, &DuplicatesView::onRowDoubleClicked);
    main->addWidget(m_tableView, 1);
}

void DuplicatesView::showResults() {
    if (!m_rootNode) {
        m_statusLabel->setText("No scan loaded. Scan a drive first.");
        return;
    }
    if (m_duplicateService.isSearching()) {
        return;
    }
    m_model->removeRows(0, m_model->rowCount());
    m_findBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progressBar->setVisible(true);
    m_statusLabel->setText("Hashing files — this reads every file, so it takes a while on a large drive...");
    m_duplicateService.startSearch(m_rootNode);
}

void DuplicatesView::onProgress(const QString& currentFile, int processed, int total) {
    Q_UNUSED(currentFile);
    if (total > 0) {
        m_progressBar->setRange(0, total);
        m_progressBar->setValue(processed);
        m_statusLabel->setText(QString("Hashing files... %1 of %2").arg(processed).arg(total));
    }
}

void DuplicatesView::onSearchFinished(bool success) {
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_findBtn->setEnabled(m_rootNode != nullptr);
    if (!success) {
        m_statusLabel->setText("Duplicate search did not complete (cancelled or interrupted).");
        onSelectionChanged();
        return;
    }
    const auto groups = m_duplicateService.getDuplicates();
    const qint64 wasted = m_duplicateService.getWastedSpace();
    int groupNo = 0;
    qint64 fileCount = 0;
    for (const auto& group : groups) {
        ++groupNo;
        for (const auto& path : group.filePaths) {
            ++fileCount;
            const QFileInfo info(path);
            auto* groupItem = new QStandardItem(QString::number(groupNo));
            groupItem->setData(groupNo, Qt::UserRole);
            groupItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* nameItem = new QStandardItem(info.fileName());
            nameItem->setData(path, Qt::UserRole);
            auto* sizeItem = new QStandardItem(formatBytes(group.fileSize));
            sizeItem->setData(group.fileSize, Qt::UserRole);
            sizeItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            auto* pathItem = new QStandardItem(path);
            pathItem->setData(path, Qt::UserRole);
            auto* modItem = new QStandardItem(
                info.lastModified().isValid()
                    ? QLocale().toString(info.lastModified(), QLocale::ShortFormat)
                    : QStringLiteral("Unknown"));
            modItem->setData(info.lastModified(), Qt::UserRole);
            m_model->appendRow({groupItem, nameItem, sizeItem, pathItem, modItem});
        }
    }
    m_tableView->sortByColumn(0, Qt::AscendingOrder);
    m_statusLabel->setText(groups.isEmpty()
        ? QString("No duplicates found under %1.").arg(m_rootNode->getPath())
        : QString("%1 duplicate groups, %2 files, %3 reclaimable if all but one copy per group is removed. "
                  "Keep one copy of each group.")
              .arg(groups.size()).arg(fileCount).arg(formatBytes(wasted)));
    onSelectionChanged();
}

void DuplicatesView::onCancelClicked() {
    m_duplicateService.cancelSearch();
}

QString DuplicatesView::selectedPath() const {
    const auto indexes = m_tableView->selectionModel()->selectedRows();
    if (indexes.isEmpty()) {
        return QString();
    }
    // Column 1 (Name) carries the path on UserRole.
    return m_model->data(m_model->index(indexes.first().row(), 1), Qt::UserRole).toString();
}

void DuplicatesView::onSelectionChanged() {
    const bool hasSelection = !selectedPath().isEmpty();
    m_openBtn->setEnabled(hasSelection);
    m_deleteBtn->setEnabled(hasSelection);
}

void DuplicatesView::onOpenClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

void DuplicatesView::onDeleteClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit deleteFileRequested(path);
    }
}

void DuplicatesView::onRowDoubleClicked(const QModelIndex& index) {
    if (index.isValid()) {
        const QString path = m_model->data(m_model->index(index.row(), 1), Qt::UserRole).toString();
        if (!path.isEmpty()) {
            emit openFileRequested(path);
        }
    }
}

QString DuplicatesView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}
