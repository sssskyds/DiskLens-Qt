// DiskLens-Qt v2 — OldFilesView implementation (v2.2).
#include "ui/views/OldFilesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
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

    // v2.3: batch (tick-and-select) row — Select All / None, a live
    // count + size of the checked rows, and the batch actions. The
    // batch buttons stay disabled until at least one row is checked
    // (and a scan is loaded); see updateBatchState().
    auto* batchBar = new QHBoxLayout();
    auto* selectAllBtn = new QPushButton("Select All", this);
    connect(selectAllBtn, &QPushButton::clicked, this, &OldFilesView::onSelectAllClicked);
    batchBar->addWidget(selectAllBtn);
    auto* selectNoneBtn = new QPushButton("Select None", this);
    connect(selectNoneBtn, &QPushButton::clicked, this, &OldFilesView::onSelectNoneClicked);
    batchBar->addWidget(selectNoneBtn);
    m_checkedLabel = new QLabel("No files selected", this);
    m_checkedLabel->setWordWrap(true);
    batchBar->addWidget(m_checkedLabel, 1);
    m_trashSelectedBtn = new QPushButton("Trash Selected", this);
    m_trashSelectedBtn->setEnabled(false);
    connect(m_trashSelectedBtn, &QPushButton::clicked, this, &OldFilesView::onBatchTrashClicked);
    batchBar->addWidget(m_trashSelectedBtn);
    m_deleteSelectedBtn = new QPushButton("Delete Selected", this);
    m_deleteSelectedBtn->setEnabled(false);
    connect(m_deleteSelectedBtn, &QPushButton::clicked, this, &OldFilesView::onBatchDeleteClicked);
    batchBar->addWidget(m_deleteSelectedBtn);
    main->addLayout(batchBar);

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
    connect(m_model, &QStandardItemModel::itemChanged,
            this, &OldFilesView::onCheckStateChanged);
    m_tableView = new QTableView(this);
    m_tableView->setModel(m_model);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // v2.3: right-click menu (same actions as the Browser menu) and
    // auto-fit columns — Name and Path stretch, Size / Modified size
    // to their contents. The old setStretchLastSection stretched
    // Modified (a date) instead of the text columns.
    m_tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tableView, &QTableView::customContextMenuRequested,
            this, &OldFilesView::onCustomContextMenu);
    auto* header = m_tableView->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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
    // v2.3: the Name column is the tick column — checked rows are the
    // batch. Check state travels with the item when sorted.
    nameItem->setCheckable(true);
    nameItem->setCheckState(Qt::Unchecked);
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
    // Batch state follows the table: every path that refreshes the row
    // selection (setScanResult, onSearchFinished) also refreshes the
    // checked count, so the batch buttons can never stay enabled on
    // stale rows.
    updateBatchState();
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

// v2.3 — batch (tick-and-select) + right-click menu -----------------------

QStringList OldFilesView::checkedPaths() const {
    QStringList paths;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem* item = m_model->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            const QString path = m_model->data(m_model->index(row, 0), Qt::UserRole).toString();
            if (!path.isEmpty()) {
                paths.append(path);
            }
        }
    }
    return paths;
}

qint64 OldFilesView::checkedBytes() const {
    qint64 total = 0;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem* item = m_model->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            total += m_model->data(m_model->index(row, 1), Qt::UserRole).toLongLong();
        }
    }
    return total;
}

void OldFilesView::updateBatchState() {
    const QStringList paths = checkedPaths();
    const bool canBatch = m_rootNode != nullptr && !paths.isEmpty();
    m_trashSelectedBtn->setEnabled(canBatch);
    m_deleteSelectedBtn->setEnabled(canBatch);
    if (paths.isEmpty()) {
        m_checkedLabel->setText(m_rootNode
            ? QStringLiteral("No files selected")
            : QStringLiteral("No files selected — scan a drive first."));
    } else {
        m_checkedLabel->setText(QStringLiteral("%1 selected (%2)")
                                    .arg(paths.size()).arg(formatBytes(checkedBytes())));
    }
}

