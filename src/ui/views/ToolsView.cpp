// DiskLens-Qt v2 — ToolsView implementation.
// Run All Checks moves/deletes NOTHING; it only reports counts.
#include "ui/views/ToolsView.h"
#include <QDateTime>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QMessageBox>
#include <QScrollArea>

ToolsView::ToolsView(QWidget* parent) : QWidget(parent) {
    setupUI();
    connect(&m_duplicateService, &DuplicateService::searchCompleted,
            this, &ToolsView::onDuplicatesFinished);
    connect(&m_searchService, &SearchService::searchFinished,
            this, &ToolsView::onOldFilesFinished);
    connect(&m_searchService, &SearchService::resultsBatch,
            this, &ToolsView::onOldFilesBatch);
}

void ToolsView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    m_rootNode = root;
    m_rootPath = root ? root->getPath() : QString();
    m_statusLabel->setText(m_rootNode
        ? QString("Scan root: %1").arg(m_rootPath)
        : QString("No scan loaded. Scan a drive first."));
    m_runAllBtn->setEnabled(m_rootNode != nullptr);
}

void ToolsView::clear() {
    m_rootNode.reset();
    m_rootPath.clear();
    m_summaryLabel->clear();
    m_statusLabel->setText("No scan loaded. Scan a drive first.");
    m_runAllBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_cancelBtn->setEnabled(false);
}

void ToolsView::setupUI() {
    // v2.3: the page scrolls instead of clipping at short heights —
    // same QScrollArea pattern as HomeView. The summary label keeps
    // its stretch, so Run All output still grows into spare space, and
    // the scroll only engages when the content is taller than the page.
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

    QLabel* title = new QLabel("Tools");
    title->setStyleSheet("font-size: 20px; font-weight: bold;");
    main->addWidget(title);

    QLabel* desc = new QLabel("Pick a tool, or run all read-only checks at once. "
                              "Run All Checks reports only — it never moves or deletes files.");
    desc->setWordWrap(true);
    main->addWidget(desc);

    QGroupBox* toolsGroup = new QGroupBox("Tools");
    QGridLayout* grid = new QGridLayout(toolsGroup);
    grid->addWidget(makeToolCard("duplicates", "Find Duplicates",
                                 "Groups of identical files and the space they waste."),
                    0, 0);
    grid->addWidget(makeToolCard("large-files", "Large Files Hunter",
                                 "The largest files on the scanned drive."),
                    0, 1);
    grid->addWidget(makeToolCard("organizer", "Auto-Organise",
                                 "Move files into folders by template or rule (preview first)."),
                    1, 0);
    grid->addWidget(makeToolCard("cleanup", "Cleanup Centre",
                                 "Clutter grouped by safety, with trash or delete actions."),
                    1, 1);
    grid->addWidget(makeToolCard("old-unused", "Old & Unused",
                                 "Files not modified in the last 180 days."),
                    2, 0);
    grid->addWidget(makeToolCard("analyse-folder", "Analyse Any Folder",
                                 "Pick a folder and scan it."),
                    2, 1);
    main->addWidget(toolsGroup);

    QHBoxLayout* runBar = new QHBoxLayout();
    m_runAllBtn = new QPushButton("Run All Checks");
    m_runAllBtn->setEnabled(false);
    m_cancelBtn = new QPushButton("Cancel");
    m_cancelBtn->setEnabled(false);
    runBar->addWidget(m_runAllBtn);
    runBar->addWidget(m_cancelBtn);
    runBar->addStretch();
    main->addLayout(runBar);

    connect(m_runAllBtn, &QPushButton::clicked, this, &ToolsView::onRunAllClicked);
    connect(m_cancelBtn, &QPushButton::clicked, this, &ToolsView::onCancelClicked);

    m_progressBar = new QProgressBar();
    m_progressBar->setRange(0, 0);
    m_progressBar->setVisible(false);
    main->addWidget(m_progressBar);

    m_statusLabel = new QLabel("No scan loaded. Scan a drive first.");
    m_statusLabel->setWordWrap(true);
    main->addWidget(m_statusLabel);

    m_summaryLabel = new QLabel();
    m_summaryLabel->setWordWrap(true);
    m_summaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    main->addWidget(m_summaryLabel, 1);
}

QPushButton* ToolsView::makeToolCard(const QString& toolId, const QString& title,
                                      const QString& description) {
    // Cards are buttons: keyboard-focusable, screen-reader labelled,
    // and they navigate instead of acting. No emoji icons.
    QPushButton* card = new QPushButton(title + "\n" + description);
    card->setMinimumHeight(72);
    connect(card, &QPushButton::clicked, this, [this, toolId]() {
        emit toolSelected(toolId);
    });
    return card;
}

QString ToolsView::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}

qint64 ToolsView::countFilesUnderRoot() const {
    if (!m_rootNode) return 0;
    qint64 count = 0;
    // Iterative traversal (no recursion): the scanned tree can be deep.
    QVector<std::shared_ptr<FileSystemNode>> stack{m_rootNode};
    while (!stack.isEmpty()) {
        auto node = stack.takeLast();
        if (!node->isDirectory()) count++;
        for (const auto& child : node->getChildren()) stack.append(child);
    }
    return count;
}

