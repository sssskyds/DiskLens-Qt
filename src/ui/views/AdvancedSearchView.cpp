// DiskLens-Qt v2 — AdvancedSearchView implementation (v2.2).
#include "ui/views/AdvancedSearchView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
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
