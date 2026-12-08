#pragma once

#include <QStyledItemDelegate>

namespace disklens {

/**
 * Custom QPainter delegate rendering crisp inline proportional disk usage bars
 * plus right-aligned percentage labels inside the virtualized QTreeView.
 */
class DiskUsageBarDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit DiskUsageBarDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;
};

} // namespace disklens
