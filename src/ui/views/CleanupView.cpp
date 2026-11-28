// DiskLens-Qt v2 — CleanupView implementation.
// This view deletes nothing: actions are signals for the parent.
#include "ui/views/CleanupView.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QDateTime>

CleanupView::CleanupView(QWidget* parent) : QWidget(parent) {
    setupUI();
    connect(m_tree, &QTreeWidget::itemChanged,
            this, &CleanupView::onItemCheckChanged);
    connect(m_safeCheck, &QCheckBox::toggled, this, [this](bool checked) {
        setGroupChecked(SafetyGroup::Safe, checked);
    });
    connect(m_reviewCheck, &QCheckBox::toggled, this, [this](bool checked) {
        setGroupChecked(SafetyGroup::Review, checked);
    });
    connect(m_trashBtn, &QPushButton::clicked, this, &CleanupView::onMoveToTrashClicked);
    connect(m_deleteBtn, &QPushButton::clicked, this, &CleanupView::onDeleteClicked);
}

void CleanupView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    m_rootNode = root;
    if (!root) { clear(); return; }
    m_items = classify(root);
    populate(m_items);
    m_statusLabel->setText(QString("Found %1 clutter items under %2.")
                               .arg(m_items.size()).arg(root->getPath()));
    updateReclaimable();
}

void CleanupView::clear() {
    m_rootNode.reset();
    m_items.clear();
    m_tree->clear();
    m_reclaimableLabel->setText("Reclaimable: 0 B");
    m_statusLabel->setText("No scan loaded. Scan a drive first.");
    m_trashBtn->setEnabled(false);
    m_deleteBtn->setEnabled(false);
}

void CleanupView::setupUI() {
    QVBoxLayout* main = new QVBoxLayout(this);
    main->setContentsMargins(16, 16, 16, 16);

    QLabel* title = new QLabel("Cleanup Centre");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    QLabel* desc = new QLabel(
        "Clutter grouped by safety. \"Safe to clear\" is checked by default; "
        "\"Review first\" needs your decision; \"Archive, don't delete\" is "
        "shown for awareness and cannot be selected here.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    QHBoxLayout* groupBar = new QHBoxLayout();
    m_safeCheck = new QCheckBox("Safe to clear");
    m_safeCheck->setChecked(true);
    m_safeCheck->setTristate(true);
    m_reviewCheck = new QCheckBox("Review first");
    m_reviewCheck->setChecked(false);
    m_reviewCheck->setTristate(true);
    groupBar->addWidget(m_safeCheck);
    groupBar->addWidget(m_reviewCheck);
    groupBar->addStretch();
    main->addLayout(groupBar);

    m_tree = new QTreeWidget();
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({"Item", "Size", "Why this group"});
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    // v2.3: Size sizes to its contents; Item and "Why this group" share
    // the rest (the old code stretched only column 0 and the last one).
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setAlternatingRowColors(true);
    // v2.3: right-click menu — the tree had none at all.
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::customContextMenuRequested,
            this, &CleanupView::onCustomContextMenu);
    main->addWidget(m_tree, 1);

    m_reclaimableLabel = new QLabel("Reclaimable: 0 B");
    main->addWidget(m_reclaimableLabel);

    m_statusLabel = new QLabel("No scan loaded. Scan a drive first.");
    m_statusLabel->setWordWrap(true);
    main->addWidget(m_statusLabel);

    QHBoxLayout* actionBar = new QHBoxLayout();
    m_trashBtn = new QPushButton("Move to Trash");
    m_deleteBtn = new QPushButton("Delete Permanently");
    m_deleteBtn->setStyleSheet("color: #f87171;");
    m_trashBtn->setEnabled(false);
    m_deleteBtn->setEnabled(false);
    actionBar->addWidget(m_trashBtn);
    actionBar->addWidget(m_deleteBtn);
    actionBar->addStretch();
    main->addLayout(actionBar);
}