void ToolsView::onRunAllClicked() {
    if (!m_rootNode) {
        QMessageBox::warning(this, "No Scan", "Scan a drive first.");
        return;
    }
    if (m_runAllActive) return;
    emit runAllRequested();
    m_runAllActive = true;
    m_duplicateWastedBytes = 0;
    m_duplicateGroupCount = 0;
    m_largeFilesBytes = 0;
    m_largeFileCount = 0;
    m_oldFilesBytes = 0;
    m_oldFileCount = 0;
    m_summaryLabel->clear();
    m_runAllBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progressBar->setVisible(true);
    m_runStep = RunStep::LargeFiles;
    runNextStep();
}

void ToolsView::onCancelClicked() {
    // Cancel only the async steps; the sync steps already finished.
    m_duplicateService.cancelSearch();
    m_searchService.cancelSearch();
    m_runAllActive = false;
    m_runStep = RunStep::Idle;
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_runAllBtn->setEnabled(m_rootNode != nullptr);
    appendSummaryLine("Run All Checks cancelled — results above are partial.");
    m_statusLabel->setText("Cancelled.");
}

void ToolsView::runNextStep() {
    if (!m_runAllActive || !m_rootNode) { finishRunAll(); return; }

    switch (m_runStep) {
        case RunStep::LargeFiles: {
            m_statusLabel->setText("Checking large files...");
            // Synchronous, bounded by the service's limit (default 100).
            const auto large = m_largeFileService.findLargeFiles(m_rootNode, 100);
            m_largeFileCount = large.size();
            m_largeFilesBytes = 0;
            for (const auto& f : large) m_largeFilesBytes += f.size;
            appendSummaryLine(QString("Large files: %1 files in the top 100, %2 total.")
                                  .arg(m_largeFileCount).arg(formatBytes(m_largeFilesBytes)));
            m_runStep = RunStep::FileTypes;
            runNextStep();
            break;
        }
        case RunStep::FileTypes: {
            m_statusLabel->setText("Checking file types...");
            const auto stats = m_fileTypeService.analyzeFileTypes(m_rootNode);
            qint64 totalFiles = 0;
            for (const auto& s : stats) totalFiles += s.fileCount;
            appendSummaryLine(QString("File types: %1 categories, %2 files.")
                                  .arg(stats.size()).arg(totalFiles));
            m_runStep = RunStep::Duplicates;
            runNextStep();
            break;
        }
        case RunStep::Duplicates: {
            m_statusLabel->setText("Checking duplicates...");
            // Async: onDuplicatesFinished() continues the sequence.
            m_duplicateService.startSearch(m_rootNode);
            break;
        }
        case RunStep::OldFiles: {
            m_statusLabel->setText("Checking old and unused files...");
            SearchCriteria criteria;
            criteria.modifiedBefore = QDateTime::currentDateTime().addDays(-kOldFileDays);
            criteria.includeHidden = false;
            // Async: onOldFilesFinished() continues the sequence.
            m_searchService.startSearch(m_rootPath, criteria);
            break;
        }
        case RunStep::Done:
        case RunStep::Idle:
            finishRunAll();
            break;
    }
}

void ToolsView::onDuplicatesFinished(bool success) {
    if (!m_runAllActive || m_runStep != RunStep::Duplicates) return;
    if (success) {
        const auto groups = m_duplicateService.getDuplicates();
        m_duplicateGroupCount = groups.size();
        m_duplicateWastedBytes = m_duplicateService.getWastedSpace();
        appendSummaryLine(QString("Duplicates: %1 groups, %2 reclaimable if all but one copy per group is removed.")
                              .arg(m_duplicateGroupCount).arg(formatBytes(m_duplicateWastedBytes)));
    } else {
        appendSummaryLine("Duplicates: check did not complete.");
    }
    m_runStep = RunStep::OldFiles;
    runNextStep();
}

void ToolsView::onOldFilesBatch(QVector<std::shared_ptr<FileSystemNode>> results) {
    if (!m_runAllActive || m_runStep != RunStep::OldFiles) return;
    for (const auto& node : results) {
        if (node && !node->isDirectory()) {
            m_oldFileCount++;
            m_oldFilesBytes += node->getSize();
        }
    }
}

void ToolsView::onOldFilesFinished(qint64 totalMatches, bool wasCancelled) {
    Q_UNUSED(totalMatches);
    if (!m_runAllActive || m_runStep != RunStep::OldFiles) return;
    appendSummaryLine(QString("Old & unused (not modified in %1 days): %2 files, %3.")
                          .arg(kOldFileDays).arg(m_oldFileCount).arg(formatBytes(m_oldFilesBytes)));
    if (wasCancelled)
        appendSummaryLine("Old-file check was cancelled — its count is partial.");
    m_runStep = RunStep::Done;
    runNextStep();
}

void ToolsView::finishRunAll() {
    m_runAllActive = false;
    m_runStep = RunStep::Idle;
    m_cancelBtn->setEnabled(false);
    m_progressBar->setVisible(false);
    m_runAllBtn->setEnabled(m_rootNode != nullptr);
    appendSummaryLine(QString("Reclaimable (duplicates only): %1. "
                              "Large and old files are reported, not counted as reclaimable.")
                          .arg(formatBytes(m_duplicateWastedBytes)));
    m_statusLabel->setText(QString("Run All Checks complete. %1 files under the scan root.")
                               .arg(countFilesUnderRoot()));
}

void ToolsView::appendSummaryLine(const QString& line) {
    const QString current = m_summaryLabel->text();
    m_summaryLabel->setText(current.isEmpty() ? line : current + "\n" + line);
}
