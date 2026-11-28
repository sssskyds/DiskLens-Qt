#ifndef TREEMAPVIEW_H
#define TREEMAPVIEW_H

#include "ui/widgets/TreemapWidget.h"
#include <QWidget>
#include <QLabel>
#include <QComboBox>
#include <memory>

// Full-page Space Map view: TreemapWidget plus a hover path bar and a
// colour-mode selector. Selection is forwarded to the Details pane via
// nodeSelected(); double-click navigates into folders or opens files.
// This view performs no file operations itself.
class TreemapView : public QWidget {
    Q_OBJECT
public:
    explicit TreemapView(QWidget* parent = nullptr);
    ~TreemapView() override = default;

    void setScanResult(std::shared_ptr<FileSystemNode> root);
    void clear();

signals:
    void nodeSelected(std::shared_ptr<FileSystemNode> node);
    void navigateRequested(const QString& path);
    void openFileRequested(const QString& path);

private slots:
    void onNodeHovered(std::shared_ptr<FileSystemNode> node);
    void onNodeClicked(std::shared_ptr<FileSystemNode> node);
    void onNodeDoubleClicked(std::shared_ptr<FileSystemNode> node);
    void onColorModeChanged(int index);

private:
    void setupUI();

    TreemapWidget* m_treemapWidget = nullptr;
    QLabel* m_hoveredPathLabel = nullptr;
    QComboBox* m_modeCombo = nullptr;
    std::shared_ptr<FileSystemNode> m_selectedNode;
};

#endif // TREEMAPVIEW_H