QString CleanupView::groupTitle(SafetyGroup group) {
    switch (group) {
        case SafetyGroup::Safe:    return "Safe to clear";
        case SafetyGroup::Review:  return "Review first";
        case SafetyGroup::Archive: return "Archive, don't delete";
    }
    return "";
}

bool CleanupView::isOld(const std::shared_ptr<FileSystemNode>& node) {
    if (!node || !node->getLastModified().isValid()) return false;
    return node->getLastModified() < QDateTime::currentDateTime().addDays(-kOldDays);
}

bool CleanupView::isUnderDownloads(const std::shared_ptr<FileSystemNode>& node) {
    auto parent = node ? node->getParent() : nullptr;
    while (parent) {
        if (parent->getName().compare("Downloads", Qt::CaseInsensitive) == 0) return true;
        parent = parent->getParent();
    }
    return false;
}

QVector<CleanupView::ClutterItem> CleanupView::classify(std::shared_ptr<FileSystemNode> root) const {
    QVector<ClutterItem> items;
    if (!root) return items;

    static const QStringList archiveExts = {"zip", "rar", "7z", "tar", "gz", "bz2", "xz", "iso"};
    // Iterative traversal (no recursion): the scanned tree can be deep.
    QVector<std::shared_ptr<FileSystemNode>> stack{root};
    while (!stack.isEmpty()) {
        auto node = stack.takeLast();
        for (const auto& child : node->getChildren()) stack.append(child);
        if (node == root) continue;

        if (node->isDirectory()) {
            if (node->getChildren().isEmpty() && node->getSize() == 0) {
                items.append({node->getPath(), node->getName(), 0,
                              "Empty folder", SafetyGroup::Safe});
            }
            continue;
        }

        const QString ext = node->getExtension().toLower();
        const QString name = node->getName();
        const QString lowerName = name.toLower();
        const bool old = isOld(node);

        if (ext == "tmp" || ext == "temp" || name.endsWith('~')) {
            items.append({node->getPath(), name, node->getSize(),
                          "Temporary file", SafetyGroup::Safe});
        } else if ((ext == "msi" || ext == "exe") && isUnderDownloads(node)) {
            items.append({node->getPath(), name, node->getSize(),
                          "Installer in Downloads — may be needed again", SafetyGroup::Review});
        } else if (archiveExts.contains(ext)) {
            if (old) {
                items.append({node->getPath(), name, node->getSize(),
                              QString("Archive, not modified in %1 days").arg(kOldDays),
                              SafetyGroup::Review});
            } else {
                items.append({node->getPath(), name, node->getSize(),
                              "Recent archive — kept for now", SafetyGroup::Archive});
            }
        } else if ((lowerName.contains("screenshot") || lowerName.contains("screen shot"))
                   && (ext == "png" || ext == "jpg" || ext == "jpeg")) {
            if (old) {
                items.append({node->getPath(), name, node->getSize(),
                              QString("Screenshot, not modified in %1 days").arg(kOldDays),
                              SafetyGroup::Review});
            } else {
                items.append({node->getPath(), name, node->getSize(),
                              "Recent screenshot — kept for now", SafetyGroup::Archive});
            }
        }
    }
    return items;
}

