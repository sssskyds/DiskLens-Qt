#include "SearchAutomateView.h"
#include "core/ByteFormatter.h"
#include "core/DuplicateAndSearchEngine.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace disklens {

SearchAutomateView::SearchAutomateView(QWidget* parent)
    : QWidget(parent) {

    templates_ = OrganizerAndTemplateEngine::builtInTemplates();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    tabs_ = new QTabWidget(this);

    // ── Tab 1: Instant MFT / Tree Search ──
    auto* searchTab = new QWidget(this);
    auto* sLayout = new QVBoxLayout(searchTab);

    auto* sBar = new QHBoxLayout();
    searchPattern_ = new QLineEdit(searchTab);
    searchPattern_->setPlaceholderText(QStringLiteral("Pattern (e.g. *.cpp, node_modules, ^CMake.*)"));
    connect(searchPattern_, &QLineEdit::returnPressed, this, &SearchAutomateView::onRunSearch);
    sBar->addWidget(searchPattern_, 3);

    searchMode_ = new QComboBox(searchTab);
    searchMode_->addItem(QStringLiteral("Glob (*, ?)"), static_cast<int>(SearchMode::Glob));
    searchMode_->addItem(QStringLiteral("Substring"), static_cast<int>(SearchMode::Substring));
    searchMode_->addItem(QStringLiteral("Regex (Safe)"), static_cast<int>(SearchMode::Regex));
    sBar->addWidget(searchMode_);

    onlyArtifactsCheck_ = new QCheckBox(QStringLiteral("Dev Artifacts Only"), searchTab);
    sBar->addWidget(onlyArtifactsCheck_);

    onlyLongPathsCheck_ = new QCheckBox(QStringLiteral(">260 MAX_PATH Only"), searchTab);
    sBar->addWidget(onlyLongPathsCheck_);

    auto* runSearchBtn = new QPushButton(QStringLiteral("Search"), searchTab);
    runSearchBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(runSearchBtn, &QPushButton::clicked, this, &SearchAutomateView::onRunSearch);
    sBar->addWidget(runSearchBtn);
    sLayout->addLayout(sBar);

    searchStatus_ = new QLabel(QStringLiteral("Searches the active folder or deep analytics index in memory."), searchTab);
    searchStatus_->setProperty("class", "MutedText");
    sLayout->addWidget(searchStatus_);

    searchResults_ = new QTreeWidget(searchTab);
    searchResults_->setHeaderLabels({QStringLiteral("Name"), QStringLiteral("Size"),
                                     QStringLiteral("Kind"), QStringLiteral("Full Path")});
    searchResults_->setRootIsDecorated(false);
    searchResults_->setAlternatingRowColors(true);
    searchResults_->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    sLayout->addWidget(searchResults_, 1);
    tabs_->addTab(searchTab, QStringLiteral("Index Search"));

    // ── Tab 2: Rule-Based Folder Organizer ──
    auto* orgTab = new QWidget(this);
    auto* oLayout = new QVBoxLayout(orgTab);

    orgTargetLabel_ = new QLabel(QStringLiteral("Target Folder: --"), orgTab);
    orgTargetLabel_->setProperty("class", "MonoValue");
    oLayout->addWidget(orgTargetLabel_);

    auto* oBar = new QHBoxLayout();
    orgRuleCombo_ = new QComboBox(orgTab);
    orgRuleCombo_->addItem(QStringLiteral("Group by File Category"), static_cast<int>(OrganizerRule::ByExtensionCategory));
    orgRuleCombo_->addItem(QStringLiteral("Group by Year-Month"), static_cast<int>(OrganizerRule::ByYearMonth));
    orgRuleCombo_->addItem(QStringLiteral("Group by Size Tier"), static_cast<int>(OrganizerRule::BySizeTier));
    orgRuleCombo_->addItem(QStringLiteral("Group by First Letter"), static_cast<int>(OrganizerRule::ByFirstLetter));
    oBar->addWidget(orgRuleCombo_);

    orgConflictCombo_ = new QComboBox(orgTab);
    orgConflictCombo_->addItem(QStringLiteral("Conflict: Auto-Rename (Safe)"), static_cast<int>(ConflictPolicy::AutoRename));
    orgConflictCombo_->addItem(QStringLiteral("Conflict: Skip Existing"), static_cast<int>(ConflictPolicy::Skip));
    orgConflictCombo_->addItem(QStringLiteral("Conflict: Overwrite"), static_cast<int>(ConflictPolicy::Overwrite));
    oBar->addWidget(orgConflictCombo_);

    auto* previewBtn = new QPushButton(QStringLiteral("Dry-Run Preview"), orgTab);
    connect(previewBtn, &QPushButton::clicked, this, &SearchAutomateView::onPreviewOrganize);
    oBar->addWidget(previewBtn);

    orgApplyBtn_ = new QPushButton(QStringLiteral("Apply Organization Plan"), orgTab);
    orgApplyBtn_->setObjectName(QStringLiteral("PrimaryButton"));
    orgApplyBtn_->setEnabled(false);
    connect(orgApplyBtn_, &QPushButton::clicked, this, &SearchAutomateView::onApplyOrganize);
    oBar->addWidget(orgApplyBtn_);
    oBar->addStretch(1);
    oLayout->addLayout(oBar);

    orgPreviewTable_ = new QTreeWidget(orgTab);
    orgPreviewTable_->setHeaderLabels({QStringLiteral("Source File"), QStringLiteral("Target Subfolder"),
                                       QStringLiteral("Resolved Name"), QStringLiteral("Size"), QStringLiteral("Status")});
    orgPreviewTable_->setRootIsDecorated(false);
    orgPreviewTable_->setAlternatingRowColors(true);
    orgPreviewTable_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    oLayout->addWidget(orgPreviewTable_, 1);
    tabs_->addTab(orgTab, QStringLiteral("Rule Organizer"));

    // ── Tab 3: Project Templates Scaffolder ──
    auto* tplTab = new QWidget(this);
    auto* tLayout = new QVBoxLayout(tplTab);

    tplDestLabel_ = new QLabel(QStringLiteral("Destination Folder: --"), tplTab);
    tplDestLabel_->setProperty("class", "MonoValue");
    tLayout->addWidget(tplDestLabel_);

    auto* tBar = new QHBoxLayout();
    templateCombo_ = new QComboBox(tplTab);
    for (const auto& tpl : templates_) {
        templateCombo_->addItem(QStringLiteral("%1 (%2)")
            .arg(QString::fromStdString(tpl.name))
            .arg(QString::fromStdString(tpl.stack)));
    }
    connect(templateCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SearchAutomateView::onTemplateChanged);
    tBar->addWidget(templateCombo_, 2);

    projectNameInput_ = new QLineEdit(QStringLiteral("my-native-service"), tplTab);
    projectNameInput_->setPlaceholderText(QStringLiteral("Project directory name..."));
    connect(projectNameInput_, &QLineEdit::textChanged, this, [this]() {
        onTemplateChanged(templateCombo_->currentIndex());
    });
    tBar->addWidget(projectNameInput_, 2);

    auto* scaffoldBtn = new QPushButton(QStringLiteral("Scaffold Project"), tplTab);
    scaffoldBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(scaffoldBtn, &QPushButton::clicked, this, &SearchAutomateView::onScaffoldTemplate);
    tBar->addWidget(scaffoldBtn);
    tLayout->addLayout(tBar);

    tplDescLabel_ = new QLabel(tplTab);
    tplDescLabel_->setProperty("class", "MutedText");
    tLayout->addWidget(tplDescLabel_);

    tplPreviewBox_ = new QPlainTextEdit(tplTab);
    tplPreviewBox_->setObjectName(QStringLiteral("ConsoleLog"));
    tplPreviewBox_->setReadOnly(true);
    tLayout->addWidget(tplPreviewBox_, 1);
    tabs_->addTab(tplTab, QStringLiteral("Project Templates"));

    root->addWidget(tabs_, 1);

    if (!templates_.empty()) onTemplateChanged(0);
}

