// DiskLens-Qt v2 — OrganizerView implementation (template editor).
#include "ui/views/OrganizerView.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QMessageBox>
#include <QScrollArea>
#include <QInputDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>

OrganizerView::OrganizerView(QWidget* parent) : QWidget(parent) {
    setupUI();
    refreshTemplateCombo();
    connect(&m_organizer, &OrganizerService::applyProgress,
            this, &OrganizerView::onApplyProgress);
    connect(&m_organizer, &OrganizerService::applyFinished,
            this, &OrganizerView::onApplyFinished);
    connect(&m_templateService, &TemplateService::error,
            this, &OrganizerView::onTemplateError);
}

void OrganizerView::setRootPath(const QString& path) {
    m_rootPath = path;
    updatePreview();
}

void OrganizerView::clear() {
    m_previewTable->setRowCount(0);
    m_pendingActions.clear();
    m_applyBtn->setEnabled(false);
    m_statusLabel->setText("Select a template and click Preview to see planned moves.");
}

void OrganizerView::setupUI() {
    // v2.3: the page scrolls instead of clipping at short heights —
    // same QScrollArea pattern as HomeView. The template / rules /
    // options groups keep their sizes; the preview table keeps its
    // stretch and its own internal scrollbar, and the page scroll only
    // engages when the groups together are taller than the page.
    auto outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    outer->addWidget(scroll);
    auto content = new QWidget(scroll);
    scroll->setWidget(content);
    QVBoxLayout* main = new QVBoxLayout(content);
    main->setContentsMargins(16, 16, 16, 16);

    QLabel* title = new QLabel("Auto-Organise");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    QLabel* desc = new QLabel("Organise files with a template: each extension maps to a folder "
                              "under the target folder. Preview before applying.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    // Template selection + management
    QGroupBox* templateGroup = new QGroupBox("Template");
    QGridLayout* templateGrid = new QGridLayout(templateGroup);
    templateGrid->addWidget(new QLabel("Template:"), 0, 0);
    m_templateCombo = new QComboBox();
    templateGrid->addWidget(m_templateCombo, 0, 1);
    QHBoxLayout* templateBtns = new QHBoxLayout();
    m_createBtn = new QPushButton("New");
    m_duplicateBtn = new QPushButton("Duplicate");
    m_renameBtn = new QPushButton("Rename");
    m_deleteBtn = new QPushButton("Delete");
    templateBtns->addWidget(m_createBtn);
    templateBtns->addWidget(m_duplicateBtn);
    templateBtns->addWidget(m_renameBtn);
    templateBtns->addWidget(m_deleteBtn);
    templateBtns->addStretch();
    templateGrid->addLayout(templateBtns, 1, 0, 1, 2);

    templateGrid->addWidget(new QLabel("Target folder:"), 2, 0);
    QHBoxLayout* targetRow = new QHBoxLayout();
    m_targetFolderEdit = new QLineEdit();
    m_targetFolderEdit->setPlaceholderText("Folder under the source folder, e.g. Organised");
    m_browseTargetBtn = new QPushButton("Browse...");
    targetRow->addWidget(m_targetFolderEdit, 1);
    targetRow->addWidget(m_browseTargetBtn);
    templateGrid->addLayout(targetRow, 2, 1);
    main->addWidget(templateGroup);

    connect(m_templateCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &OrganizerView::onTemplateSelected);
    connect(m_createBtn, &QPushButton::clicked, this, &OrganizerView::onCreateTemplateClicked);
    connect(m_duplicateBtn, &QPushButton::clicked, this, &OrganizerView::onDuplicateTemplateClicked);
    connect(m_deleteBtn, &QPushButton::clicked, this, &OrganizerView::onDeleteTemplateClicked);
    connect(m_renameBtn, &QPushButton::clicked, this, &OrganizerView::onRenameTemplateClicked);
    connect(m_browseTargetBtn, &QPushButton::clicked, this, &OrganizerView::onBrowseTargetFolderClicked);
    connect(m_targetFolderEdit, &QLineEdit::editingFinished,
            this, &OrganizerView::onTargetFolderChanged);

    // Rules table (QTableWidget: small rule lists, inline editing —
    // see the header comment for the choice).
    QGroupBox* rulesGroup = new QGroupBox("Extension -> Folder Rules");
    QVBoxLayout* rulesLayout = new QVBoxLayout(rulesGroup);
    m_rulesTable = new QTableWidget(0, 2);
    m_rulesTable->setHorizontalHeaderLabels({"Extension (without dot)", "Folder"});
    m_rulesTable->horizontalHeader()->setStretchLastSection(true);
    m_rulesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_rulesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rulesTable->setAlternatingRowColors(true);
    rulesLayout->addWidget(m_rulesTable);
    QHBoxLayout* ruleBtns = new QHBoxLayout();
    m_addRuleBtn = new QPushButton("Add Rule");
    m_removeRuleBtn = new QPushButton("Remove Selected Rule");
    ruleBtns->addWidget(m_addRuleBtn);
    ruleBtns->addWidget(m_removeRuleBtn);
    ruleBtns->addStretch();
    rulesLayout->addLayout(ruleBtns);
    main->addWidget(rulesGroup);

    connect(m_addRuleBtn, &QPushButton::clicked, this, &OrganizerView::onAddRuleClicked);
    connect(m_removeRuleBtn, &QPushButton::clicked, this, &OrganizerView::onRemoveRuleClicked);
    connect(m_rulesTable, &QTableWidget::cellChanged,
            this, &OrganizerView::onRuleCellChanged);

    // Options + actions
    QGroupBox* optionsGroup = new QGroupBox("Options");
    QGridLayout* optionsGrid = new QGridLayout(optionsGroup);
    m_recursiveCheck = new QCheckBox("Include subdirectories (recursive)");
    optionsGrid->addWidget(m_recursiveCheck, 0, 0);
    optionsGrid->addWidget(new QLabel("On conflict:"), 1, 0);
    m_conflictCombo = new QComboBox();
    // Stored BY DATA (the ConflictResolution value), never by index.
    m_conflictCombo->addItem("Skip", QVariant::fromValue(static_cast<int>(ConflictResolution::Skip)));
    m_conflictCombo->addItem("Auto-rename", QVariant::fromValue(static_cast<int>(ConflictResolution::AutoRename)));
    m_conflictCombo->addItem("Overwrite", QVariant::fromValue(static_cast<int>(ConflictResolution::Overwrite)));
    optionsGrid->addWidget(m_conflictCombo, 1, 1);
    main->addWidget(optionsGroup);

    QHBoxLayout* actionBar = new QHBoxLayout();
    m_previewBtn = new QPushButton("Preview");
    m_applyBtn = new QPushButton("Apply Template");
    m_applyBtn->setEnabled(false);
    m_statusLabel = new QLabel("Select a template and click Preview.");
    m_statusLabel->setWordWrap(true);
    actionBar->addWidget(m_previewBtn);
    actionBar->addWidget(m_applyBtn);
    actionBar->addStretch();
    actionBar->addWidget(m_statusLabel);
    main->addLayout(actionBar);

    connect(m_previewBtn, &QPushButton::clicked, this, &OrganizerView::onPreviewClicked);
    connect(m_applyBtn, &QPushButton::clicked, this, &OrganizerView::onApplyClicked);
    connect(m_recursiveCheck, &QCheckBox::toggled, this, [this](bool) { updatePreview(); });
    connect(m_conflictCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updatePreview(); });

    // Preview table
    m_previewTable = new QTableWidget(0, 4);
    m_previewTable->setHorizontalHeaderLabels({"Source", "Destination", "Rule", "Status"});
    m_previewTable->horizontalHeader()->setStretchLastSection(true);
    m_previewTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_previewTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_previewTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_previewTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_previewTable->setAlternatingRowColors(true);
    main->addWidget(m_previewTable, 1);
}

