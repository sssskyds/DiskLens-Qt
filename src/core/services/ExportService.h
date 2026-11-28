// DiskLens-Qt v2 — ExportService
//
// P0 fixes vs. the v1 audit (section 1.5):
//   * Cancel is std::atomic_bool, set BEFORE the worker starts and
//     checked before commit(): a cancelled export calls
//     QSaveFile::cancelWriting() and emits exportFinished(false) —
//     a partial file never masquerades as a complete export.
//   * CSV formula-injection guard: csvField() prefixes any field whose
//     first non-space character is one of = + - @ tab CR | % with a
//     single quote, and quotes fields containing , " \n \r. (Quoting
//     alone does not stop Excel executing a leading "=" formula.)
//   * ExportOptions are honoured in ALL formats: includeHidden,
//     includeSize, includeCategory and includeExtension gate the
//     corresponding columns / line suffixes in CSV, Markdown and
//     TreeText — not only in CSV.
//   * startExport() has a null-root guard (emits finished(false),
//     starts no worker) and clamps maxDepth to 1..50.
//   * QSaveFile atomic commit is kept; the previous worker is never
//     overwritten while still running — if it does not stop within the
//     wait timeout, the new export is refused instead of orphaning it.
//   * The worker destructor path no longer destroys a running thread:
//     cancelExport() cancels and waits, and startExport() refuses to
//     replace a worker that is still running after the wait.
//
// API changes vs. v1:
//   * ExportWorker::cancel() now sets std::atomic_bool (was a
//     QMutex-guarded bool reset to false at the start of run(), which
//     lost a cancel issued between startExport() and run()).
//   * New public static: ExportWorker::csvField() (the injection guard,
//     testable without a worker) and ExportService::clampMaxDepth().
//   * ExportOptions gains no new fields; maxDepth is clamped on use.
//   * CSV now writes a UTF-8 BOM (v1 audit E11: Excel mojibake without
//     one) and the Created column is left EMPTY: FileSystemNode carries
//     no creation date, and v1 silently wrote the modified date there.
//   * TreeText traversal is rewritten: v1 wrote each child inline and
//     then recursed with depth+2, skipping levels and duplicating
//     lines. v2 recurses once per node with depth+1 and correct
//     tree connectors at every level.

#ifndef EXPORTSERVICE_H
#define EXPORTSERVICE_H

#include "core/models/FileSystemNode.h"
#include <QObject>
#include <QThread>
#include <QStringList>
#include <atomic>
#include <memory>

/**
 * @brief Export configuration options.
 */
struct ExportOptions {
    enum Format { TreeText, Markdown, CSV };
    Format format = CSV;
    int maxDepth = 6;               // Clamped to 1..50 on use.
    bool includeHidden = false;     // Honoured in every format.
    bool includeSize = true;        // Honoured in every format.
    bool includeCreatedDate = true;
    bool includeModifiedDate = true;
    bool includeOwner = false;
    bool includeCategory = true;    // Honoured in every format.
    bool includeExtension = true;   // Honoured in every format.
    bool selectedPathsOnly = false;
    QStringList selectedPaths;
};

/**
 * @brief Worker thread for heavy export jobs (streaming writes).
 *
 * Threading contract: only this thread touches m_root / m_itemsWritten /
 * the QSaveFile. Cancel is an atomic flag set from any thread and read
 * here before every node and — critically — before commit().
 */
class ExportWorker : public QThread {
    Q_OBJECT
public:
    ExportWorker(std::shared_ptr<FileSystemNode> root,
                 const QString& outputPath,
                 const ExportOptions& opts,
                 QObject* parent = nullptr);
    void cancel();
    bool isCancelled() const { return m_cancelRequested.load(); }

    // CSV field guard (formula-injection + quoting). Public and static
    // so it can be unit-tested without running a worker:
    //  - a field whose first non-space character is one of
    //    = + - @ TAB CR | % is prefixed with a single quote;
    //  - a field containing , " \n \r is wrapped in double quotes with
    //    embedded quotes doubled.
    static QString csvField(const QString& value);

signals:
    void progressUpdated(int itemsWritten, const QString& currentItem);
    void exportFinished(bool success, const QString& outputPath);

protected:
    void run() override;

private:
    void exportTreeText(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth, const QString& indent, const QString& connector);
    void exportMarkdown(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth);
    void exportCsv(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth);
    void writeMarkdownHeader(QTextStream& out);
    void writeMarkdownSummary(QTextStream& out);
    QString formatBytes(qint64 bytes);
    // A node is hidden when its name starts with '.' (FileSystemNode
    // carries no hidden flag). Honours m_opts.includeHidden; when the
    // flag is false, hidden directories are pruned with their subtree.
    bool isHiddenNode(const std::shared_ptr<FileSystemNode>& node) const;
    bool shouldSkipNode(const std::shared_ptr<FileSystemNode>& node) const;

    std::shared_ptr<FileSystemNode> m_root;
    QString m_outputPath;
    ExportOptions m_opts;
    std::atomic_bool m_cancelRequested{false};
    int m_itemsWritten = 0;
};

/**
 * @brief Service facade for export operations.
 */
class ExportService : public QObject {
    Q_OBJECT
public:
    explicit ExportService(QObject* parent = nullptr);
    ~ExportService() override;

    // Null-root guard: root == nullptr or outputPath empty emits
    // exportFinished(false, outputPath) and starts no worker.
    void startExport(std::shared_ptr<FileSystemNode> root,
                     const QString& outputPath,
                     const ExportOptions& opts);
    void cancelExport();
    bool isExporting() const;

    static int clampMaxDepth(int depth) { return qBound(1, depth, 50); }

signals:
    void progressUpdated(int itemsWritten, const QString& currentItem);
    void exportFinished(bool success, const QString& outputPath);

private:
    ExportWorker* m_worker = nullptr;
};

#endif // EXPORTSERVICE_H
