#include "TreemapWidget.h"
#include "core/ByteFormatter.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <array>

namespace disklens {

namespace {
const std::array<QColor, 8> kDirPalette = {
    QColor("#2563EB"),
    QColor("#0D9488"),
    QColor("#7C3AED"),
    QColor("#D97706"),
    QColor("#0284C7"),
    QColor("#059669"),
    QColor("#4F46E5"),
    QColor("#E11D48")
};
} // namespace

TreemapWidget::TreemapWidget(QWidget* parent)
    : QWidget(parent) {
    setMouseTracking(true);
    setMinimumHeight(320);
}

void TreemapWidget::setRootNode(const std::shared_ptr<FSNode>& root) {
    root_ = root;
    hoveredIndex_ = -1;
    computeLayout();
    update();
}

void TreemapWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    computeLayout();
}

void TreemapWidget::computeLayout() {
    tiles_.clear();
    if (!root_ || root_->children.empty()) return;

    std::vector<std::shared_ptr<FSNode>> valid;
    uint64_t total = 0;
    for (const auto& c : root_->children) {
        if (c && c->size > 0) {
            valid.push_back(c);
            total += c->size;
        }
    }
    if (valid.empty() || total == 0) return;

    std::sort(valid.begin(), valid.end(), [](const auto& a, const auto& b) {
        return a->size > b->size;
    });
    if (valid.size() > 64) valid.resize(64);

    QRectF canvas = rect().adjusted(6, 6, -6, -6);
    if (canvas.width() <= 8 || canvas.height() <= 8) return;

    partitionSlice(valid, 0, valid.size(), total, canvas, total);
}

void TreemapWidget::partitionSlice(const std::vector<std::shared_ptr<FSNode>>& items,
                                   size_t start,
                                   size_t end,
                                   uint64_t sliceTotal,
                                   const QRectF& bounds,
                                   uint64_t rootTotal) {
    if (start >= end || sliceTotal == 0) return;
    if (end - start == 1) {
        const auto& n = items[start];
        QColor c;
        if (n->artifactKind != DevArtifactKind::None) {
            c = QColor("#B45309");
        } else if (n->isDir) {
            c = kDirPalette[start % kDirPalette.size()];
        } else {
            c = QColor(QString::fromStdString(categoryHexColor(n->category))).darker(120);
        }
        Tile tile;
        tile.node = n;
        tile.rect = bounds.adjusted(2, 2, -2, -2);
        tile.color = c;
        tile.sharePct = (static_cast<double>(n->size) / static_cast<double>(rootTotal)) * 100.0;
        tiles_.push_back(std::move(tile));
        return;
    }

    // Balanced binary split to maintain near-square aspect ratios
    uint64_t halfTarget = sliceTotal / 2;
    uint64_t leftSum = 0;
    size_t split = start + 1;
    for (size_t i = start; i < end - 1; ++i) {
        leftSum += items[i]->size;
        split = i + 1;
        if (leftSum >= halfTarget) break;
    }

    const double ratio = static_cast<double>(leftSum) / static_cast<double>(sliceTotal);
    QRectF firstRect;
    QRectF secondRect;
    if (bounds.width() >= bounds.height()) {
        double w1 = bounds.width() * ratio;
        firstRect = QRectF(bounds.left(), bounds.top(), w1, bounds.height());
        secondRect = QRectF(bounds.left() + w1, bounds.top(), bounds.width() - w1, bounds.height());
    } else {
        double h1 = bounds.height() * ratio;
        firstRect = QRectF(bounds.left(), bounds.top(), bounds.width(), h1);
        secondRect = QRectF(bounds.left(), bounds.top() + h1, bounds.width(), bounds.height() - h1);
    }

    partitionSlice(items, start, split, leftSum, firstRect, rootTotal);
    partitionSlice(items, split, end, sliceTotal - leftSum, secondRect, rootTotal);
}

void TreemapWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#0B0E13"));

    if (tiles_.empty()) {
        p.setPen(QColor("#6B7280"));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Scan a folder or drive to visualize space allocation."));
        return;
    }

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSize(9);

    QFont monoFont(QStringLiteral("Cascadia Mono"));
    monoFont.setStyleHint(QFont::Monospace);
    monoFont.setPointSize(8);

    for (int i = 0; i < static_cast<int>(tiles_.size()); ++i) {
        const auto& tile = tiles_[static_cast<size_t>(i)];
        if (tile.rect.width() < 2 || tile.rect.height() < 2) continue;

        const bool hovered = (i == hoveredIndex_);
        QColor fill = hovered ? tile.color.lighter(118) : tile.color;
        p.setBrush(fill);
        p.setPen(QPen(hovered ? QColor("#F9FAFB") : QColor("#0B0E13"), hovered ? 1.8 : 1.0));
        p.drawRoundedRect(tile.rect, 4, 4);

        if (tile.rect.width() >= 68 && tile.rect.height() >= 38) {
            QRectF inner = tile.rect.adjusted(7, 6, -7, -6);
            p.setPen(QColor("#F9FAFB"));
            p.setFont(titleFont);
            QString elidedName = p.fontMetrics().elidedText(
                QString::fromStdString(tile.node->name), Qt::ElideRight, static_cast<int>(inner.width()));
            p.drawText(inner, Qt::AlignLeft | Qt::AlignTop, elidedName);

            p.setFont(monoFont);
            p.setPen(QColor("#E5E7EB"));
            QString meta = QStringLiteral("%1 (%2%)")
                .arg(QString::fromStdString(formatBytes(tile.node->size)))
                .arg(QString::number(tile.sharePct, 'f', 1));
            p.drawText(inner.adjusted(0, 17, 0, 0), Qt::AlignLeft | Qt::AlignTop, meta);
        }
    }
}

void TreemapWidget::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pt = event->position();
    int found = -1;
    for (int i = 0; i < static_cast<int>(tiles_.size()); ++i) {
        if (tiles_[static_cast<size_t>(i)].rect.contains(pt)) {
            found = i;
            break;
        }
    }
    if (found != hoveredIndex_) {
        hoveredIndex_ = found;
        update();
        if (found >= 0) {
            const auto& tile = tiles_[static_cast<size_t>(found)];
            emit nodeHovered(tile.node);
            QToolTip::showText(
                event->globalPosition().toPoint(),
                QStringLiteral("%1\n%2  (%3% of folder)")
                    .arg(QString::fromStdString(tile.node->path))
                    .arg(QString::fromStdString(formatBytes(tile.node->size)))
                    .arg(QString::number(tile.sharePct, 'f', 1)),
                this);
        } else {
            QToolTip::hideText();
        }
    }
}

void TreemapWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    const QPointF pt = event->position();
    for (const auto& tile : tiles_) {
        if (tile.rect.contains(pt)) {
            emit nodeActivated(tile.node);
            break;
        }
    }
}

void TreemapWidget::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    if (hoveredIndex_ != -1) {
        hoveredIndex_ = -1;
        update();
    }
}

} // namespace disklens