void OrganizerView::refreshTemplateCombo() {
    const QString selectedId = m_templateCombo
        ? m_templateCombo->currentData().toString() : QString();
    m_templateCombo->clear();
    for (const auto& tmpl : m_templateService.templates()) {
        // Stored BY DATA (the template id), never by index.
        m_templateCombo->addItem(tmpl.name, tmpl.id);
    }
    if (!selectedId.isEmpty()) {
        const int index = m_templateCombo->findData(selectedId);
        if (index >= 0) m_templateCombo->setCurrentIndex(index);
    }
    loadSelectedTemplate();
}

void OrganizerView::loadSelectedTemplate() {
    const QString id = m_templateCombo->currentData().toString();
    m_currentTemplate = id.isEmpty() ? OrganizerTemplate() : m_templateService.templateById(id);
    const bool hasTemplate = !m_currentTemplate.id.isEmpty();

    m_loadingEditor = true;
    m_targetFolderEdit->setText(m_currentTemplate.targetFolder);
    m_rulesTable->setRowCount(0);
    for (const auto& rule : m_currentTemplate.rules) {
        const int row = m_rulesTable->rowCount();
        m_rulesTable->insertRow(row);
        m_rulesTable->setItem(row, 0, new QTableWidgetItem(rule.extension));
        m_rulesTable->setItem(row, 1, new QTableWidgetItem(rule.folder));
    }
    m_loadingEditor = false;

    m_duplicateBtn->setEnabled(hasTemplate);
    m_deleteBtn->setEnabled(hasTemplate);
    m_renameBtn->setEnabled(hasTemplate);
    m_targetFolderEdit->setEnabled(hasTemplate);
    m_browseTargetBtn->setEnabled(hasTemplate);
    m_addRuleBtn->setEnabled(hasTemplate);
    m_removeRuleBtn->setEnabled(hasTemplate);
    updatePreview();
}

