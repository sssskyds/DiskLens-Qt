#pragma once

#include "core/FileSystemNode.h"
#include "core/Win32FastIO.h"

#include <QWidget>
#include <memory>
#include <vector>

class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSplitter;

namespace disklens {

class ExplorerPaneWidget;

/**
 * Primary Developer File Manager view hosting:
 *   - Global Analyze Storage Mode toggle (Alt+S)
 *   - Dual-Pane Split toggle (Alt+D)
 *   - Primary & Secondary ExplorerPaneWidget instances
 *   - Live Node Inspector with NT \\?\ path & Windows Restart Manager lock check
 */
class ExplorerView : public QWidget {
    Q_OBJECT

public:
    explicit ExplorerView(QWidget* parent = nullptr);

    void setVolumes(const std::vector<VolumeSnapshot>& volumes);
    void navigatePrimary(const QString& path);
    void toggleAnalyzeStorage();
    void toggleDualPane();

    bool isAnalyzeStorageEnabled() const { return analyzeStorageEnabled_; }
    QString activePath() const;
    std::shared_ptr<FSNode> activeFolder() const;

signals:
    void activeFolderChanged(const QString& path, const std::shared_ptr<FSNode>& folder);
    void statusMessage(const QString& message);

private slots:
    void onNodeSelected(const std::shared_ptr<FSNode>& node);
    void onCheckLocks();

private:
    void handleCrossPaneCopy(ExplorerPaneWidget* from, ExplorerPaneWidget* to,
                             const std::vector<std::string>& sources);

    bool analyzeStorageEnabled_ = true;
    bool dualPaneEnabled_ = false;
    std::shared_ptr<FSNode> inspectedNode_;

    QPushButton* analyzeToggleBtn_ = nullptr;
    QPushButton* dualPaneBtn_ = nullptr;
    QSplitter* mainSplitter_ = nullptr;
    QSplitter* panesSplitter_ = nullptr;

    ExplorerPaneWidget* primaryPane_ = nullptr;
    ExplorerPaneWidget* secondaryPane_ = nullptr;

    QFrame* inspectorFrame_ = nullptr;
    QLabel* inspName_ = nullptr;
    QLabel* inspSize_ = nullptr;
    QLabel* inspCounts_ = nullptr;
    QLabel* inspPath_ = nullptr;
    QLabel* inspFlags_ = nullptr;
    QPushButton* checkLocksBtn_ = nullptr;
    QPlainTextEdit* locksOutput_ = nullptr;
};

} // namespace disklens
