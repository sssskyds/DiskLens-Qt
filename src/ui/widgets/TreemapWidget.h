#ifndef TREEMAPWIDGET_H
#define TREEMAPWIDGET_H

#include "core/models/FileSystemNode.h"
#include <QWidget>
#include <QVector>
#include <QRectF>
#include <memory>

// Squarified treemap of a scan tree.
// - Cells smaller than the minimum size are merged into a synthetic
//   "Other (N items)" node instead of being drawn as slivers.
// - Nodes deeper than kMaxDepth are likewise aggregated into "Other".
// - All sizes pass through isfinite guards (NaN / negative -> 0).
// - Hit-testing happens in mousePressEvent / mouseMoveEvent from the
//   event position itself, never from a stale hover index.
class TreemapWidget : public QWidget {
    Q_OBJECT
public:
    enum ColorMode {
        CategoryColor,
        DepthColor
    };

    explicit TreemapWidget(QWidget* parent = nullptr);
    ~TreemapWidget() override = default;

    void setRootNode(std::shared_ptr<FileSystemNode> root);
    void setColorMode(ColorMode mode);
    void clear();

    // v2.3: the node whose cell contains pos, for the right-click menu.
    // Returns nullptr for empty space AND for synthetic "Other (N
    // items)" cells — those aggregate pruned children and carry their
    // parent's path, so no file action may ever target them.
    std::shared_ptr<FileSystemNode> nodeAt(const QPoint& pos) const;

signals:
    void nodeHovered(std::shared_ptr<FileSystemNode> node);
    void nodeClicked(std::shared_ptr<FileSystemNode> node);
    void nodeDoubleClicked(std::shared_ptr<FileSystemNode> node);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct RectNode {
        std::shared_ptr<FileSystemNode> node;
        QRectF rect;
        int depth = 0;
        bool syntheticOther = false;
    };

    static constexpr int kMaxDepth = 3;
    static constexpr double kMinCellSize = 4.0; // px; smaller cells merge into Other
    static constexpr int kMaxChildrenPerLevel = 40;

    std::shared_ptr<FileSystemNode> m_rootNode;
    ColorMode m_colorMode = CategoryColor;
    QVector<RectNode> m_layoutNodes;
    int m_hoveredIndex = -1;

    void calculateLayout();
    void layoutRecursive(std::shared_ptr<FileSystemNode> node, const QRectF& rect, int depth);
    void layoutSquarified(const QVector<std::shared_ptr<FileSystemNode>>& items,
                          const QRectF& rect, int depth);
    static std::shared_ptr<FileSystemNode> makeOtherNode(
        const std::shared_ptr<FileSystemNode>& parent,
        const QVector<std::shared_ptr<FileSystemNode>>& pruned);
    static qint64 safeSize(const std::shared_ptr<FileSystemNode>& node);
    int hitTest(const QPoint& pos) const;
    QString tooltipFor(const std::shared_ptr<FileSystemNode>& node) const;
    QColor getColorForNode(const RectNode& rectNode) const;
    static QString formatBytes(qint64 bytes);
};

#endif // TREEMAPWIDGET_H