bool OrganizerView::readTemplateFromEditor(OrganizerTemplate& out, QString& error) const {
    out = m_currentTemplate;
    out.targetFolder = m_targetFolderEdit->text().trimmed();
    out.rules.clear();
    for (int row = 0; row < m_rulesTable->rowCount(); row++) {
        QTableWidgetItem* extItem = m_rulesTable->item(row, 0);
        QTableWidgetItem* folderItem = m_rulesTable->item(row, 1);
        const QString ext = extItem ? extItem->text().trimmed().toLower() : QString();
        const QString folder = folderItem ? folderItem->text().trimmed() : QString();
        if (ext.isEmpty() && folder.isEmpty()) continue; // Blank row: ignore.
        if (ext.isEmpty() || folder.isEmpty()) {
            error = QString("Rule row %1 is incomplete: both extension and folder are required.").arg(row + 1);
            return false;
        }
        OrganizerTemplate::Rule rule;
        rule.extension = ext.startsWith('.') ? ext.mid(1) : ext;
        rule.folder = folder;
        out.rules.append(rule);
    }
    if (!TemplateService::validateTemplate(out, &error)) return false;
    return true;
}

void OrganizerView::saveEditorToService() {
    if (m_currentTemplate.id.isEmpty() || m_loadingEditor) return;
    OrganizerTemplate edited;
    QString error;
    if (!readTemplateFromEditor(edited, error)) {
        // Invalid edits are reported on preview/apply; do not overwrite
        // the stored template with an invalid one.
        m_statusLabel->setText(error);
        return;
    }
    if (edited.targetFolder == m_currentTemplate.targetFolder
        && edited.rules == m_currentTemplate.rules
        && edited.name == m_currentTemplate.name) {
        return; // Nothing changed.
    }
    if (m_templateService.updateTemplate(edited)) {
        m_currentTemplate = edited;
        refreshTemplateCombo();
    }
}

ConflictResolution OrganizerView::conflictModeFromCombo() const {
    const int value = m_conflictCombo->currentData().toInt();
    switch (value) {
        case static_cast<int>(ConflictResolution::Overwrite): return ConflictResolution::Overwrite;
        case static_cast<int>(ConflictResolution::AutoRename): return ConflictResolution::AutoRename;
        case static_cast<int>(ConflictResolution::Skip):
        default: return ConflictResolution::Skip;
    }
}

void OrganizerView::onTemplateSelected() {
    loadSelectedTemplate();
}

