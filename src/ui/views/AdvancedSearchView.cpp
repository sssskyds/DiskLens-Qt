// DiskLens-Qt v2 — AdvancedSearchView implementation (v2.2).
#include "ui/views/AdvancedSearchView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
#include <QStandardItem>
#include <QDate>
#include <QTime>
#include <QLocale>

AdvancedSearchView::AdvancedSearchView(QWidget* parent) : QWidget(parent) {
    setupUI();
    connect(&m_searchService, &SearchService::resultsBatch,
            this, &AdvancedSearchView::onResultsBatch);
    connect(&m_searchService, &SearchService::searchFinished,
            this, &AdvancedSearchView::onSearchFinished);
    connect(&m_searchService, &SearchService::searchError,
            this, &AdvancedSearchView::onSearchError);
}

void AdvancedSearchView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    if (m_searchService.isSearching()) {
        m_searchService.cancelSearch();
    }
    m_rootNode = root;
    m_statusLabel->setText(root ? QString("Searching under: %1").arg(root->getPath())
                                : QString("No scan loaded. Scan a drive first."));
    m_searchBtn->setEnabled(root != nullptr);
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    onSelectionChanged();
}

void AdvancedSearchView::setupUI() {
    auto* main = new QVBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);

    auto* title = new QLabel("Advanced Search");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    auto* desc = new QLabel("Find files under the scan root by name, size, date or extension. "
                             "Leave a field blank to ignore it. The search reads the drive "
                             "live, so it also finds files added since the last scan.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    auto* form = new QFormLayout();
    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText("e.g. report  (filename contains)");
    form->addRow("Name contains:", m_nameEdit);

    auto* sizeRow = new QHBoxLayout();
    m_minSizeSpin = new QSpinBox(this);
    m_minSizeSpin->setRange(0, 100000000);
    m_minSizeSpin->setSuffix(" KB");
    m_minSizeSpin->setSpecialValueText("no min");
    sizeRow->addWidget(new QLabel("Min:", this));
    sizeRow->addWidget(m_minSizeSpin);
    m_maxSizeSpin = new QSpinBox(this);
    m_maxSizeSpin->setRange(0, 100000000);
    m_maxSizeSpin->setSuffix(" KB");
    m_maxSizeSpin->setSpecialValueText("no max");
    sizeRow->addWidget(new QLabel("Max:", this));
    sizeRow->addWidget(m_maxSizeSpin);
    sizeRow->addStretch();
    form->addRow("Size:", sizeRow);

    auto* dateRow = new QHBoxLayout();
    m_afterCheck = new QCheckBox("Modified after", this);
    dateRow->addWidget(m_afterCheck);
    m_afterEdit = new QDateEdit(QDate::currentDate().addMonths(-1), this);
    m_afterEdit->setCalendarPopup(true);
    m_afterEdit->setEnabled(false);
    connect(m_afterCheck, &QCheckBox::toggled, m_afterEdit, &QDateEdit::setEnabled);
    dateRow->addWidget(m_afterEdit);
    m_beforeCheck = new QCheckBox("Modified before", this);
    dateRow->addWidget(m_beforeCheck);
    m_beforeEdit = new QDateEdit(QDate::currentDate(), this);
    m_beforeEdit->setCalendarPopup(true);
    m_beforeEdit->setEnabled(false);
    connect(m_beforeCheck, &QCheckBox::toggled, m_beforeEdit, &QDateEdit::setEnabled);
    dateRow->addWidget(m_beforeEdit);
    dateRow->addStretch();
    form->addRow("Date:", dateRow);

    m_extEdit = new QLineEdit(this);
    m_extEdit->setPlaceholderText("e.g. .log, .tmp  (comma-separated, blank = any)");
    form->addRow("Extension:", m_extEdit);
    main->addLayout(form);

    auto* bar = new QHBoxLayout();
    auto* backBtn = new QPushButton("Back to Tools", this);
    connect(backBtn, &QPushButton::clicked, this, &AdvancedSearchView::backRequested);
    bar->addWidget(backBtn);
    m_searchBtn = new QPushButton("Search", this);
    m_searchBtn->setEnabled(false);
    connect(m_searchBtn, &QPushButton::clicked, this, &AdvancedSearchView::onSearchClicked);
    bar->addWidget(m_searchBtn);
    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setEnabled(false);
    connect(m_cancelBtn, &QPushButton::clicked, this, &AdvancedSearchView::onCancelClicked);
    bar->addWidget(m_cancelBtn);
    bar->addStretch();
    m_openBtn = new QPushButton("Open", this);
    m_openBtn->setEnabled(false);
    connect(m_openBtn, &QPushButton::clicked, this, &AdvancedSearchView::onOpenClicked);
    bar->addWidget(m_openBtn);
    m_deleteBtn = new QPushButton("Delete", this);
    m_deleteBtn->setEnabled(false);
    connect(m_deleteBtn, &QPushButton::clicked, this, &AdvancedSearchView::onDeleteClicked);
    bar->addWidget(m_deleteBtn);
    main->addLayout(bar);

    // v2.3: batch (tick-and-select) row — Select All / None, a live
    // count + size of the checked rows, and the batch actions. The
    // batch buttons stay disabled until at least one row is checked
    // (and a scan is loaded); see updateBatchState().
    auto* batchBar = new QHBoxLayout();
    auto* selectAllBtn = new QPushButton("Select All", this);
    connect(selectAllBtn, &QPushButton::clicked, this, &AdvancedSearchView::onSelectAllClicked);
    batchBar->addWidget(selectAllBtn);
    auto* selectNoneBtn = new QPushButton("Select None", this);
    connect(selectNoneBtn, &QPushButton::clicked, this, &AdvancedSearchView::onSelectNoneClicked);
    batchBar->addWidget(selectNoneBtn);
    m_checkedLabel = new QLabel("No files selected", this);
    m_checkedLabel->setWordWrap(true);
    batchBar->addWidget(m_checkedLabel, 1);
    m_trashSelectedBtn = new QPushButton("Trash Selected", this);
    m_trashSelectedBtn->setEnabled(false);
    connect(m_trashSelectedBtn, &QPushButton::clicked, this, &AdvancedSearchView::onBatchTrashClicked);
    batchBar->addWidget(m_trashSelectedBtn);
    m_deleteSelectedBtn = new QPushButton("Delete Selected", this);
    m_deleteSelectedBtn->setEnabled(false);
    connect(m_deleteSelectedBtn, &QPushButton::clicked, this, &AdvancedSearchView::onBatchDeleteClicked);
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
            this, &AdvancedSearchView::onCheckStateChanged);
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
            this, &AdvancedSearchView::onCustomContextMenu);
    auto* header = m_tableView->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_tableView->setColumnWidth(0, 220);
    m_tableView->setColumnWidth(1, 100);
    m_tableView->setColumnWidth(2, 320);
    connect(m_tableView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &AdvancedSearchView::onSelectionChanged);
    connect(m_tableView, &QTableView::doubleClicked,
            this, &AdvancedSearchView::onRowDoubleClicked);
    main->addWidget(m_tableView, 1);
}

