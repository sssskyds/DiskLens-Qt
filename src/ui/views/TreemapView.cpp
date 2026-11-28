#include "ui/views/TreemapView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>

TreemapView::TreemapView(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
}

void TreemapView::setupUI() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    auto headerLayout = new QHBoxLayout();
    auto titleLabel = new QLabel("Space Map", this);
    titleLabel->setProperty("class", "heading-1");
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();

    auto modeLabel = new QLabel("Colour by:", this);
    modeLabel->setProperty("class", "muted-text");
    headerLayout->addWidget(modeLabel);
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem("File Category");
    m_modeCombo->addItem("Folder Depth");
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TreemapView::onColorModeChanged);
    headerLayout->addWidget(m_modeCombo);
    mainLayout->addLayout(headerLayout);

    m_hoveredPathLabel = new QLabel("Hover over a block to view its path.", this);
    m_hoveredPathLabel->setProperty("class", "muted-text");
    mainLayout->addWidget(m_hoveredPathLabel);

    m_treemapWidget = new TreemapWidget(this);
    connect(m_treemapWidget, &TreemapWidget::nodeHovered,
            this, &TreemapView::onNodeHovered);
    connect(m_treemapWidget, &TreemapWidget::nodeClicked,
            this, &TreemapView::onNodeClicked);
    connect(m_treemapWidget, &TreemapWidget::nodeDoubleClicked,
            this, &TreemapView::onNodeDoubleClicked);
    // v2.3: right-click menu — the treemap had none at all. The menu
    // selects the cell itself (onCustomContextMenu emits nodeSelected)
    // because a right press no longer fires nodeClicked.
    m_treemapWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_treemapWidget, &TreemapWidget::customContextMenuRequested,
            this, &TreemapView::onCustomContextMenu);
    mainLayout->addWidget(m_treemapWidget, 1);
}

void TreemapView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    m_treemapWidget->setRootNode(root);
    m_selectedNode.reset();
    m_hoveredPathLabel->setText("Hover over a block to view its path.");
}

void TreemapView::clear() {
    m_selectedNode.reset();
    m_treemapWidget->clear();
    m_hoveredPathLabel->setText("Hover over a block to view its path.");
}

void TreemapView::onNodeHovered(std::shared_ptr<FileSystemNode> node) {
    m_hoveredPathLabel->setText(node ? node->getPath()
                                     : QStringLiteral("Hover over a block to view its path."));
}

void TreemapView::onNodeClicked(std::shared_ptr<FileSystemNode> node) {
    if (!node) {
        return;
    }
    m_selectedNode = node;
    emit nodeSelected(node);
}

void TreemapView::onNodeDoubleClicked(std::shared_ptr<FileSystemNode> node) {
    if (!node) {
        return;
    }
    if (node->isDirectory()) {
        emit navigateRequested(node->getPath());
    } else {
        emit openFileRequested(node->getPath());
    }
}

void TreemapView::onColorModeChanged(int index) {
    m_treemapWidget->setColorMode(
        static_cast<TreemapWidget::ColorMode>(index));
}

// v2.3 — right-click menu --------------------------------------------------
void TreemapView::onCustomContextMenu(const QPoint& pos) {
    // Hit-test from this event's own position; nodeAt() returns nullptr
    // for empty space and for synthetic "Other" cells, which get no menu.
    const auto node = m_treemapWidget->nodeAt(pos);
    if (!node || node->getPath().isEmpty()) {
        return;
    }
    const QString path = node->getPath();
    // v2.3: a right press no longer selects the cell (TreemapWidget
    // only emits nodeClicked for the left button), so select it here —
    // the Details pane follows the menu, like the Browser menu does.
    m_selectedNode = node;
    emit nodeSelected(node);
    QMenu menu(this);
    QAction* openAction = menu.addAction(node->isDirectory() ? "Open Folder" : "Open");
    QAction* analyseAction = menu.addAction("Analyse");
    QAction* duplicatesAction = menu.addAction("Find Duplicates");
    QAction* organiseAction = menu.addAction("Organise");
    QAction* renameAction = menu.addAction("Rename");
    menu.addSeparator();
    QAction* deleteAction = menu.addAction("Delete");
    QAction* chosen = menu.exec(m_treemapWidget->mapToGlobal(pos));
    if (chosen == openAction) {
        if (node->isDirectory()) {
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
