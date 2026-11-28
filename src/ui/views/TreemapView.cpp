#include "ui/views/TreemapView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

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