void AdvancedSearchView::onSearchClicked() {
    if (!m_rootNode || m_searchService.isSearching()) {
        return;
    }
    SearchCriteria criteria;
    criteria.nameText = m_nameEdit->text().trimmed();
    if (m_minSizeSpin->value() > 0) {
        criteria.minSize = static_cast<quint64>(m_minSizeSpin->value()) * 1024ULL;
    }
    if (m_maxSizeSpin->value() > 0) {
        criteria.maxSize = static_cast<quint64>(m_maxSizeSpin->value()) * 1024ULL;
    }
    if (m_afterCheck->isChecked()) {
        criteria.modifiedAfter = QDateTime(m_afterEdit->date(), QTime(0, 0, 0));
    }
    if (m_beforeCheck->isChecked()) {
        // End of the chosen day, so "before 1 Jan" still matches 1 Jan.
        criteria.modifiedBefore = QDateTime(m_beforeEdit->date(), QTime(23, 59, 59));
    }
    const QStringList exts = m_extEdit->text().split(',', Qt::SkipEmptyParts);
    for (const QString& ext : exts) {
        criteria.extensions << ext.trimmed();
    }
    m_model->removeRows(0, m_model->rowCount());
    m_matchCount = 0;
    m_searchBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progressBar->setVisible(true);
    m_statusLabel->setText("Searching...");
    m_searchService.startSearch(m_rootNode->getPath(), criteria);
}

