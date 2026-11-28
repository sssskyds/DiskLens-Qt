// DiskLens-Qt v2 — DuplicatesView implementation (v2.2).
#include "ui/views/DuplicatesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMap>
#include <QMenu>
#include <QSet>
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

    // v2.3: batch (tick-and-select) row — Select All / None, a live
    // count + size of the checked rows, and the batch actions. The
    // batch buttons stay disabled until at least one row is checked
    // (and a scan is loaded); see updateBatchState(). The count line
    // also says when a copy was kept back by the keep-one rule.
    auto* batchBar = new QHBoxLayout();
    auto* selectAllBtn = new QPushButton("Select All", this);
    connect(selectAllBtn, &QPushButton::clicked, this, &DuplicatesView::onSelectAllClicked);
    batchBar->addWidget(selectAllBtn);
    auto* selectNoneBtn = new QPushButton("Select None", this);
    connect(selectNoneBtn, &QPushButton::clicked, this, &DuplicatesView::onSelectNoneClicked);
    batchBar->addWidget(selectNoneBtn);
    m_checkedLabel = new QLabel("No files selected", this);
    m_checkedLabel->setWordWrap(true);
    batchBar->addWidget(m_checkedLabel, 1);
    m_trashSelectedBtn = new QPushButton("Trash Selected", this);
    m_trashSelectedBtn->setEnabled(false);
    connect(m_trashSelectedBtn, &QPushButton::clicked, this, &DuplicatesView::onBatchTrashClicked);
    batchBar->addWidget(m_trashSelectedBtn);
    m_deleteSelectedBtn = new QPushButton("Delete Selected", this);
    m_deleteSelectedBtn->setEnabled(false);
    connect(m_deleteSelectedBtn, &QPushButton::clicked, this, &DuplicatesView::onBatchDeleteClicked);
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
    m_model->setHorizontalHeaderLabels({"Group", "Name", "Size", "Path", "Modified"});
    m_model->setSortRole(Qt::UserRole);
    connect(m_model, &QStandardItemModel::itemChanged,
            this, &DuplicatesView::onCheckStateChanged);
    m_tableView = new QTableView(this);
    m_tableView->setModel(m_model);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // v2.3: right-click menu (same actions as the Browser menu) and
    // auto-fit columns — Name and Path stretch; Group / Size /
    // Modified size to their contents.
    m_tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tableView, &QTableView::customContextMenuRequested,
            this, &DuplicatesView::onCustomContextMenu);
    auto* header = m_tableView->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(3, QHeaderView::Stretch);
    header->setSectionResizeMode(4, QHeaderView::ResizeToContents);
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
            // v2.3: the Group column is the tick column — checked rows
            // are the batch. Check state travels with the item when
            // sorted. The keep-one rule (checkedBatch()) decides which
            // checked rows actually reach a batch delete.
            groupItem->setCheckable(true);
            groupItem->setCheckState(Qt::Unchecked);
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
    // Batch state follows the table: every path that refreshes the row
    // selection (setScanResult, onSearchFinished) also refreshes the
    // checked count, so the batch buttons can never stay enabled on
    // stale rows.
    updateBatchState();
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

// v2.3 — batch (tick-and-select) + right-click menu -----------------------
// Keep-one-per-group is enforced here, in the view that knows the
// groups — never in the parent, and never by trusting the caller to
// filter. The first checked row of a fully-checked group (table order)
// is the copy that survives.

DuplicatesView::CheckedBatch DuplicatesView::checkedBatch() const {
    CheckedBatch batch;
    QMap<int, int> totalPerGroup;
    QMap<int, int> checkedPerGroup;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const int group = m_model->data(m_model->index(row, 0), Qt::UserRole).toInt();
        totalPerGroup[group]++;
        const QStandardItem* item = m_model->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            checkedPerGroup[group]++;
            batch.checkedRows++;
        }
    }
    QSet<int> keptGroups;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem* item = m_model->item(row, 0);
        if (!item || item->checkState() != Qt::Checked) {
            continue;
        }
        const int group = m_model->data(m_model->index(row, 0), Qt::UserRole).toInt();
        if (checkedPerGroup.value(group) == totalPerGroup.value(group)
            && !keptGroups.contains(group)) {
            // Whole group checked: this first row is the copy that
            // survives. It is not part of the batch.
            keptGroups.insert(group);
            batch.keptGroups++;
            continue;
        }
        const QString path = m_model->data(m_model->index(row, 1), Qt::UserRole).toString();
        if (!path.isEmpty()) {
            batch.paths.append(path);
            batch.bytes += m_model->data(m_model->index(row, 2), Qt::UserRole).toLongLong();
        }
    }
    return batch;
}

QStringList DuplicatesView::checkedPaths() const {
    return checkedBatch().paths;
}

qint64 DuplicatesView::checkedBytes() const {
    return checkedBatch().bytes;
}

int DuplicatesView::keptBackGroups() const {
    return checkedBatch().keptGroups;
}

void DuplicatesView::updateBatchState() {
    const CheckedBatch batch = checkedBatch();
    const bool canBatch = m_rootNode != nullptr && !batch.paths.isEmpty();
    m_trashSelectedBtn->setEnabled(canBatch);
    m_deleteSelectedBtn->setEnabled(canBatch);
    if (batch.checkedRows == 0) {
        m_checkedLabel->setText(m_rootNode
            ? QStringLiteral("No files selected")
            : QStringLiteral("No files selected — scan a drive first."));
    } else if (batch.keptGroups > 0) {
        m_checkedLabel->setText(
            QStringLiteral("%1 checked (%2) — %3 will be deleted, 1 copy kept in each of %4 fully-checked group(s)")
                .arg(batch.checkedRows).arg(formatBytes(batch.bytes))
                .arg(batch.paths.size()).arg(batch.keptGroups));
    } else {
        m_checkedLabel->setText(QStringLiteral("%1 selected (%2)")
                                    .arg(batch.paths.size()).arg(formatBytes(batch.bytes)));
    }
}

void DuplicatesView::onCheckStateChanged(QStandardItem* item) {
    Q_UNUSED(item);
    updateBatchState();
}

void DuplicatesView::onSelectAllClicked() {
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

void DuplicatesView::onSelectNoneClicked() {
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (QStandardItem* item = m_model->item(row, 0)) {
            item->setCheckState(Qt::Unchecked);
        }
    }
    m_model->blockSignals(false);
    updateBatchState();
}

void DuplicatesView::onBatchTrashClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchTrashRequested(paths);
    }
}

void DuplicatesView::onBatchDeleteClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchDeleteRequested(paths);
    }
}

void DuplicatesView::onCustomContextMenu(const QPoint& pos) {
    // The row under the cursor, never a stale selection.
    const QModelIndex index = m_tableView->indexAt(pos);
    QMenu menu(this);
    if (index.isValid()) {
        m_tableView->selectionModel()->select(
            index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        // Column 1 (Name) carries the path on UserRole.
        const QString path = m_model->data(m_model->index(index.row(), 1), Qt::UserRole).toString();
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