void CleanupView::populate(const QVector<ClutterItem>& items) {
    m_updatingChecks = true;
    m_tree->clear();

    QTreeWidgetItem* safeGroup = new QTreeWidgetItem(m_tree, {groupTitle(SafetyGroup::Safe), "", ""});
    QTreeWidgetItem* reviewGroup = new QTreeWidgetItem(m_tree, {groupTitle(SafetyGroup::Review), "", ""});
    QTreeWidgetItem* archiveGroup = new QTreeWidgetItem(m_tree, {groupTitle(SafetyGroup::Archive), "", ""});
    safeGroup->setExpanded(true);
    reviewGroup->setExpanded(true);
    archiveGroup->setExpanded(true);

    for (const auto& item : items) {
        QTreeWidgetItem* parent = nullptr;
        bool checked = false;
        bool actionable = true;
        switch (item.group) {
            case SafetyGroup::Safe:    parent = safeGroup; checked = true; break;
            case SafetyGroup::Review:  parent = reviewGroup; checked = false; break;
            case SafetyGroup::Archive: parent = archiveGroup; checked = false; actionable = false; break;
        }
        QTreeWidgetItem* row = new QTreeWidgetItem(parent,
            {item.name, formatBytes(item.size), item.reason});
        row->setData(0, Qt::UserRole, item.path);
        row->setData(0, Qt::UserRole + 1, item.size);
        row->setData(0, Qt::UserRole + 2, static_cast<int>(item.group));
        if (actionable) {
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
            row->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
        } else {
            // Archive rows are visible but not selectable for deletion.
            row->setDisabled(true);
        }
        row->setToolTip(0, item.path);
    }

    m_updatingChecks = false;
    const bool hasItems = !items.isEmpty();
    m_trashBtn->setEnabled(hasItems);
    m_deleteBtn->setEnabled(hasItems);
}

void CleanupView::setGroupChecked(SafetyGroup group, bool checked) {
    m_updatingChecks = true;
    for (int g = 0; g < m_tree->topLevelItemCount(); g++) {
        QTreeWidgetItem* groupItem = m_tree->topLevelItem(g);
        for (int i = 0; i < groupItem->childCount(); i++) {
            QTreeWidgetItem* child = groupItem->child(i);
            if (child->data(0, Qt::UserRole + 2).toInt() == static_cast<int>(group)
                && (child->flags() & Qt::ItemIsUserCheckable)) {
                child->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
            }
        }
    }
    m_updatingChecks = false;
    updateReclaimable();
}

void CleanupView::onItemCheckChanged(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column);
    if (m_updatingChecks || !item || !item->parent()) return;
    updateReclaimable();
    // Mirror the group state into the per-group checkbox.
    const int group = item->data(0, Qt::UserRole + 2).toInt();
    QTreeWidgetItem* groupItem = item->parent();
    int checkedCount = 0, checkableCount = 0;
    for (int i = 0; i < groupItem->childCount(); i++) {
        QTreeWidgetItem* child = groupItem->child(i);
        if (!(child->flags() & Qt::ItemIsUserCheckable)) continue;
        checkableCount++;
        if (child->checkState(0) == Qt::Checked) checkedCount++;
    }
    m_updatingChecks = true;
    QCheckBox* box = (group == static_cast<int>(SafetyGroup::Safe)) ? m_safeCheck : m_reviewCheck;
    if (checkableCount == 0) {
        box->setCheckState(Qt::Unchecked);
    } else if (checkedCount == 0) {
        box->setCheckState(Qt::Unchecked);
    } else if (checkedCount == checkableCount) {
        box->setCheckState(Qt::Checked);
    } else {
        box->setCheckState(Qt::PartiallyChecked);
    }
    m_updatingChecks = false;
}

QStringList CleanupView::checkedActionablePaths() const {
    QStringList paths;
    for (int g = 0; g < m_tree->topLevelItemCount(); g++) {
        QTreeWidgetItem* groupItem = m_tree->topLevelItem(g);
        for (int i = 0; i < groupItem->childCount(); i++) {
            QTreeWidgetItem* child = groupItem->child(i);
            if ((child->flags() & Qt::ItemIsUserCheckable)
                && child->checkState(0) == Qt::Checked) {
                paths.append(child->data(0, Qt::UserRole).toString());
            }
        }
    }
    return paths;
}

