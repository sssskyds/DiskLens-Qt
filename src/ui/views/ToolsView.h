// DiskLens-Qt v2 — ToolsView
//
// A menu view: six tool cards plus "Run All Checks". Each card is a
// plain QPushButton (no emoji — emoji are font-dependent and hostile
// to screen readers, v1 audit M-section).
//
// Run All Checks runs the real checks in sequence and shows a summary
// (counts + reclaimable bytes). It moves, deletes or modifies NOTHING.
// The checks reuse the existing services, via their signals — no fake
// or invented results:
//   * DuplicateService::startSearch(root)      -> duplicate groups / wasted space
//   * LargeFileService::findLargeFiles(root)   -> large-file count / bytes (sync)
//   * FileTypeService::analyzeFileTypes(root)  -> category breakdown (sync)
//   * SearchService (criteria: modifiedBefore = now - 180 days)
//                                              -> old & unused file count / bytes
// Auto-Organise and Cleanup Centre have no read-only "check" of their
// own; their Run All rows report the live file count under the scan
// root and direct the user to the card. Analyse Any Folder is a
// navigation action, not a check: its card emits toolSelected() and
// the parent opens a folder picker.
//
// Tool ids (stable, used in toolSelected(QString)): "duplicates",
// "large-files", "organizer", "cleanup", "old-unused",
// "analyse-folder".

#ifndef TOOLSVIEW_H
#define TOOLSVIEW_H

#include "core/models/FileSystemNode.h"
#include "core/services/DuplicateService.h"
#include "core/services/LargeFileService.h"
#include "core/services/FileTypeService.h"
#include "core/services/SearchService.h"
#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <memory>

class ToolsView : public QWidget {
    Q_OBJECT
public:
    explicit ToolsView(QWidget* parent = nullptr);

    void setScanResult(std::shared_ptr<FileSystemNode> root);
    void clear();

    // Files older than this are counted as "old & unused" by Run All.
    static constexpr int kOldFileDays = 180;

signals:
    // A card was chosen; the parent navigates to that tool. `toolId` is
    // one of the six ids listed in the header comment above.
    void toolSelected(const QString& toolId);
    void runAllRequested();

private slots:
    void onRunAllClicked();
    void onCancelClicked();
    void onDuplicatesFinished(bool success);
    void onOldFilesFinished(qint64 totalMatches, bool wasCancelled);
    void onOldFilesBatch(QVector<std::shared_ptr<FileSystemNode>> results);

private:
    void setupUI();
    QPushButton* makeToolCard(const QString& toolId, const QString& title,
                              const QString& description);
    void runNextStep();
    void finishRunAll();
    void appendSummaryLine(const QString& line);
    static QString formatBytes(qint64 bytes);
    qint64 countFilesUnderRoot() const;

    enum class RunStep { Idle, LargeFiles, FileTypes, Duplicates, OldFiles, Done };

    std::shared_ptr<FileSystemNode> m_rootNode;
    DuplicateService m_duplicateService;
    LargeFileService m_largeFileService;
    FileTypeService m_fileTypeService;
    SearchService m_searchService;

    RunStep m_runStep = RunStep::Idle;
    bool m_runAllActive = false;
    // Accumulated Run All results (reclaimable = duplicate wasted space
    // only; large/old files are reported as counts + bytes, never as
    // "safe to delete" totals).
    qint64 m_duplicateWastedBytes = 0;
    int m_duplicateGroupCount = 0;
    qint64 m_largeFilesBytes = 0;
    int m_largeFileCount = 0;
    qint64 m_oldFilesBytes = 0;
    qint64 m_oldFileCount = 0;
    QString m_rootPath;

    QPushButton* m_runAllBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
};

#endif // TOOLSVIEW_H
