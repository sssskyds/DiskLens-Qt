#include "ExplorerView.h"
#include "core/ByteFormatter.h"
#include "core/DiskRepairEngine.h"
#include "ui/widgets/ExplorerPaneWidget.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <atomic>

namespace disklens {

ExplorerView::ExplorerView(QWidget* parent)
    : QWidget(parent) {

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    // ── Mode Control Bar ──
    auto* modeBar = new QHBoxLayout();
    modeBar->setSpacing(10);

    analyzeToggleBtn_ = new QPushButton(QStringLiteral("Analyze Storage Usage: ON  (Alt+S)"), this);
    analyzeToggleBtn_->setObjectName(QStringLiteral("AnalyzeToggle"));
    analyzeToggleBtn_->setCheckable(true);
    analyzeToggleBtn_->setChecked(true);
    connect(analyzeToggleBtn_, &QPushButton::toggled, this, [this](bool checked) {
        analyzeStorageEnabled_ = checked;
        analyzeToggleBtn_->setText(checked
            ? QStringLiteral("Analyze Storage Usage: ON  (Alt+S)")
            : QStringLiteral("Analyze Storage Usage: OFF  (Alt+S)"));
        primaryPane_->setAnalyzeStorageMode(checked);
        secondaryPane_->setAnalyzeStorageMode(checked);
    });
    modeBar->addWidget(analyzeToggleBtn_);

    dualPaneBtn_ = new QPushButton(QStringLiteral("Dual Pane: OFF  (Alt+D)"), this);
    dualPaneBtn_->setCheckable(true);
    dualPaneBtn_->setChecked(false);
    connect(dualPaneBtn_, &QPushButton::toggled, this, [this](bool checked) {
        dualPaneEnabled_ = checked;
        dualPaneBtn_->setText(checked
            ? QStringLiteral("Dual Pane: ON  (Alt+D)")
            : QStringLiteral("Dual Pane: OFF  (Alt+D)"));
        secondaryPane_->setVisible(checked);
        if (checked && secondaryPane_->currentPath().isEmpty() && !primaryPane_->currentPath().isEmpty()) {
            secondaryPane_->navigateTo(primaryPane_->currentPath());
        }
    });
    modeBar->addWidget(dualPaneBtn_);

    auto* modeHint = new QLabel(
        QStringLiteral("When Analyze Storage Usage is ON, every navigated folder displays proportional disk usage bars & auto-scaled B/KB/MB/GB/TB sizes."),
        this);
    modeHint->setProperty("class", "MutedText");
    modeBar->addWidget(modeHint, 1);

    root->addLayout(modeBar);

    // ── Main Splitter: Dual Panes + Right Inspector ──
    mainSplitter_ = new QSplitter(Qt::Horizontal, this);

    panesSplitter_ = new QSplitter(Qt::Horizontal, mainSplitter_);
    primaryPane_ = new ExplorerPaneWidget(QStringLiteral("PANE A"), panesSplitter_);
    secondaryPane_ = new ExplorerPaneWidget(QStringLiteral("PANE B"), panesSplitter_);
    secondaryPane_->setVisible(false);

    panesSplitter_->addWidget(primaryPane_);
    panesSplitter_->addWidget(secondaryPane_);
    panesSplitter_->setStretchFactor(0, 1);
    panesSplitter_->setStretchFactor(1, 1);

    // ── Right Node Inspector ──
    inspectorFrame_ = new QFrame(mainSplitter_);
    inspectorFrame_->setObjectName(QStringLiteral("InspectorPanel"));
    inspectorFrame_->setMinimumWidth(260);
    inspectorFrame_->setMaximumWidth(360);

    auto* inspLayout = new QVBoxLayout(inspectorFrame_);
    inspLayout->setContentsMargins(14, 14, 14, 14);
    inspLayout->setSpacing(10);

    auto* inspTitle = new QLabel(QStringLiteral("NODE INSPECTOR"), inspectorFrame_);
    inspTitle->setObjectName(QStringLiteral("SectionHeading"));
    inspLayout->addWidget(inspTitle);

    inspName_ = new QLabel(QStringLiteral("Select a file or folder"), inspectorFrame_);
    inspName_->setWordWrap(true);
    inspName_->setStyleSheet("font-size: 14px; font-weight: 600; color: #F9FAFB;");
    inspLayout->addWidget(inspName_);

    inspSize_ = new QLabel(QStringLiteral("Size: --"), inspectorFrame_);
    inspSize_->setProperty("class", "MonoValue");
    inspLayout->addWidget(inspSize_);

    inspCounts_ = new QLabel(QStringLiteral("Structure: --"), inspectorFrame_);
    inspCounts_->setProperty("class", "MutedText");
    inspLayout->addWidget(inspCounts_);

    inspFlags_ = new QLabel(QStringLiteral("Attributes: --"), inspectorFrame_);
    inspFlags_->setWordWrap(true);
    inspFlags_->setProperty("class", "MutedText");
    inspLayout->addWidget(inspFlags_);

    auto* pathHdr = new QLabel(QStringLiteral("NT / FULL PATH"), inspectorFrame_);
    pathHdr->setObjectName(QStringLiteral("SectionHeading"));
    inspLayout->addWidget(pathHdr);

    inspPath_ = new QLabel(QStringLiteral("--"), inspectorFrame_);
    inspPath_->setWordWrap(true);
    inspPath_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    inspPath_->setStyleSheet("font-family: 'Cascadia Mono', monospace; font-size: 11px; color: #9CA3AF;");
    inspLayout->addWidget(inspPath_);

    auto* lockHdr = new QLabel(QStringLiteral("WINDOWS HANDLE LOCK CHECK"), inspectorFrame_);
    lockHdr->setObjectName(QStringLiteral("SectionHeading"));
    inspLayout->addWidget(lockHdr);

    checkLocksBtn_ = new QPushButton(QStringLiteral("Inspect Locking Processes (Restart Manager)"), inspectorFrame_);
    checkLocksBtn_->setEnabled(false);
    connect(checkLocksBtn_, &QPushButton::clicked, this, &ExplorerView::onCheckLocks);
    inspLayout->addWidget(checkLocksBtn_);

    locksOutput_ = new QPlainTextEdit(inspectorFrame_);
    locksOutput_->setObjectName(QStringLiteral("ConsoleLog"));
    locksOutput_->setReadOnly(true);
    locksOutput_->setMaximumHeight(140);
    locksOutput_->setPlaceholderText(QStringLiteral("Click above to query Win32 Restart Manager API for processes locking the selected file."));
    inspLayout->addWidget(locksOutput_);

    inspLayout->addStretch(1);

    mainSplitter_->addWidget(panesSplitter_);
    mainSplitter_->addWidget(inspectorFrame_);
    mainSplitter_->setStretchFactor(0, 4);
    mainSplitter_->setStretchFactor(1, 1);

    root->addWidget(mainSplitter_, 1);

    connect(primaryPane_, &ExplorerPaneWidget::pathChanged, this, &ExplorerView::activeFolderChanged);
    connect(primaryPane_, &ExplorerPaneWidget::nodeSelected, this, &ExplorerView::onNodeSelected);
    connect(secondaryPane_, &ExplorerPaneWidget::nodeSelected, this, &ExplorerView::onNodeSelected);
    connect(primaryPane_, &ExplorerPaneWidget::statusMessage, this, &ExplorerView::statusMessage);
    connect(secondaryPane_, &ExplorerPaneWidget::statusMessage, this, &ExplorerView::statusMessage);

    connect(primaryPane_, &ExplorerPaneWidget::copyRequested, this, [this](const std::vector<std::string>& src) {
        if (!dualPaneEnabled_) dualPaneBtn_->setChecked(true);
        handleCrossPaneCopy(primaryPane_, secondaryPane_, src);
    });
    connect(secondaryPane_, &ExplorerPaneWidget::copyRequested, this, [this](const std::vector<std::string>& src) {
        handleCrossPaneCopy(secondaryPane_, primaryPane_, src);
    });
}

void ExplorerView::setVolumes(const std::vector<VolumeSnapshot>& volumes) {
    primaryPane_->setVolumes(volumes);
    secondaryPane_->setVolumes(volumes);
}

void ExplorerView::navigatePrimary(const QString& path) {
    primaryPane_->navigateTo(path);
}

void ExplorerView::toggleAnalyzeStorage() {
    analyzeToggleBtn_->toggle();
}

void ExplorerView::toggleDualPane() {
    dualPaneBtn_->toggle();
}

QString ExplorerView::activePath() const {
    return primaryPane_->currentPath();
}

std::shared_ptr<FSNode> ExplorerView::activeFolder() const {
    return primaryPane_->currentFolder();
}

void ExplorerView::onNodeSelected(const std::shared_ptr<FSNode>& node) {
    inspectedNode_ = node;
    locksOutput_->clear();

    if (!node) {
        inspName_->setText(QStringLiteral("Select a file or folder"));
        inspSize_->setText(QStringLiteral("Size: --"));
        inspCounts_->setText(QStringLiteral("Structure: --"));
        inspFlags_->setText(QStringLiteral("Attributes: --"));
        inspPath_->setText(QStringLiteral("--"));
        checkLocksBtn_->setEnabled(false);
        return;
    }

    inspName_->setText(QString::fromStdString(node->name));
    inspSize_->setText(QStringLiteral("Size: %1  (%2 bytes)")
        .arg(QString::fromStdString(formatBytes(node->size)))
        .arg(node->size));
    inspCounts_->setText(node->isDir
        ? QStringLiteral("Structure: %1 files across %2 subfolders").arg(node->fileCount).arg(node->folderCount)
        : QStringLiteral("Category: %1").arg(QString::fromStdString(categoryToString(node->category))));

    QStringList flags;
    if (node->isDir) flags << QStringLiteral("Directory");
    if (node->isHidden) flags << QStringLiteral("Hidden");
    if (node->isReadOnly) flags << QStringLiteral("ReadOnly");
    if (node->isReparsePoint) flags << QStringLiteral("ReparsePoint/Link");
    if (node->artifactKind != DevArtifactKind::None) flags << QStringLiteral("Dev Artifact");
    if (isWindowsLongPath(node->path)) flags << QStringLiteral("Long Path (>260 chars)");
    inspFlags_->setText(QStringLiteral("Attributes: %1")
        .arg(flags.isEmpty() ? QStringLiteral("Normal") : flags.join(QStringLiteral(" | "))));

    inspPath_->setText(QString::fromStdString(node->path));
    checkLocksBtn_->setEnabled(!node->isDir);
}

void ExplorerView::onCheckLocks() {
    if (!inspectedNode_ || inspectedNode_->isDir) return;
    auto locks = DiskRepairEngine::findLockingProcesses(inspectedNode_->path);
    if (locks.empty()) {
        locksOutput_->setPlainText(QStringLiteral("No active Win32 Restart Manager locks detected for:\n")
            + QString::fromStdString(inspectedNode_->path));
        return;
    }

    QStringList lines;
    lines << QStringLiteral("Active locking processes (%1):").arg(locks.size());
    for (const auto& p : locks) {
        lines << QStringLiteral("  PID %1  ->  %2").arg(p.pid).arg(QString::fromStdString(p.appName));
    }
    locksOutput_->setPlainText(lines.join('\n'));
}

void ExplorerView::handleCrossPaneCopy(ExplorerPaneWidget*, ExplorerPaneWidget* to,
                                       const std::vector<std::string>& sources) {
    if (!to || to->currentPath().isEmpty() || sources.empty()) return;
    std::atomic<bool> cancel{false};
    FastOpStats stats = Win32FastIO::fastCopyPaths(sources, to->currentPath().toStdString(), cancel);
    to->refresh();
    emit statusMessage(QStringLiteral("Fast Copy moved %1 item(s) (%2) in %3 ms (%4)")
        .arg(stats.itemsProcessed)
        .arg(QString::fromStdString(formatBytes(stats.bytesProcessed)))
        .arg(QString::number(stats.elapsedMs, 'f', 1))
        .arg(QString::fromStdString(stats.enginePath)));
}

} // namespace disklens