void CleanupView::updateReclaimable() {
    qint64 total = 0;
    int count = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); g++) {
        QTreeWidgetItem* groupItem = m_tree->topLevelItem(g);
        for (int i = 0; i < groupItem->childCount(); i++) {
            QTreeWidgetItem* child = groupItem->child(i);
            if ((child->flags() & Qt::ItemIsUserCheckable)
                && child->checkState(0) == Qt::Checked) {
                total += child->data(0, Qt::UserRole + 1).toLongLong();
                count++;
            }
        }
    }
    m_reclaimableLabel->setText(QString("Reclaimable: %1 (%2 checked items)")
                                    .arg(formatBytes(total)).arg(count));
}

void CleanupView::onMoveToTrashClicked() {
    const QStringList paths = checkedActionablePaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, "Nothing Selected", "Check at least one item first.");
        return;
    }
    // The parent performs the move via FileOperationService::moveToTrash().
    emit moveToTrashRequested(paths);
}

void CleanupView::onDeleteClicked() {
    const QStringList paths = checkedActionablePaths();
    if (paths.isEmpty()) {
        QMessageBox::information(this, "Nothing Selected", "Check at least one item first.");
        return;
    }
    // The parent must show DeleteDialog and then call the guarded
    // FileOperationService::deletePermanently() for each confirmed path.
    emit deletePermanentlyRequested(paths);
}

QString CleanupView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}

// v2.3 — right-click menu --------------------------------------------------
void CleanupView::onCustomContextMenu(const QPoint& pos) {
    // The row under the cursor, never a stale selection. Group headers
    // (no parent) and empty space get the global menu below.
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    QMenu menu(this);
    if (item && item->parent()) {
        const QString path = item->data(0, Qt::UserRole).toString();
        m_tree->setCurrentItem(item);
        QAction* openAction = menu.addAction("Open");
        QAction* analyseAction = menu.addAction("Analyse");
        QAction* duplicatesAction = menu.addAction("Find Duplicates");
        QAction* organiseAction = menu.addAction("Organise");
        // Archive rows are shown for awareness and are not actionable:
        // they can be inspected, but not renamed or deleted from here.
        const bool actionable = (item->flags() & Qt::ItemIsUserCheckable);
        QAction* renameAction = menu.addAction("Rename");
        QAction* deleteAction = menu.addAction("Delete");
        if (!actionable) {
            renameAction->setEnabled(false);
            deleteAction->setEnabled(false);
        }
        menu.addSeparator();
        QAction* trashCheckedAction = menu.addAction("Move Checked to Recycle Bin");
        QAction* deleteCheckedAction = menu.addAction("Delete Checked Permanently");
        const bool hasChecked = !checkedActionablePaths().isEmpty();
        trashCheckedAction->setEnabled(hasChecked);
        deleteCheckedAction->setEnabled(hasChecked);
        menu.addSeparator();
        QAction* selectAllAction = menu.addAction("Select All");
        QAction* selectNoneAction = menu.addAction("Select None");
        QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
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
            onMoveToTrashClicked();
        } else if (chosen == deleteCheckedAction) {
            onDeleteClicked();
        } else if (chosen == selectAllAction) {
            setGroupChecked(SafetyGroup::Safe, true);
            setGroupChecked(SafetyGroup::Review, true);
        } else if (chosen == selectNoneAction) {
            setGroupChecked(SafetyGroup::Safe, false);
            setGroupChecked(SafetyGroup::Review, false);
        }
        return;
    }
    // Empty space / group header: Select All / None and Refresh
    // (re-classify from the current scan root; a safe no-op with no scan).
    QAction* selectAllAction = menu.addAction("Select All");
    QAction* selectNoneAction = menu.addAction("Select None");
    menu.addSeparator();
    QAction* refreshAction = menu.addAction("Refresh");
    QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (chosen == selectAllAction) {
        setGroupChecked(SafetyGroup::Safe, true);
        setGroupChecked(SafetyGroup::Review, true);
    } else if (chosen == selectNoneAction) {
        setGroupChecked(SafetyGroup::Safe, false);
        setGroupChecked(SafetyGroup::Review, false);
    } else if (chosen == refreshAction) {
        setScanResult(m_rootNode);
    }
}
