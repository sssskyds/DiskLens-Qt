// DiskLens-Qt v2 — OrganizerView (template editor)
//
// Replaces the v1 rule-combo view. The v1 view is removed: its rule
// mapping was positional by combo index, its conflict-mode slot was
// never connected, and it applied raw rule moves with no template.
//
// This view edits OrganizerTemplate objects (TemplateService) and
// applies the selected template through OrganizerService
// (previewFromTemplate() + apply()). The service enforces all safety
// rules (duplicate destinations, self-moves, traversal outside the
// source folder); the UI additionally validates target folders and
// rule rows before previewing, so an invalid template fails fast here
// instead of producing a silent empty preview.
//
// Rule table: QTableWidget, not QTableView + custom model. The rule
// list is small (a template holds at most 256 rules, typically under
// 20), the rows are edited inline, and a full model/view split would
// add code without any benefit at this size. Documented choice.
//
// Conflict mode is stored BY DATA (QVariant int holding the
// ConflictResolution value) on the combo box, never by index —
// reordering the combo items must not change the meaning (v1 audit H19
// / format-by-index pattern).
//
// Preview: recomputed live from the selected template whenever the
// template, its target folder, a rule, or the source folder changes.
// Files with no matching rule are shown as "stays put" rows, never
// silently dropped.

#ifndef ORGANIZERVIEW_H
#define ORGANIZERVIEW_H

#include "core/services/OrganizerService.h"
#include "core/services/TemplateService.h"
#include <QWidget>
#include <QComboBox>
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>

class OrganizerView : public QWidget {
    Q_OBJECT
public:
    explicit OrganizerView(QWidget* parent = nullptr);
    void setRootPath(const QString& path);
    void clear();

private slots:
    void onTemplateSelected();
    void onCreateTemplateClicked();
    void onDuplicateTemplateClicked();
    void onDeleteTemplateClicked();
    void onRenameTemplateClicked();
    void onBrowseTargetFolderClicked();
    void onTargetFolderChanged();
    void onAddRuleClicked();
    void onRemoveRuleClicked();
    void onRuleCellChanged(int row, int column);
    void onPreviewClicked();
    void onApplyClicked();
    void onApplyProgress(int completed, int total, const QString& currentFile);
    void onApplyFinished(int succeeded, int failed, int skipped);
    void onTemplateError(const QString& message);

private:
    void setupUI();
    void refreshTemplateCombo();
    void loadSelectedTemplate();
    // Reads the editor widgets back into a template; returns false and
    // sets `error` when a row is invalid (bad extension/folder).
    bool readTemplateFromEditor(OrganizerTemplate& out, QString& error) const;
    void saveEditorToService();
    ConflictResolution conflictModeFromCombo() const;
    void updatePreview();

    QString m_rootPath;
    OrganizerService m_organizer;
    TemplateService m_templateService;

    QComboBox*    m_templateCombo = nullptr;
    QPushButton*  m_createBtn = nullptr;
    QPushButton*  m_duplicateBtn = nullptr;
    QPushButton*  m_deleteBtn = nullptr;
    QPushButton*  m_renameBtn = nullptr;
    QLineEdit*    m_targetFolderEdit = nullptr;
    QPushButton*  m_browseTargetBtn = nullptr;
    QTableWidget* m_rulesTable = nullptr;
    QPushButton*  m_addRuleBtn = nullptr;
    QPushButton*  m_removeRuleBtn = nullptr;
    QCheckBox*    m_recursiveCheck = nullptr;
    QComboBox*    m_conflictCombo = nullptr;
    QPushButton*  m_previewBtn = nullptr;
    QPushButton*  m_applyBtn = nullptr;
    QTableWidget* m_previewTable = nullptr;
    QLabel*       m_statusLabel = nullptr;

    OrganizerTemplate m_currentTemplate;
    QVector<OrganizeAction> m_pendingActions;
    bool m_loadingEditor = false;
};

#endif // ORGANIZERVIEW_H
