#pragma once

#include "core/FileSystemNode.h"

#include <QRectF>
#include <QWidget>
#include <memory>
#include <vector>

namespace disklens {

/**
 * Custom QPainter binary-partition squarified treemap widget for interactive
 * storage space visualization and folder drill-down.
 */
class TreemapWidget : public QWidget {
    Q_OBJECT

public:
    explicit TreemapWidget(QWidget* parent = nullptr);

    void setRootNode(const std::shared_ptr<FSNode>& root);

signals:
    void nodeActivated(const std::shared_ptr<FSNode>& node);
    void nodeHovered(const std::shared_ptr<FSNode>& node);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Tile {
        std::shared_ptr<FSNode> node;
        QRectF rect;
        QColor color;
        double sharePct = 0.0;
    };

    void computeLayout();
    void partitionSlice(const std::vector<std::shared_ptr<FSNode>>& items,
                        size_t start,
                        size_t end,
                        uint64_t sliceTotal,
                        const QRectF& bounds,
                        uint64_t rootTotal);

    std::shared_ptr<FSNode> root_;
    std::vector<Tile> tiles_;
    int hoveredIndex_ = -1;
};

} // namespace disklens
