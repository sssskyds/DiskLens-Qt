#include "DiskUsageBarDelegate.h"
#include "ui/models/FolderUsageModel.h"

#include <QPainter>
#include <QStyle>
#include <algorithm>

namespace disklens {

DiskUsageBarDelegate::DiskUsageBarDelegate(QObject* parent)
    : QStyledItemDelegate(parent) {}

void DiskUsageBarDelegate::paint(QPainter* painter,
                                 const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const {
    painter->save();

    // Draw row background / selection state cleanly
    if (option.state & QStyle::State_Selected) {
        painter->fillRect(option.rect, QColor("#1C2E4A"));
    } else if (option.state & QStyle::State_MouseOver) {
        painter->fillRect(option.rect, QColor("#161E2C"));
    }

    const double barPct = std::clamp(index.data(FolderUsageModel::BarWidthPctRole).toDouble(), 0.0, 100.0);
    const double sharePct = index.data(FolderUsageModel::SharePctRole).toDouble();
    QColor fillColor = index.data(FolderUsageModel::BarColorRole).value<QColor>();
    if (!fillColor.isValid()) fillColor = QColor("#3B82F6");

    const QRect bounds = option.rect.adjusted(8, 0, -8, 0);
    const int labelWidth = 46;
    const int gap = 8;
    const int barHeight = 8;
    const int barWidthTotal = std::max(24, bounds.width() - labelWidth - gap);
    const int barY = bounds.center().y() - (barHeight / 2);

    QRect trackRect(bounds.left(), barY, barWidthTotal, barHeight);
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor("#1A2230"));
    painter->drawRoundedRect(trackRect, 3, 3);

    if (barPct > 0.0) {
        const int filledW = std::max(3, static_cast<int>((barWidthTotal * barPct) / 100.0));
        QRect fillRect(bounds.left(), barY, filledW, barHeight);
        painter->setBrush(fillColor);
        painter->drawRoundedRect(fillRect, 3, 3);
    }

    // Percentage readout right-aligned in tabular monospace
    QRect textRect(bounds.left() + barWidthTotal + gap, bounds.top(), labelWidth, bounds.height());
    QFont mono(QStringLiteral("Cascadia Mono"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPointSize(8);
    painter->setFont(mono);
    painter->setPen((option.state & QStyle::State_Selected) ? QColor("#F9FAFB") : QColor("#9CA3AF"));
    const QString pctText = QString::number(sharePct, 'f', sharePct >= 10.0 ? 1 : 1) + "%";
    painter->drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, pctText);

    painter->restore();
}

QSize DiskUsageBarDelegate::sizeHint(const QStyleOptionViewItem& option,
                                     const QModelIndex& index) const {
    QSize s = QStyledItemDelegate::sizeHint(option, index);
    return QSize(std::max(160, s.width()), std::max(30, s.height()));
}

} // namespace disklens
