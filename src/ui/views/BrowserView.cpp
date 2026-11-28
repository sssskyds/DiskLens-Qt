#include "ui/views/BrowserView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QAction>
#include <QItemSelectionModel>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QApplication>
#include <QLocale>
#include <QStyle>
#include <algorithm>

// ---------------------------------------------------------------------------
// FileTableModel
// ---------------------------------------------------------------------------

FileTableModel::FileTableModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

void FileTableModel::setItems(const QVector<std::shared_ptr<FileSystemNode>>& items) {
    beginResetModel();
    m_allItems = items;
    applyFilterAndSort();
    endResetModel();
}

void FileTableModel::setFilter(const QString& text) {
    if (text == m_filter) {
        return;
    }
    beginResetModel();
    m_filter = text;
    applyFilterAndSort();
    endResetModel();
}

std::shared_ptr<FileSystemNode> FileTableModel::nodeAt(int row) const {
    if (row < 0 || row >= m_visibleItems.size()) {
        return nullptr;
    }
    return m_visibleItems[row];
}

std::shared_ptr<FileSystemNode> FileTableModel::nodeAt(const QModelIndex& index) const {
    if (!index.isValid()) {
        return nullptr;
    }
    return nodeAt(index.row());
}

int FileTableModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_visibleItems.size();
}

int FileTableModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant FileTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid()) {
        return QVariant();
    }
    auto node = nodeAt(index.row());
    if (!node) {
        return QVariant();
    }

    // Numeric sorting key: raw values on Qt::UserRole, never formatted text.
    if (role == Qt::UserRole) {
        switch (index.column()) {
            case NameColumn: return node->getName();
            case SizeColumn: return node->getSize();
            case TypeColumn:
                return node->isDirectory() ? QStringLiteral("Folder")
                                           : node->getExtension();
            case ModifiedColumn: return node->getLastModified();
            case PathColumn: return node->getPath();
            default: return QVariant();
        }
    }

    if (role == Qt::DecorationRole && index.column() == NameColumn) {
        static QFileIconProvider iconProvider;
        if (node->isDirectory()) {
            return QApplication::style()->standardIcon(QStyle::SP_DirIcon);
        }
        return iconProvider.icon(QFileInfo(node->getPath()));
    }

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case NameColumn: return node->getName();
            case SizeColumn: {
                // v2.2: folders show their real (descendant) size.
                // FileSystemNode::addSize() already propagates file sizes
                // up the parent chain during the scan, so getSize() on a
                // directory is the sum of everything scanned under it.
                // A partially-scanned directory is a LOWER BOUND: prefix
                // it with "≥"; a pruned directory whose contents were
                // never entered (size still 0) says so instead of "—".
                if (!node->isDirectory()) {
                    return formatBytes(node->getSize());
                }
                if (node->isPartiallyScanned()) {
                    if (node->getSize() <= 0) {
                        return QStringLiteral("not scanned");
                    }
                    return QStringLiteral("≥ %1").arg(formatBytes(node->getSize()));
                }
                return formatBytes(node->getSize());
            }
            case TypeColumn:
                return node->isDirectory()
                    ? QStringLiteral("Folder")
                    : (node->getExtension().isEmpty() ? QStringLiteral("File")
                                                      : node->getExtension());
            case ModifiedColumn: {
                const QDateTime dt = node->getLastModified();
                // Qt 6 removed Qt::DefaultLocaleShortDate; use QLocale().
                return dt.isValid() ? QLocale().toString(dt, QLocale::ShortFormat)
                                    : QStringLiteral("Unknown");
            }
            case PathColumn: return node->getPath();
            default: return QVariant();
        }
    }

    if (role == Qt::ToolTipRole && index.column() == SizeColumn
        && node->isDirectory() && node->isPartiallyScanned()) {
        return QStringLiteral("Only partly scanned (scan depth limit) — "
                              "this size is a lower bound. Raise the scan "
                              "depth in the toolbar and rescan for the full size.");
    }

    if (role == Qt::TextAlignmentRole && index.column() == SizeColumn) {
        return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
    }
    return QVariant();
}