void SearchAutomateView::setIndexedRoot(const std::shared_ptr<FSNode>& root) {
    indexedRoot_ = root;
}

void SearchAutomateView::setActiveFolder(const QString& path, const std::shared_ptr<FSNode>& folder) {
    activeFolderPath_ = path;
    activeFolder_ = folder;
    orgTargetLabel_->setText(QStringLiteral("Target Folder: %1").arg(path));
    tplDestLabel_->setText(QStringLiteral("Destination Folder: %1").arg(path));
}

void SearchAutomateView::onRunSearch() {
    auto rootNode = indexedRoot_ ? indexedRoot_ : activeFolder_;
    if (!rootNode) {
        searchStatus_->setText(QStringLiteral("Navigate to a folder or run Deep Analytics first."));
        return;
    }

    SearchQuery q;
    q.pattern = searchPattern_->text().trimmed().toStdString();
    q.mode = static_cast<SearchMode>(searchMode_->currentData().toInt());
    q.onlyDevArtifacts = onlyArtifactsCheck_->isChecked();
    q.onlyLongPaths = onlyLongPathsCheck_->isChecked();

    SearchReport rep = DuplicateAndSearchEngine::searchTree(rootNode, q);
    searchResults_->clear();

    if (!rep.regexError.empty()) {
        searchStatus_->setStyleSheet("color: #F87171;");
        searchStatus_->setText(QStringLiteral("Invalid regular expression: %1").arg(QString::fromStdString(rep.regexError)));
        return;
    }

    searchStatus_->setStyleSheet("");
    searchStatus_->setText(QStringLiteral("Found %1 match(es) across %2 indexed nodes in %3 ms.")
        .arg(rep.matches.size())
        .arg(rep.scannedCount)
        .arg(QString::number(rep.elapsedMs, 'f', 2)));

    const size_t cap = std::min<size_t>(rep.matches.size(), 1500);
    for (size_t i = 0; i < cap; ++i) {
        const auto& n = rep.matches[i];
        auto* item = new QTreeWidgetItem(searchResults_);
        item->setText(0, QString::fromStdString(n->name));
        item->setText(1, QString::fromStdString(formatBytes(n->size)));
        item->setText(2, n->isDir ? QStringLiteral("Folder") : QString::fromStdString(categoryToString(n->category)));
        item->setText(3, QString::fromStdString(n->path));
    }
}