void AdvancedSearchView::onCancelClicked() {
    m_searchService.cancelSearch();
}

void AdvancedSearchView::appendResult(std::shared_ptr<FileSystemNode> node) {
    if (!node || node->isDirectory()) {
        return;
    }
    ++m_matchCount;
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

void AdvancedSearchView::onResultsBatch(QVector<std::shared_ptr<FileSystemNode>> results) {
    for (const auto& node : results) {
        appendResult(node);
    }
    m_statusLabel->setText(QString("Searching... %1 matches so far").arg(m_matchCount));
}

void AdvancedSearchView::onSearchFinished(qint64 totalMatches, bool wasCancelled) {
    Q_UNUSED(totalMatches);
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_searchBtn->setEnabled(m_rootNode != nullptr);
    m_statusLabel->setText(wasCancelled
        ? QString("Search cancelled — %1 matches shown (partial).").arg(m_matchCount)
        : QString("%1 matching files under %2.")
              .arg(m_matchCount).arg(m_rootNode ? m_rootNode->getPath() : QString()));
    onSelectionChanged();
}

void AdvancedSearchView::onSearchError(const QString& message) {
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_searchBtn->setEnabled(m_rootNode != nullptr);
    m_statusLabel->setText(QString("Search could not start: %1").arg(message));
}

QString AdvancedSearchView::selectedPath() const {
    const auto indexes = m_tableView->selectionModel()->selectedRows();
    if (indexes.isEmpty()) {
        return QString();
    }
    return m_model->data(m_model->index(indexes.first().row(), 0), Qt::UserRole).toString();
}

void AdvancedSearchView::onSelectionChanged() {
    const bool hasSelection = !selectedPath().isEmpty();
    m_openBtn->setEnabled(hasSelection);
    m_deleteBtn->setEnabled(hasSelection);
    // Batch state follows the table: every path that refreshes the row
    // selection (setScanResult, onSearchFinished) also refreshes the
    // checked count, so the batch buttons can never stay enabled on
    // stale rows.
    updateBatchState();
}

void AdvancedSearchView::onOpenClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

void AdvancedSearchView::onDeleteClicked() {
    const QString path = selectedPath();
    if (!path.isEmpty()) {
        emit deleteFileRequested(path);
    }
}

void AdvancedSearchView::onRowDoubleClicked(const QModelIndex& index) {
    if (index.isValid()) {
        const QString path = m_model->data(m_model->index(index.row(), 0), Qt::UserRole).toString();
        if (!path.isEmpty()) {
            emit openFileRequested(path);
        }
    }
}

QString AdvancedSearchView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}

// v2.3 — batch (tick-and-select) + right-click menu -----------------------

QStringList AdvancedSearchView::checkedPaths() const {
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

qint64 AdvancedSearchView::checkedBytes() const {
    qint64 total = 0;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QStandardItem* item = m_model->item(row, 0);
        if (item && item->checkState() == Qt::Checked) {
            total += m_model->data(m_model->index(row, 1), Qt::UserRole).toLongLong();
        }
    }
    return total;
}

void AdvancedSearchView::updateBatchState() {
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

void AdvancedSearchView::onCheckStateChanged(QStandardItem* item) {
    Q_UNUSED(item);
    updateBatchState();
}

void AdvancedSearchView::onSelectAllClicked() {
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

void AdvancedSearchView::onSelectNoneClicked() {
    m_model->blockSignals(true);
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (QStandardItem* item = m_model->item(row, 0)) {
            item->setCheckState(Qt::Unchecked);
        }
    }
    m_model->blockSignals(false);
    updateBatchState();
}

void AdvancedSearchView::onBatchTrashClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchTrashRequested(paths);
    }
}

void AdvancedSearchView::onBatchDeleteClicked() {
    const QStringList paths = checkedPaths();
    if (!paths.isEmpty()) {
        emit batchDeleteRequested(paths);
    }
}

void AdvancedSearchView::onCustomContextMenu(const QPoint& pos) {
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
    // Refresh re-runs the search with the current criteria (a safe
    // no-op when no scan is loaded).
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
        onSearchClicked();
    }
}