QVariant FileTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    switch (section) {
        case NameColumn: return QStringLiteral("Name");
        case SizeColumn: return QStringLiteral("Size");
        case TypeColumn: return QStringLiteral("Type");
        case ModifiedColumn: return QStringLiteral("Modified");
        case PathColumn: return QStringLiteral("Path");
        default: return QVariant();
    }
}

void FileTableModel::sort(int column, Qt::SortOrder order) {
    if (column < 0 || column >= ColumnCount) {
        return;
    }
    m_sortColumn = column;
    m_sortOrder = order;
    beginResetModel();
    applyFilterAndSort();
    endResetModel();
}

void FileTableModel::applyFilterAndSort() {
    m_visibleItems.clear();
    for (const auto& item : m_allItems) {
        if (!item) {
            continue;
        }
        if (!m_filter.isEmpty()
            && !item->getName().contains(m_filter, Qt::CaseInsensitive)) {
            continue;
        }
        m_visibleItems.push_back(item);
    }
    // Stable sort on the raw UserRole value; name breaks ties so the order
    // is deterministic run to run.
    std::stable_sort(m_visibleItems.begin(), m_visibleItems.end(),
                     [this](const auto& a, const auto& b) {
        QVariant va;
        QVariant vb;
        switch (m_sortColumn) {
            case SizeColumn: va = a->getSize(); vb = b->getSize(); break;
            case ModifiedColumn: va = a->getLastModified(); vb = b->getLastModified(); break;
            case TypeColumn:
                va = a->isDirectory() ? QStringLiteral("Folder") : a->getExtension();
                vb = b->isDirectory() ? QStringLiteral("Folder") : b->getExtension();
                break;
            case PathColumn: va = a->getPath(); vb = b->getPath(); break;
            case NameColumn:
            default: va = a->getName(); vb = b->getName(); break;
        }
        bool less = false;
        if (va.typeId() == QMetaType::LongLong && vb.typeId() == QMetaType::LongLong) {
            less = va.toLongLong() < vb.toLongLong();
        } else if (va.typeId() == QMetaType::QDateTime) {
            less = va.toDateTime() < vb.toDateTime();
        } else {
            less = va.toString().compare(vb.toString(), Qt::CaseInsensitive) < 0;
        }
        if (va != vb) {
            return m_sortOrder == Qt::AscendingOrder ? less : !less;
        }
        return a->getName().compare(b->getName(), Qt::CaseInsensitive) < 0;
    });
}

QString FileTableModel::formatBytes(qint64 bytes) {
    if (bytes < 0) {
        bytes = 0;
    }
    double size = static_cast<double>(bytes);
    const QStringList units = {"B", "KB", "MB", "GB", "TB", "PB"};
    int u = 0;
    while (size >= 1024.0 && u < units.size() - 1) {
        size /= 1024.0;
        ++u;
    }
    return QString::number(size, 'f', u > 0 ? 1 : 0) + " " + units[u];
}

// ---------------------------------------------------------------------------
// BrowserView
// ---------------------------------------------------------------------------

BrowserView::BrowserView(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
}