void SearchAutomateView::onPreviewOrganize() {
    if (!activeFolder_) return;
    auto rule = static_cast<OrganizerRule>(orgRuleCombo_->currentData().toInt());
    auto policy = static_cast<ConflictPolicy>(orgConflictCombo_->currentData().toInt());

    currentPlan_ = OrganizerAndTemplateEngine::previewOrganize(activeFolder_, rule, policy);
    orgPreviewTable_->clear();

    for (const auto& step : currentPlan_) {
        auto* item = new QTreeWidgetItem(orgPreviewTable_);
        item->setText(0, QString::fromStdString(step.sourceName));
        item->setText(1, QString::fromStdString(step.targetSubfolder));
        item->setText(2, QString::fromStdString(step.resolvedName));
        item->setText(3, QString::fromStdString(formatBytes(step.sizeBytes)));
        item->setText(4, step.hasConflict ? QStringLiteral("Auto-Resolved Conflict") : QStringLiteral("Ready"));
    }

    orgApplyBtn_->setEnabled(!currentPlan_.empty());
    emit statusMessage(QStringLiteral("Organizer dry-run planned %1 file move(s).").arg(currentPlan_.size()));
}

void SearchAutomateView::onApplyOrganize() {
    if (currentPlan_.empty()) return;
    auto policy = static_cast<ConflictPolicy>(orgConflictCombo_->currentData().toInt());

    int skipped = 0, failed = 0;
    int moved = OrganizerAndTemplateEngine::applyOrganizePlan(currentPlan_, policy, &skipped, &failed);
    currentPlan_.clear();
    orgPreviewTable_->clear();
    orgApplyBtn_->setEnabled(false);

    emit folderMutated();
    emit statusMessage(QStringLiteral("Organizer complete: %1 moved, %2 skipped, %3 failed.")
        .arg(moved).arg(skipped).arg(failed));
}

void SearchAutomateView::onTemplateChanged(int index) {
    if (index < 0 || static_cast<size_t>(index) >= templates_.size()) return;
    const auto& tpl = templates_[static_cast<size_t>(index)];
    tplDescLabel_->setText(QString::fromStdString(tpl.description));

    const auto lines = OrganizerAndTemplateEngine::previewTemplate(
        tpl, projectNameInput_->text().trimmed().toStdString());
    QStringList out;
    for (const auto& l : lines) out << QString::fromStdString(l);
    tplPreviewBox_->setPlainText(out.join('\n'));
}

void SearchAutomateView::onScaffoldTemplate() {
    int idx = templateCombo_->currentIndex();
    if (idx < 0 || static_cast<size_t>(idx) >= templates_.size() || activeFolderPath_.isEmpty()) return;

    std::string err;
    const bool ok = OrganizerAndTemplateEngine::scaffoldTemplate(
        templates_[static_cast<size_t>(idx)],
        activeFolderPath_.toStdString(),
        projectNameInput_->text().trimmed().toStdString(),
        &err);
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Scaffold Validation Error"), QString::fromStdString(err));
        return;
    }

    emit folderMutated();
    emit statusMessage(QStringLiteral("Scaffolded %1 inside %2")
        .arg(projectNameInput_->text().trimmed())
        .arg(activeFolderPath_));
}

} // namespace disklens
