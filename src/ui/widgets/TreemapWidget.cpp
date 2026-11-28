#include "ui/widgets/TreemapWidget.h"

#include <QPainter>
#include <QMouseEvent>
#include <QToolTip>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
// Worst aspect ratio of a row of rectangles laid along `side` inside `rect`.
double worstRatio(const QVector<qint64>& sizes, qint64 rowTotal, double side) {
    if (rowTotal <= 0 || side <= 0.0 || !std::isfinite(side)) {
        return std::numeric_limits<double>::max();
    }
    double worst = 0.0;
    for (qint64 s : sizes) {
        if (s <= 0) {
            continue;
        }
        const double ratio = static_cast<double>(s) / static_cast<double>(rowTotal);
        const double w = side * ratio;
        const double h = static_cast<double>(rowTotal) / side;
        if (w <= 0.0 || h <= 0.0 || !std::isfinite(w) || !std::isfinite(h)) {
            return std::numeric_limits<double>::max();
        }
        worst = std::max(worst, std::max(w / h, h / w));
    }
    return worst;
}
} // namespace

TreemapWidget::TreemapWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(400, 300);
    setMouseTracking(true);
}

qint64 TreemapWidget::safeSize(const std::shared_ptr<FileSystemNode>& node) {
    if (!node) {
        return 0;
    }
    const double size = static_cast<double>(node->getSize());
    if (!std::isfinite(size) || size < 0.0) {
        return 0;
    }
    return node->getSize();
}

std::shared_ptr<FileSystemNode> TreemapWidget::makeOtherNode(
    const std::shared_ptr<FileSystemNode>& parent,
    const QVector<std::shared_ptr<FileSystemNode>>& pruned) {
    qint64 total = 0;
    for (const auto& child : pruned) {
        total += safeSize(child);
    }
    auto other = std::make_shared<FileSystemNode>(
        QStringLiteral("Other (%1 items)").arg(pruned.size()),
        parent ? parent->getPath() : QString(),
        false);
    other->setSize(total);
    other->setCategory(QStringLiteral("Other"));
    if (parent) {
        other->setParent(parent);
    }
    return other;
}

void TreemapWidget::setRootNode(std::shared_ptr<FileSystemNode> root) {
    m_rootNode = root;
    m_hoveredIndex = -1;
    calculateLayout();
    update();
}

void TreemapWidget::setColorMode(ColorMode mode) {
    m_colorMode = mode;
    update();
}

void TreemapWidget::clear() {
    m_rootNode.reset();
    m_layoutNodes.clear();
    m_hoveredIndex = -1;
    update();
}

void TreemapWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    calculateLayout();
}

void TreemapWidget::calculateLayout() {
    m_layoutNodes.clear();
    if (!m_rootNode || safeSize(m_rootNode) == 0) {
        return;
    }
    const QRectF canvasRect(5, 5, std::max(0.0, width() - 10.0), std::max(0.0, height() - 10.0));
    if (canvasRect.width() < 1.0 || canvasRect.height() < 1.0) {
        return;
    }
    layoutRecursive(m_rootNode, canvasRect, 0);
}

void TreemapWidget::layoutRecursive(std::shared_ptr<FileSystemNode> node,
                                    const QRectF& rect, int depth) {
    if (!node || !std::isfinite(rect.width()) || !std::isfinite(rect.height())
        || rect.width() < 1.0 || rect.height() < 1.0) {
        return;
    }

    RectNode rn;
    rn.node = node;
    rn.rect = rect;
    rn.depth = depth;
    m_layoutNodes.push_back(rn);

    if (depth >= kMaxDepth) {
        return; // deeper nodes are already aggregated into "Other" below
    }

    // Children with a usable size, largest first.
    QVector<std::shared_ptr<FileSystemNode>> children;
    qint64 totalChildSize = 0;
    for (const auto& child : node->getChildren()) {
        if (child && safeSize(child) > 0) {
            children.push_back(child);
            totalChildSize += safeSize(child);
        }
    }
    if (children.isEmpty() || totalChildSize <= 0) {
        return;
    }
    std::sort(children.begin(), children.end(), [](const auto& a, const auto& b) {
        return safeSize(a) > safeSize(b);
    });

    // Prune: beyond the per-level cap, or (at the depth limit) every child
    // below this level, is aggregated into one synthetic "Other" node.
    QVector<std::shared_ptr<FileSystemNode>> shown;
    QVector<std::shared_ptr<FileSystemNode>> pruned;
    for (const auto& child : children) {
        if (depth + 1 >= kMaxDepth) {
            pruned.push_back(child); // whole subtree folds into Other
        } else if (shown.size() < static_cast<size_t>(kMaxChildrenPerLevel)) {
            shown.push_back(child);
        } else {
            pruned.push_back(child);
        }
    }
    if (!pruned.isEmpty()) {
        shown.push_back(makeOtherNode(node, pruned));
        std::sort(shown.begin(), shown.end(), [](const auto& a, const auto& b) {
            return safeSize(a) > safeSize(b);
        });
    }

    layoutSquarified(shown, rect, depth);
}