void BrowserView::setupUI() {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 12);
    layout->setSpacing(8);

    auto filterRow = new QHBoxLayout();
    auto filterLabel = new QLabel("Filter:", this);
    filterLabel->setProperty("class", "muted-text");
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Filter by name in this folder...");
    m_filterEdit->setClearButtonEnabled(true);
    connect(m_filterEdit, &QLineEdit::textChanged,
            this, &BrowserView::onSearchTextChanged);
    filterRow->addWidget(filterLabel);
    filterRow->addWidget(m_filterEdit, 1);
    layout->addLayout(filterRow);

    m_model = new FileTableModel(this);

    m_tableView = new QTableView(this);
    m_tableView->setModel(m_model);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableView->setAlternatingRowColors(true);
    m_tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tableView->verticalHeader()->setVisible(false);
    // v2.3: auto-fit — Name stretches with the window, Size / Type /
    // Modified size to their contents. The old setStretchLastSection
    // stretched Modified (a date) instead of Name, and fixed widths
    // left a gap / clipped Name on narrow windows.
    auto* header = m_tableView->horizontalHeader();
    header->setSectionResizeMode(FileTableModel::NameColumn, QHeaderView::Stretch);
    header->setSectionResizeMode(FileTableModel::SizeColumn, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(FileTableModel::TypeColumn, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(FileTableModel::ModifiedColumn, QHeaderView::ResizeToContents);
    m_tableView->setColumnWidth(FileTableModel::NameColumn, 260);
    m_tableView->setColumnWidth(FileTableModel::SizeColumn, 100);
    m_tableView->setColumnWidth(FileTableModel::TypeColumn, 110);
    m_tableView->setColumnWidth(FileTableModel::ModifiedColumn, 150);
    connect(m_tableView, &QTableView::doubleClicked,
            this, &BrowserView::onDoubleClicked);
    connect(m_tableView, &QTableView::customContextMenuRequested,
            this, &BrowserView::onCustomContextMenu);
    connect(m_tableView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &BrowserView::onSelectionChanged);
    layout->addWidget(m_tableView, 1);

    // Grid view shares the same model: icon mode, Name column only.
    m_gridView = new QListView(this);
    m_gridView->setModel(m_model);
    m_gridView->setModelColumn(FileTableModel::NameColumn);
    m_gridView->setViewMode(QListView::IconMode);
    m_gridView->setResizeMode(QListView::Adjust);
    m_gridView->setMovement(QListView::Static);
    m_gridView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_gridView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_gridView->setIconSize(QSize(48, 48));
    m_gridView->setGridSize(QSize(110, 96));
    m_gridView->hide();
    connect(m_gridView, &QListView::doubleClicked,
            this, &BrowserView::onDoubleClicked);
    connect(m_gridView, &QListView::customContextMenuRequested,
            this, &BrowserView::onCustomContextMenu);
    connect(m_gridView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &BrowserView::onSelectionChanged);
    layout->addWidget(m_gridView, 1);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setProperty("class", "muted-text");
    layout->addWidget(m_statusLabel);

    m_emptyLabel = new QLabel("Scan a drive first", this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setProperty("class", "muted-text");
    layout->addWidget(m_emptyLabel);
    updateEmptyState();
}

void BrowserView::setViewMode(int mode) {
    // 0 = List, 1 = Grid. Mode 2 (Treemap) is handled by MainWindow's
    // stacked widget; this view only switches between its two sub-views.
    const bool grid = (mode == 1);
    m_tableView->setVisible(!grid);
    m_gridView->setVisible(grid);
}

void BrowserView::setFilter(const QString& text) {
    m_filterEdit->setText(text);
}

void BrowserView::navigateToPath(const QString& path) {
    auto node = findNodeByPath(path);
    if (node && node->isDirectory()) {
        navigateTo(node, true);
    }
}

void BrowserView::setRoot(std::shared_ptr<FileSystemNode> root) {
    m_root = root;
    m_backStack.clear();
    m_forwardStack.clear();
    m_currentFolder.reset();
    if (root) {
        navigateTo(root, false);
    } else {
        m_model->setItems({});
        updateEmptyState();
    }
    emit historyChanged();
}

void BrowserView::setCurrentFolder(std::shared_ptr<FileSystemNode> folder) {
    if (folder) {
        navigateTo(folder, true);
    }
}

QString BrowserView::currentPath() const {
    return m_currentFolder ? m_currentFolder->getPath() : QString();
}

void BrowserView::navigateTo(std::shared_ptr<FileSystemNode> folder, bool recordHistory) {
    if (!folder || !folder->isDirectory()) {
        return;
    }
    if (recordHistory && m_currentFolder && m_currentFolder != folder) {
        m_backStack.push(m_currentFolder);
        m_forwardStack.clear();
    }
    m_currentFolder = folder;
    m_model->setItems(folder->getChildren());
    m_filterEdit->clear();
    updateEmptyState();
    emit currentPathChanged(folder->getPath());
    emit historyChanged();
}

void BrowserView::goBack() {
    if (m_backStack.isEmpty() || !m_currentFolder) {
        return;
    }
    m_forwardStack.push(m_currentFolder);
    auto target = m_backStack.pop();
    m_currentFolder = target;
    m_model->setItems(target->getChildren());
    updateEmptyState();
    emit currentPathChanged(target->getPath());
    emit historyChanged();
}

void BrowserView::goForward() {
    if (m_forwardStack.isEmpty() || !m_currentFolder) {
        return;
    }
    m_backStack.push(m_currentFolder);
    auto target = m_forwardStack.pop();
    m_currentFolder = target;
    m_model->setItems(target->getChildren());
    updateEmptyState();
    emit currentPathChanged(target->getPath());
    emit historyChanged();
}

void BrowserView::goUp() {
    if (!m_currentFolder) {
        return;
    }
    auto parent = m_currentFolder->getParent();
    if (parent && parent->isDirectory()) {
        navigateTo(parent, true);
    }
}

std::shared_ptr<FileSystemNode> BrowserView::findNodeByPath(const QString& path) const {
    if (!m_root || path.isEmpty()) {
        return nullptr;
    }
    // Iterative breadth-first search from the scan root.
    QVector<std::shared_ptr<FileSystemNode>> queue = {m_root};
    int head = 0;
    while (head < queue.size()) {
        auto node = queue[head++];
        if (!node) {
            continue;
        }
        if (node->getPath() == path) {
            return node;
        }
        if (node->isDirectory()) {
            for (const auto& child : node->getChildren()) {
                queue.push_back(child);
            }
        }
    }
    return nullptr;
}

void BrowserView::onDoubleClicked(const QModelIndex& index) {
    auto node = m_model->nodeAt(index);
    if (!node) {
        return;
    }
    if (node->isDirectory()) {
        navigateTo(node, true);
        emit navigateRequested(node->getPath());
    } else {
        emit openFileRequested(node->getPath());
    }
}

void BrowserView::onCustomContextMenu(const QPoint& pos) {
    // indexAt(pos): the row under the cursor, never the previously selected row.
    QAbstractItemView* view = m_gridView->isVisible()
        ? static_cast<QAbstractItemView*>(m_gridView)
        : static_cast<QAbstractItemView*>(m_tableView);
    const QModelIndex index = view->indexAt(pos);
    auto node = m_model->nodeAt(index);
    if (!node) {
        return;
    }
    view->selectionModel()->select(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);

    QMenu menu(this);
    QAction* openAction = menu.addAction("Open");
    QAction* analyseAction = menu.addAction("Analyse");
    QAction* duplicatesAction = menu.addAction("Find Duplicates");
    QAction* organiseAction = menu.addAction("Organise");
    QAction* renameAction = menu.addAction("Rename");
    menu.addSeparator();
    QAction* deleteAction = menu.addAction("Delete");
    QAction* chosen = menu.exec(view->viewport()->mapToGlobal(pos));
    const QString path = node->getPath();
    if (chosen == openAction) {
        if (node->isDirectory()) {
            navigateTo(node, true);
            emit navigateRequested(path);
        } else {
            emit openFileRequested(path);
        }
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
    }
}

void BrowserView::onSelectionChanged() {
    QAbstractItemView* view = m_gridView->isVisible()
        ? static_cast<QAbstractItemView*>(m_gridView)
        : static_cast<QAbstractItemView*>(m_tableView);
    const QModelIndexList selected = view->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        emit selectionChanged(QString());
        return;
    }
    auto node = m_model->nodeAt(selected.first());
    if (node) {
        emit selectionChanged(node->getPath());
    }
}

void BrowserView::onSearchTextChanged(const QString& text) {
    m_model->setFilter(text);
    updateEmptyState();
}

void BrowserView::updateEmptyState() {
    const bool hasRoot = m_root != nullptr;
    const bool hasRows = m_model->rowCount() > 0;
    m_emptyLabel->setVisible(!hasRoot || !hasRows);
    if (!hasRoot) {
        m_emptyLabel->setText("Scan a drive first");
        m_statusLabel->setText(QString());
    } else if (!hasRows) {
        m_emptyLabel->setText("This folder is empty");
        m_statusLabel->setText(QStringLiteral("%1").arg(currentPath()));
    } else {
        m_statusLabel->setText(QStringLiteral("%1 items — %2")
                                   .arg(m_model->rowCount())
                                   .arg(currentPath()));
    }
}

void BrowserView::clear() {
    m_root.reset();
    m_currentFolder.reset();
    m_backStack.clear();
    m_forwardStack.clear();
    m_model->setItems({});
    updateEmptyState();
    emit historyChanged();
}
