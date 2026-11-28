// DiskLens-Qt v2 — LargeFilesView implementation (v2.2).
// Table style follows BrowserView: QTableView, raw numbers on
// Qt::UserRole for sorting, formatted text on DisplayRole.
#include "ui/views/LargeFilesView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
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

    // v2.3: batch (tick-and-select) row — Select All / None, a live
    // count + size of the checked rows, and the batch actions. The
    // batch buttons stay disabled until at least one row is checked
    // (and a scan is loaded); see updateBatchState().
    auto* batchBar = new QHBoxLayout();
    auto* selectAllBtn = new QPushButton("Select All", this);
    connect(selectAllBtn, &QPushButton::clicked, this, &LargeFilesView::onSelectAllClicked);
    batchBar->addWidget(selectAllBtn);
    auto* selectNoneBtn = new QPushButton("Select None", this);
    connect(selectNoneBtn, &QPushButton::clicked, this, &LargeFilesView::onSelectNoneClicked);
    batchBar->addWidget(selectNoneBtn);
    m_checkedLabel = new QLabel("No files selected", this);
    m_checkedLabel->setWordWrap(true);
    batchBar->addWidget(m_checkedLabel, 1);
    m_trashSelectedBtn = new QPushButton("Trash Selected", this);
    m_trashSelectedBtn->setEnabled(false);
    connect(m_trashSelectedBtn, &QPushButton::clicked, this, &LargeFilesView::onBatchTrashClicked);
    batchBar->addWidget(m_trashSelectedBtn);
    m_deleteSelectedBtn = new QPushButton("Delete Selected", this);
    m_deleteSelectedBtn->setEnabled(false);
    connect(m_deleteSelectedBtn, &QPushButton::clicked, this, &LargeFilesView::onBatchDeleteClicked);
    batchBar->addWidget(m_deleteSelectedBtn);
    main->addLayout(batchBar);

    m_statusLabel = new QLabel("No scan loaded. Scan a drive first.", this);
    m_statusLabel->setWordWrap(true);
    main->addWidget(m_statusLabel);

    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels({"Name", "Size", "Path", "Modified"});
    m_model->setSortRole(Qt::UserRole);
    connect(m_model, &QStandardItemModel::itemChanged,
            this, &LargeFilesView::onCheckStateChanged);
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
            this, &LargeFilesView::onCustomContextMenu);
    auto* header = m_tableView->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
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
        // v2.3: the Name column is the tick column — checked rows are
        // the batch. Check state travels with the item when sorted.
        nameItem->setCheckable(true);
        nameItem->setCheckState(Qt::Unchecked);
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
    // Batch state follows the table: every path that refreshes the row
    // selection (setScanResult, showResults) also refreshes the checked
    // count, so the batch buttons can never stay enabled on stale rows.
    updateBatchState();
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

// v2.3 — batch (tick-and-select) + right-click menu -----------------------

QStringList LargeFilesView::checkedPaths() const {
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

qint64 LargeFilesView::checkedBytes() const {
    qint64 total = 0;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem* item = m_model->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            total += m_model->data(m_model->index(row, 1), Qt::UserRole).toLongLong();
        }
    }
    return total;
}

void LargeFilesView::updateBatchState() {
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

void LargeFilesView::onCheckStateChanged(QStandardItem* item) {
    Q_UNUSED(item);
    updateBatchState();
}

void LargeFilesView::onSelectAllClicked() {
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

void LargeFilesView::onSelectNoneClicked() {
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (QStandardItem* item = m_model->item(row, 0)) {
            item->setCheckState(Qt::Unchecked);
        }
    }
    m_model->blockSignals(false);
    updateBatchState();
}

void LargeFilesView::onBatchTrashClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchTrashRequested(paths);
    }
}

void LargeFilesView::onBatchDeleteClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchDeleteRequested(paths);
    }
}

void LargeFilesView::onCustomContextMenu(const QPoint& pos) {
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