void TreemapWidget::layoutSquarified(
    const QVector<std::shared_ptr<FileSystemNode>>& items,
    const QRectF& rect, int depth) {
    if (items.isEmpty()) {
        return;
    }
    qint64 total = 0;
    for (const auto& item : items) {
        total += safeSize(item);
    }
    if (total <= 0) {
        return;
    }

    // Squarified layout: pack rows along the shorter side, keeping each
    // row's worst aspect ratio as close to 1 as possible.
    QRectF remaining = rect;
    double remainingTotal = static_cast<double>(total);
    int index = 0;
    while (index < items.size() && remaining.width() >= 1.0 && remaining.height() >= 1.0
           && remainingTotal > 0.0) {
        const bool horizontal = remaining.width() >= remaining.height();
        const double side = horizontal ? remaining.height() : remaining.width();

        // Grow the row while the worst aspect ratio improves.
        QVector<qint64> rowSizes;
        qint64 rowTotal = 0;
        int rowEnd = index;
        double bestWorst = std::numeric_limits<double>::max();
        while (rowEnd < items.size()) {
            const qint64 s = safeSize(items[rowEnd]);
            if (s <= 0) {
                ++rowEnd;
                continue;
            }
            QVector<qint64> trial = rowSizes;
            trial.push_back(s);
            const double worst = worstRatio(trial, rowTotal + s, side);
            if (!rowSizes.isEmpty() && worst > bestWorst) {
                break;
            }
            rowSizes = trial;
            rowTotal += s;
            bestWorst = worst;
            ++rowEnd;
        }
        if (rowSizes.isEmpty()) {
            break;
        }

        const double rowFraction = static_cast<double>(rowTotal) / remainingTotal;
        double offset = 0.0;
        for (int i = 0; i < rowSizes.size(); ++i) {
            const auto& item = items[index + i];
            const double frac = static_cast<double>(rowSizes[i]) / static_cast<double>(rowTotal);
            QRectF cell;
            if (horizontal) {
                const double rowWidth = remaining.width() * rowFraction;
                const double oldRight = remaining.x() + remaining.width();
                cell = QRectF(remaining.x(), remaining.y() + offset,
                              rowWidth, remaining.height() * frac);
                offset += remaining.height() * frac;
                if (i == rowSizes.size() - 1) {
                    remaining.setX(remaining.x() + rowWidth);
                    remaining.setWidth(oldRight - remaining.x());
                }
            } else {
                const double rowHeight = remaining.height() * rowFraction;
                const double oldBottom = remaining.y() + remaining.height();
                cell = QRectF(remaining.x() + offset, remaining.y(),
                              remaining.width() * frac, rowHeight);
                offset += remaining.width() * frac;
                if (i == rowSizes.size() - 1) {
                    remaining.setY(remaining.y() + rowHeight);
                    remaining.setHeight(oldBottom - remaining.y());
                }
            }
            // Minimum cell size: merge would-be slivers by skipping the
            // recursion (the cell is still drawn, labelled "Other" if tiny).
            const QRectF padded = cell.adjusted(1, 1, -1, -1);
            if (cell.width() >= kMinCellSize && cell.height() >= kMinCellSize
                && item->getName().startsWith(QStringLiteral("Other ("))) {
                // Synthetic "Other" is a leaf: record it without recursing.
                RectNode otherRn;
                otherRn.node = item;
                otherRn.rect = padded;
                otherRn.depth = depth + 1;
                otherRn.syntheticOther = true;
                m_layoutNodes.push_back(otherRn);
            } else {
                layoutRecursive(item, padded, depth + 1);
            }
        }
        remainingTotal -= static_cast<double>(rowTotal);
        index = rowEnd;
    }
}

QColor TreemapWidget::getColorForNode(const RectNode& rectNode) const {
    if (m_colorMode == DepthColor) {
        switch (rectNode.depth) {
            case 0: return QColor("#0f172a");
            case 1: return QColor("#1e1b4b");
            case 2: return QColor("#311042");
            case 3: return QColor("#4c0519");
            default: return QColor("#831843");
        }
    }
    const auto node = rectNode.node;
    if (!node) {
        return QColor("#475569");
    }
    if (node->isDirectory()) {
        return QColor(10, 15, 29, std::max(80, 200 - rectNode.depth * 30));
    }
    const QString cat = node->getCategory();
    if (cat == "Images")      return QColor("#00d4ff");
    if (cat == "Videos")      return QColor("#8b5cf6");
    if (cat == "Audio")       return QColor("#ec4899");
    if (cat == "Documents")   return QColor("#eab308");
    if (cat == "Code")        return QColor("#10b981");
    if (cat == "Archives")    return QColor("#f97316");
    if (cat == "Executables") return QColor("#ef4444");
    if (cat == "Fonts")       return QColor("#14b8a6");
    if (cat == "Data")        return QColor("#3b82f6");
    return QColor("#475569");
}

void TreemapWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_layoutNodes.isEmpty()) {
        painter.setPen(QColor("#94a3b8"));
        painter.drawText(rect(), Qt::AlignCenter, "Scan a drive first");
        return;
    }

    for (int i = 0; i < m_layoutNodes.size(); ++i) {
        const auto& rn = m_layoutNodes[i];
        if (rn.depth == 0 && rn.node && rn.node->isDirectory()) {
            continue; // root spans the whole widget; skip its fill
        }
        if (!rn.rect.isValid() || rn.rect.width() <= 0.0 || rn.rect.height() <= 0.0) {
            continue;
        }
        const QColor color = getColorForNode(rn);
        const bool isHovered = (i == m_hoveredIndex);
        painter.setBrush(isHovered ? color.lighter(130) : color);
        painter.setPen(isHovered ? QPen(QColor("#00d4ff"), 2)
                                 : QPen(QColor(255, 255, 255, 20), 1));
        painter.drawRect(rn.rect);

        if (rn.rect.width() > 60.0 && rn.rect.height() > 20.0 && rn.node) {
            painter.setPen(QColor("#ffffff"));
            QFont font(painter.font());
            font.setPointSize(rn.depth == 1 ? 9 : 8);
            font.setBold(rn.node->isDirectory());
            painter.setFont(font);
            const QFontMetrics metrics(font);
            QString nameText = rn.node->getName();
            if (metrics.horizontalAdvance(nameText) > rn.rect.width() - 8) {
                nameText = metrics.elidedText(nameText, Qt::ElideRight,
                                              static_cast<int>(rn.rect.width()) - 8);
            }
            painter.drawText(rn.rect.adjusted(4, 2, -4, -2),
                             Qt::AlignLeft | Qt::AlignTop, nameText);
        }
    }
}

int TreemapWidget::hitTest(const QPoint& pos) const {
    // Scan backwards so leaves (drawn last) take priority over parents.
    for (int i = m_layoutNodes.size() - 1; i >= 0; --i) {
        if (m_layoutNodes[i].depth == 0) {
            continue;
        }
        if (m_layoutNodes[i].rect.contains(pos)) {
            return i;
        }
    }
    return -1;
}

std::shared_ptr<FileSystemNode> TreemapWidget::nodeAt(const QPoint& pos) const {
    const int index = hitTest(pos);
    if (index < 0 || index >= m_layoutNodes.size()) {
        return nullptr;
    }
    // Synthetic "Other (N items)" cells aggregate pruned children and
    // carry their parent's path — they are not a real file or folder,
    // so no file action may ever target them.
    if (m_layoutNodes[index].syntheticOther) {
        return nullptr;
    }
    return m_layoutNodes[index].node;
}

QString TreemapWidget::tooltipFor(const std::shared_ptr<FileSystemNode>& node) const {
    if (!node) {
        return QString();
    }
    return QStringLiteral("<b>Name:</b> %1<br/><b>Path:</b> %2<br/><b>Size:</b> %3<br/><b>Type:</b> %4")
        .arg(node->getName().toHtmlEscaped())
        .arg(node->getPath().toHtmlEscaped())
        .arg(formatBytes(safeSize(node)))
        .arg(node->isDirectory() ? QStringLiteral("Directory")
                                 : QStringLiteral("File (%1)").arg(node->getExtension().toHtmlEscaped()));
}

void TreemapWidget::mouseMoveEvent(QMouseEvent* event) {
    const int prevHovered = m_hoveredIndex;
    m_hoveredIndex = hitTest(event->pos());
    if (m_hoveredIndex != prevHovered) {
        update();
        if (m_hoveredIndex != -1) {
            const auto node = m_layoutNodes[m_hoveredIndex].node;
            emit nodeHovered(node);
            QToolTip::showText(event->globalPosition().toPoint(), tooltipFor(node), this);
        } else {
            emit nodeHovered(nullptr);
            QToolTip::hideText();
        }
    }
}

void TreemapWidget::leaveEvent(QEvent* event) {
    Q_UNUSED(event);
    if (m_hoveredIndex != -1) {
        m_hoveredIndex = -1;
        update();
        QToolTip::hideText();
        emit nodeHovered(nullptr);
    }
}

void TreemapWidget::mousePressEvent(QMouseEvent* event) {
    // v2.3: left button only. A right press must not act — it opens
    // the context menu, and in HomeView a click on a directory fires
    // analyseFolderRequested (the folder picker), which a right-click
    // must never pop up. The menu hit-tests the position itself.
    if (event->button() != Qt::LeftButton) {
        return;
    }
    // Hit-test from this event's own position, never from m_hoveredIndex.
    const int index = hitTest(event->pos());
    if (index != -1) {
        m_hoveredIndex = index;
        update();
        emit nodeClicked(m_layoutNodes[index].node);
    }
}

void TreemapWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    // v2.3: left button only, same reason as mousePressEvent.
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const int index = hitTest(event->pos());
    if (index != -1) {
        emit nodeDoubleClicked(m_layoutNodes[index].node);
    }
}

QString TreemapWidget::formatBytes(qint64 bytes) {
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
