#ifndef DETAILSPANE_H
#define DETAILSPANE_H

#include "core/models/FileSystemNode.h"
#include <QWidget>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <memory>

// Right-hand details pane for the currently selected node.
// Displays metadata only and emits actionRequested() for every action;
// it never performs open / analyse / duplicate / organise / rename /
// delete work itself — the coordinator (MainWindow) owns that logic.
class DetailsPane : public QWidget {
    Q_OBJECT
public:
    explicit DetailsPane(QWidget* parent = nullptr);
    ~DetailsPane() override = default;

    void setNode(std::shared_ptr<FileSystemNode> node);
    void clear();
    std::shared_ptr<FileSystemNode> node() const { return m_node; }

signals:
    // action is one of: "open", "analyse", "duplicates", "organise",
    // "rename", "delete". path is the node's full path.
    void actionRequested(const QString& action, const QString& path);

private:
    void setupUI();
    void refreshAnalysis();
    static QString formatBytes(qint64 bytes);

    std::shared_ptr<FileSystemNode> m_node;

    QLabel* m_nameLabel = nullptr;
    QLabel* m_pathLabel = nullptr;
    QLabel* m_sizeLabel = nullptr;
    QLabel* m_modifiedLabel = nullptr;
    QLabel* m_typeLabel = nullptr;
    QProgressBar* m_shareBar = nullptr;
    QLabel* m_shareLabel = nullptr;
    QLabel* m_analysisLabel = nullptr;
    QPushButton* m_openBtn = nullptr;
    QPushButton* m_analyseBtn = nullptr;
    QPushButton* m_duplicatesBtn = nullptr;
    QPushButton* m_organiseBtn = nullptr;
    QPushButton* m_renameBtn = nullptr;
    QPushButton* m_deleteBtn = nullptr;
};

#endif // DETAILSPANE_H