void OldFilesView::onCheckStateChanged(QStandardItem* item) {
    Q_UNUSED(item);
    updateBatchState();
}

void OldFilesView::onSelectAllClicked() {
    // Block the per-row itemChanged signal during the bulk set, or the
    // count recomputes once per row (O(n^2) on a large table).
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (QStandardItem* item = m_model->item(row, 0)) {
            item->setCheckState(Qt::Checked);
        }
    }
    m_model->blockSignals(false);
    updateBatchState();
}

void OldFilesView::onSelectNoneClicked() {
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (QStandardItem* item = m_model->item(row, 0)) {
            item->setCheckState(Qt::Unchecked);
        }
    }
    m_model->blockSignals(false);
    updateBatchState();
}

void OldFilesView::onBatchTrashClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchTrashRequested(paths);
    }
}

void OldFilesView::onBatchDeleteClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchDeleteRequested(paths);
    }
}

void OldFilesView::onCustomContextMenu(const QPoint& pos) {
    // The row under the cursor, never a stale selection.
    const QModelIndex index = m_tableView->indexAt(pos);
    QMenu menu(this);
    if (index.isValid()) {
        m_tableView->selectionModel()->select(
            index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        const QString path = m_model->data(m_model->index(index.row(), 0), Qt::UserRole).toString();
        QAction* openAction = menu.addAction("Open");
        QAction* analyseAction = menu.addAction("Analyse");
        QAction* duplicatesAction = menu.addAction("Find Duplicates");
        QAction* organiseAction = menu.addAction("Organise");
        QAction* renameAction = menu.addAction("Rename");
        QAction* deleteAction = menu.addAction("Delete");
        menu.addSeparator();
        QAction* trashCheckedAction = menu.addAction("Move Checked to Recycle Bin");
        QAction* deleteCheckedAction = menu.addAction("Delete Checked Permanently");
        const bool hasChecked = !checkedPaths().isEmpty();
        trashCheckedAction->setEnabled(hasChecked);
        deleteCheckedAction->setEnabled(hasChecked);
        menu.addSeparator();
        QAction* selectAllAction = menu.addAction("Select All");
        QAction* selectNoneAction = menu.addAction("Select None");
        QAction* chosen = menu.exec(m_tableView->viewport()->mapToGlobal(pos));
        if (chosen == openAction) {
            if (!path.isEmpty()) emit openFileRequested(path);
        } else if (chosen == analyseAction) {
            emit itemActionRequested("analyse", path);
        } else if (chosen == duplicatesAction) {
            emit itemActionRequested("duplicates", path);
        } else if (chosen == organiseAction) {
            emit itemActionRequested("organise", path);
        } else if (chosen == renameAction) {
            emit itemActionRequested("rename", path);
        } else if (chosen == deleteAction) {
            emit itemActionRequested("delete", path);
        } else if (chosen == trashCheckedAction) {
            onBatchTrashClicked();
        } else if (chosen == deleteCheckedAction) {
            onBatchDeleteClicked();
        } else if (chosen == selectAllAction) {
            onSelectAllClicked();
        } else if (chosen == selectNoneAction) {
            onSelectNoneClicked();
        }
        return;
    }
    // Empty space: only the actions that make sense without a row.
    QAction* selectAllAction = menu.addAction("Select All");
    QAction* selectNoneAction = menu.addAction("Select None");
    menu.addSeparator();
    QAction* refreshAction = menu.addAction("Refresh");
    QAction* chosen = menu.exec(m_tableView->viewport()->mapToGlobal(pos));
    if (chosen == selectAllAction) {
        onSelectAllClicked();
    } else if (chosen == selectNoneAction) {
        onSelectNoneClicked();
    } else if (chosen == refreshAction) {
        showResults();
    }
}
