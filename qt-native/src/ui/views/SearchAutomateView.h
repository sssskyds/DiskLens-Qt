#pragma once

#include "core/FileSystemNode.h"
#include "core/OrganizerAndTemplateEngine.h"

#include <QWidget>
#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTreeWidget;

namespace disklens {

/**
 * Search & Automate Workspace:
 *   - MFT / Deep Index Search (Substring, Glob, Safe Regex, Dev Artifacts, >260 Long Paths)
 *   - Rule-Based Folder Organizer (Dry-Run Preview + Apply with extensionless conflict safety)
 *   - Developer Project Template Scaffolder (validated against Windows reserved names & traversal)
 */
class SearchAutomateView : public QWidget {
    Q_OBJECT

public:
    explicit SearchAutomateView(QWidget* parent = nullptr);

    void setIndexedRoot(const std::shared_ptr<FSNode>& root);
    void setActiveFolder(const QString& path, const std::shared_ptr<FSNode>& folder);

signals:
    void statusMessage(const QString& message);
    void folderMutated();

private slots:
    void onRunSearch();
    void onPreviewOrganize();
    void onApplyOrganize();
    void onTemplateChanged(int index);
    void onScaffoldTemplate();

private:
    std::shared_ptr<FSNode> indexedRoot_;
    std::shared_ptr<FSNode> activeFolder_;
    QString activeFolderPath_;
    std::vector<OrganizePlanItem> currentPlan_;
    std::vector<ProjectTemplate> templates_;

    QTabWidget* tabs_ = nullptr;

    // Search tab
    QLineEdit* searchPattern_ = nullptr;
    QComboBox* searchMode_ = nullptr;
    QCheckBox* onlyArtifactsCheck_ = nullptr;
    QCheckBox* onlyLongPathsCheck_ = nullptr;
    QLabel* searchStatus_ = nullptr;
    QTreeWidget* searchResults_ = nullptr;

    // Organizer tab
    QLabel* orgTargetLabel_ = nullptr;
    QComboBox* orgRuleCombo_ = nullptr;
    QComboBox* orgConflictCombo_ = nullptr;
    QPushButton* orgApplyBtn_ = nullptr;
    QTreeWidget* orgPreviewTable_ = nullptr;

    // Templates tab
    QComboBox* templateCombo_ = nullptr;
    QLineEdit* projectNameInput_ = nullptr;
    QLabel* tplDestLabel_ = nullptr;
    QLabel* tplDescLabel_ = nullptr;
    QPlainTextEdit* tplPreviewBox_ = nullptr;
};

} // namespace disklens
