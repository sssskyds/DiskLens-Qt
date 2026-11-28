#include "ui/widgets/DonutChartWidget.h"

#include <QPainter>
#include <QMouseEvent>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {
constexpr double kFullCircle = 360.0;

double safeDouble(double value) {
    return std::isfinite(value) ? value : 0.0;
}
} // namespace

DonutChartWidget::DonutChartWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(240, 240);
    setMouseTracking(true);
}

void DonutChartWidget::setData(const QVector<CategoryStat>& data) {
    m_rawData = data;
    m_hoveredIndex = -1;
    updateSlices();
    update();
}

void DonutChartWidget::clear() {
    m_rawData.clear();
    m_slices.clear();
    m_hoveredIndex = -1;
    m_totalBytes = 0;
    update();
}

void DonutChartWidget::updateSlices() {
    m_slices.clear();
    m_totalBytes = 0;

    for (const auto& cat : m_rawData) {
        if (cat.totalSize > 0 && std::isfinite(static_cast<double>(cat.totalSize))) {
            m_totalBytes += cat.totalSize;
        }
    }
    if (m_totalBytes <= 0) {
        return;
    }

    // Angles derived from sizes / total, never from CategoryStat::percentage.
    double currentAngle = 90.0; // 12 o'clock in Qt's angle system
    double consumed = 0.0;      // degrees already assigned (positive magnitude)
    for (int i = 0; i < m_rawData.size(); ++i) {
        const auto& cat = m_rawData[i];
        if (cat.totalSize <= 0) {
            continue;
        }
        Slice slice;
        slice.name = cat.categoryName;
        slice.size = cat.totalSize;
        slice.percentage = safeDouble(
            static_cast<double>(cat.totalSize) / static_cast<double>(m_totalBytes) * 100.0);
        slice.color = cat.color.isEmpty() ? QStringLiteral("#64748b") : cat.color;

        if (i == m_rawData.size() - 1) {
            // Last slice closes the circle exactly: no gap, no overlap.
            slice.spanAngle = -(kFullCircle - consumed);
        } else {
            double span = safeDouble(
                static_cast<double>(cat.totalSize) / static_cast<double>(m_totalBytes)
                * kFullCircle);
            span = std::clamp(span, 0.0, kFullCircle - consumed);
            slice.spanAngle = -span;
            consumed += span;
        }
        slice.startAngle = currentAngle;
        currentAngle += slice.spanAngle;
        m_slices.push_back(slice);
    }
}

int DonutChartWidget::getSliceIndexAt(const QPoint& pos) const {
    if (m_slices.isEmpty() || m_totalBytes <= 0) {
        return -1;
    }

    const double cx = width() / 2.0;
    const double cy = height() / 2.0;
    const double dx = pos.x() - cx;
    const double dy = pos.y() - cy;
    const double dist = std::sqrt(dx * dx + dy * dy);
    const double outerRadius = std::min(width(), height()) / 2.0 - 15.0;
    const double innerRadius = outerRadius * 0.65;
    if (!std::isfinite(dist) || outerRadius <= 0.0
        || dist < innerRadius || dist > outerRadius + 8.0) {
        return -1;
    }

    // Angle in [0, 360), Qt convention: 0 = 3 o'clock, 90 = 12 o'clock.
    double angleDeg = std::atan2(-dy, dx) * 180.0 / M_PI;
    if (!std::isfinite(angleDeg)) {
        return -1;
    }
    if (angleDeg < 0.0) {
        angleDeg += 360.0;
    }

    for (int i = 0; i < m_slices.size(); ++i) {
        const double start = m_slices[i].startAngle;
        const double span = m_slices[i].spanAngle; // negative (clockwise)
        if (span == 0.0) {
            continue; // zero-size slice is not hoverable
        }
        // Slice occupies [start + span, start] going clockwise.
        double lower = start + span;
        double upper = start;
        double angle = angleDeg;
        while (lower < 0.0) {
            lower += 360.0;
            upper += 360.0;
        }
        while (angle < lower) {
            angle += 360.0;
        }
        if (angle >= lower && angle <= upper) {
            return i;
        }
    }
    return -1;
}

void DonutChartWidget::mouseMoveEvent(QMouseEvent* event) {
    const int prevHovered = m_hoveredIndex;
    m_hoveredIndex = getSliceIndexAt(event->pos());
    if (m_hoveredIndex != prevHovered) {
        update();
        if (m_hoveredIndex != -1) {
            const auto& slice = m_slices[m_hoveredIndex];
            emit categoryHovered(slice.name, slice.size, slice.percentage);
        }
    }
}

void DonutChartWidget::leaveEvent(QEvent* event) {
    Q_UNUSED(event);
    if (m_hoveredIndex != -1) {
        m_hoveredIndex = -1;
        update();
    }
}

void DonutChartWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_slices.isEmpty()) {
        painter.setPen(QColor("#94a3b8"));
        painter.drawText(rect(), Qt::AlignCenter, "Scan a drive first");
        return;
    }

    const int size = std::min(width(), height()) - 30;
    if (size <= 0) {
        return;
    }
    const int cx = width() / 2;
    const int cy = height() / 2;
    const int defaultRadius = size / 2;
    const int innerRadius = static_cast<int>(defaultRadius * 0.65);

    for (int i = 0; i < m_slices.size(); ++i) {
        const auto& slice = m_slices[i];
        if (slice.spanAngle == 0.0) {
            continue;
        }
        const bool isHovered = (i == m_hoveredIndex);
        const int radius = isHovered ? (defaultRadius + 8) : defaultRadius;
        const QRectF rect(cx - radius, cy - radius, radius * 2, radius * 2);

        QPainterPath path;
        path.moveTo(cx, cy);
        path.arcTo(rect, slice.startAngle, slice.spanAngle);
        path.closeSubpath();
        painter.fillPath(path, QColor(slice.color));
    }

    // Donut hole: use the palette background so it follows the theme.
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().window());
    painter.drawEllipse(QPointF(cx, cy), innerRadius, innerRadius);

    QFont titleFont = painter.font();
    titleFont.setPointSize(8);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor("#94a3b8"));
    painter.drawText(QRectF(cx - innerRadius, cy - 25, innerRadius * 2, 15),
                     Qt::AlignCenter, "TOTAL FOOTPRINT");

    QFont valFont = painter.font();
    valFont.setPointSize(14);
    valFont.setBold(true);
    painter.setFont(valFont);
    painter.setPen(palette().windowText().color());
    painter.drawText(QRectF(cx - innerRadius, cy - 5, innerRadius * 2, 25),
                     Qt::AlignCenter, formatBytes(m_totalBytes));

    if (m_hoveredIndex != -1 && m_hoveredIndex < m_slices.size()) {
        QFont hoverFont = painter.font();
        hoverFont.setPointSize(8);
        painter.setFont(hoverFont);
        painter.setPen(QColor(m_slices[m_hoveredIndex].color));
        painter.drawText(QRectF(cx - innerRadius, cy + 20, innerRadius * 2, 15),
                         Qt::AlignCenter, m_slices[m_hoveredIndex].name);
    }
}

QString DonutChartWidget::formatBytes(qint64 bytes) {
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
