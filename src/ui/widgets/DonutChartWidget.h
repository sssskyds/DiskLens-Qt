#ifndef DONUTCHARTWIDGET_H
#define DONUTCHARTWIDGET_H

#include "core/services/FileTypeService.h"
#include <QWidget>
#include <QVector>

// Donut chart of storage by file category.
// Slice angles are derived from sizes / total (never from the service's
// percentage field, which need not sum to 100%), spans are clamped to
// [0, 360], and the last slice closes the circle exactly.
class DonutChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit DonutChartWidget(QWidget* parent = nullptr);
    ~DonutChartWidget() override = default;

    void setData(const QVector<CategoryStat>& data);
    void clear();

signals:
    void categoryHovered(const QString& categoryName, qint64 size, double percentage);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Slice {
        QString name;
        qint64 size = 0;
        double percentage = 0.0;  // recomputed from size / total
        QString color;
        double startAngle = 0.0;  // degrees, Qt convention (0 = 3 o'clock)
        double spanAngle = 0.0;   // degrees, negative = clockwise
    };

    QVector<CategoryStat> m_rawData;
    QVector<Slice> m_slices;
    int m_hoveredIndex = -1;
    qint64 m_totalBytes = 0;

    void updateSlices();
    int getSliceIndexAt(const QPoint& pos) const;
    static QString formatBytes(qint64 bytes);
};

#endif // DONUTCHARTWIDGET_H