void OrganizerView::onCreateTemplateClicked() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "New Template",
        "Template name:", QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    const QString cleanName = TemplateService::sanitizeName(name);
    if (cleanName.isEmpty()) {
        QMessageBox::warning(this, "Invalid Name", "Enter a template name.");
        return;
    }
    QString id = TemplateService::idFromName(cleanName);
    if (id.isEmpty()) id = "template";
    for (int n = 2; m_templateService.hasTemplate(id); n++)
        id = QString("%1-%2").arg(TemplateService::idFromName(cleanName)).arg(n);
    OrganizerTemplate tmpl;
    tmpl.id = id;
    tmpl.name = cleanName;
    tmpl.targetFolder = "Organised";
    tmpl.rules = {{"jpg", "Images"}, {"png", "Images"}, {"pdf", "Documents"}};
    if (!m_templateService.addTemplate(tmpl)) return;
    refreshTemplateCombo();
    const int index = m_templateCombo->findData(id);
    if (index >= 0) m_templateCombo->setCurrentIndex(index);
}

void OrganizerView::onDuplicateTemplateClicked() {
    if (m_currentTemplate.id.isEmpty()) return;
    const OrganizerTemplate copy = m_templateService.duplicateTemplate(m_currentTemplate.id);
    if (copy.id.isEmpty()) return;
    refreshTemplateCombo();
    const int index = m_templateCombo->findData(copy.id);
    if (index >= 0) m_templateCombo->setCurrentIndex(index);
}

void OrganizerView::onDeleteTemplateClicked() {
    if (m_currentTemplate.id.isEmpty()) return;
    auto reply = QMessageBox::question(this, "Delete Template",
        QString("Delete template \"%1\"? This cannot be undone.").arg(m_currentTemplate.name));
    if (reply != QMessageBox::Yes) return;
    if (m_templateService.removeTemplate(m_currentTemplate.id)) {
        refreshTemplateCombo();
    }
}

void OrganizerView::onRenameTemplateClicked() {
    if (m_currentTemplate.id.isEmpty()) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Rename Template",
        "Template name:", QLineEdit::Normal, m_currentTemplate.name, &ok);
    if (!ok) return;
    const QString cleanName = TemplateService::sanitizeName(name);
    if (cleanName.isEmpty()) {
        QMessageBox::warning(this, "Invalid Name", "Enter a template name.");
        return;
    }
    OrganizerTemplate renamed = m_currentTemplate;
    renamed.name = cleanName;
    if (m_templateService.updateTemplate(renamed)) {
        m_currentTemplate = renamed;
        refreshTemplateCombo();
    }
}

void OrganizerView::onBrowseTargetFolderClicked() {
    if (m_rootPath.isEmpty()) {
        QMessageBox::warning(this, "No Path", "Scan a drive first to set the organizer root path.");
        return;
    }
    const QString chosen = QFileDialog::getExistingDirectory(this,
        "Choose Target Folder (must be inside the source folder)", m_rootPath);
    if (chosen.isEmpty()) return;
    const QString canonicalSource = QFileInfo(m_rootPath).canonicalFilePath();
    const QString canonicalChosen = QFileInfo(chosen).canonicalFilePath();
    if (canonicalSource.isEmpty() || canonicalChosen.isEmpty()
        || !OrganizerService::isPathUnder(canonicalSource, canonicalChosen)) {
        QMessageBox::warning(this, "Outside Source Folder",
            "The target folder must be inside the source folder.");
        return;
    }
    const QString relative = QDir(canonicalSource).relativeFilePath(canonicalChosen);
    if (relative.isEmpty() || relative == ".") {
        m_targetFolderEdit->clear();
    } else {
        m_targetFolderEdit->setText(relative);
    }
    onTargetFolderChanged();
}

void OrganizerView::onTargetFolderChanged() {
    saveEditorToService();
    updatePreview();
}

void OrganizerView::onAddRuleClicked() {
    const int row = m_rulesTable->rowCount();
    m_rulesTable->insertRow(row);
    m_rulesTable->setItem(row, 0, new QTableWidgetItem(""));
    m_rulesTable->setItem(row, 1, new QTableWidgetItem(""));
    m_rulesTable->setCurrentCell(row, 0);
    m_rulesTable->editItem(m_rulesTable->item(row, 0));
}

void OrganizerView::onRemoveRuleClicked() {
    const int row = m_rulesTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, "No Rule Selected", "Select a rule row to remove.");
        return;
    }
    m_rulesTable->removeRow(row);
    saveEditorToService();
    updatePreview();
}

void OrganizerView::onRuleCellChanged(int row, int column) {
    Q_UNUSED(row);
    Q_UNUSED(column);
    if (m_loadingEditor) return;
    saveEditorToService();
    updatePreview();
}

void OrganizerView::onPreviewClicked() {
    updatePreview();
}

void OrganizerView::updatePreview() {
    m_pendingActions.clear();
    m_previewTable->setRowCount(0);
    m_applyBtn->setEnabled(false);
    if (m_rootPath.isEmpty()) {
        m_statusLabel->setText("Scan a drive first to set the organizer root path.");
        return;
    }
    if (m_currentTemplate.id.isEmpty()) {
        m_statusLabel->setText("No template selected. Create one to begin.");
        return;
    }
    OrganizerTemplate edited;
    QString error;
    if (!readTemplateFromEditor(edited, error)) {
        m_statusLabel->setText(error);
        return;
    }
    m_currentTemplate = edited;

    m_pendingActions = m_organizer.previewFromTemplate(m_currentTemplate, m_rootPath,
                                                       m_recursiveCheck->isChecked());

    int moves = 0, staysPut = 0, conflicts = 0;
    for (const auto& action : m_pendingActions) {
        const int row = m_previewTable->rowCount();
        m_previewTable->insertRow(row);
        m_previewTable->setItem(row, 0, new QTableWidgetItem(action.sourcePath));
        const bool stays = action.destinationPath.isEmpty()
            || !action.skippedReason.isEmpty();
        m_previewTable->setItem(row, 1, new QTableWidgetItem(
            stays ? "Stays put" : action.destinationPath));
        m_previewTable->setItem(row, 2, new QTableWidgetItem(action.ruleApplied));
        QString status;
        if (!action.skippedReason.isEmpty()) {
            status = action.skippedReason;
            staysPut++;
        } else if (action.hasConflict) {
            status = "Conflict: " + action.conflictInfo;
            conflicts++;
        } else {
            status = "Ready";
            moves++;
        }
        QTableWidgetItem* statusItem = new QTableWidgetItem(status);
        if (action.hasConflict && action.skippedReason.isEmpty())
            statusItem->setForeground(QColor("#d29922"));
        m_previewTable->setItem(row, 3, statusItem);
    }

    // Apply is enabled when at least one real move is planned. "Stays
    // put" rows alone do not enable it.
    m_applyBtn->setEnabled(moves > 0);
    m_statusLabel->setText(QString("Preview: %1 files to move, %2 stay put, %3 conflicts.")
        .arg(moves).arg(staysPut).arg(conflicts));
}

void OrganizerView::onApplyClicked() {
    if (m_pendingActions.isEmpty()) return;
    int moves = 0;
    for (const auto& a : m_pendingActions) {
        if (!a.destinationPath.isEmpty() && a.skippedReason.isEmpty()) moves++;
    }
    if (moves == 0) return;

    auto reply = QMessageBox::question(this, "Confirm Organize",
        QString("Move %1 files with template \"%2\"?\nThis action modifies the file system.")
        .arg(moves).arg(m_currentTemplate.name));
    if (reply != QMessageBox::Yes) return;

    m_applyBtn->setEnabled(false);
    m_previewBtn->setEnabled(false);
    m_organizer.apply(m_pendingActions, conflictModeFromCombo());
}

void OrganizerView::onApplyProgress(int completed, int total, const QString& currentFile) {
    m_statusLabel->setText(QString("Organizing %1/%2 — %3").arg(completed).arg(total).arg(currentFile));
}

void OrganizerView::onApplyFinished(int succeeded, int failed, int skipped) {
    m_previewBtn->setEnabled(true);
    m_statusLabel->setText(QString("Done! %1 moved, %2 failed, %3 skipped.")
        .arg(succeeded).arg(failed).arg(skipped));
    m_pendingActions.clear();
    m_previewTable->setRowCount(0);

    if (failed > 0) {
        QMessageBox::warning(this, "Partial Failure",
            QString("%1 files could not be moved. Check permissions and paths.").arg(failed));
    }
    updatePreview();
}

void OrganizerView::onTemplateError(const QString& message) {
    m_statusLabel->setText(message);
}
