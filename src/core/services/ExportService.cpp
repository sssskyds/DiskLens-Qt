// DiskLens-Qt v2 — ExportService implementation.
// See ExportService.h for the safety contract and API changes vs. v1.
#include "core/services/ExportService.h"
#include <QFile>
#include <QSaveFile>
#include <QTextStream>
#include <QDateTime>
#include <QDir>
#include <QPointer>

// ─── ExportWorker ────────────────────────────────────────────────

ExportWorker::ExportWorker(std::shared_ptr<FileSystemNode> root,
                           const QString& outputPath,
                           const ExportOptions& opts,
                           QObject* parent)
    : QThread(parent), m_root(root), m_outputPath(outputPath), m_opts(opts)
{
    m_opts.maxDepth = ExportService::clampMaxDepth(m_opts.maxDepth);
}

void ExportWorker::cancel() {
    m_cancelRequested.store(true);
}

QString ExportWorker::csvField(const QString& value) {
    QString field = value;
    // Formula-injection guard (v1 P0): Excel/LibreOffice execute a cell
    // whose first character is = + - @ (and, in some parsers, TAB, CR,
    // | or %). Quoting does NOT stop that, so prefix a single quote.
    // Leading whitespace does not help either — check the first
    // non-space character.
    // Leading spaces are skipped when looking for the trigger character;
    // a leading TAB is itself a trigger, so only ' ' is skipped here.
    int first = 0;
    while (first < field.size() && field[first] == ' ') {
        first++;
    }
    if (first < field.size()) {
        const QChar c = field[first];
        if (c == '=' || c == '+' || c == '-' || c == '@'
            || c == '\t' || c == '\r' || c == '|' || c == '%') {
            field.insert(first, '\'');
        }
    }
    // Quoting: fields containing , " \n \r are wrapped in double quotes
    // with embedded quotes doubled. The single quote above is preserved
    // inside the quotes.
    if (field.contains(',') || field.contains('"')
        || field.contains('\n') || field.contains('\r')) {
        return '"' + QString(field).replace('"', "\"\"") + '"';
    }
    return field;
}

bool ExportWorker::isHiddenNode(const std::shared_ptr<FileSystemNode>& node) const {
    return node && node->getName().startsWith('.');
}

bool ExportWorker::shouldSkipNode(const std::shared_ptr<FileSystemNode>& node) const {
    if (!node) return true;
    if (!m_opts.includeHidden && isHiddenNode(node)) return true;
    if (m_opts.selectedPathsOnly && !m_opts.selectedPaths.isEmpty()
        && !m_opts.selectedPaths.contains(node->getPath())) {
        // Keep directories that are ancestors of a selected path so the
        // selected files remain reachable; prune everything else.
        bool ancestor = false;
        for (const QString& selected : m_opts.selectedPaths) {
            if (selected.startsWith(node->getPath() + '/')) { ancestor = true; break; }
        }
        if (!ancestor) return true;
    }
    return false;
}

QString ExportWorker::formatBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}

void ExportWorker::run() {
    m_itemsWritten = 0;
    // NOTE: m_cancelRequested is NOT reset here (v1 bug: a cancel issued
    // between startExport() and run() was lost). It starts false in the
    // constructor; cancelExport() is the only writer besides cancel().

    if (!m_root) {
        emit exportFinished(false, m_outputPath);
        return;
    }

    // Use QSaveFile for atomic writes.
    QSaveFile file(m_outputPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit exportFinished(false, m_outputPath);
        return;
    }

    QTextStream out(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    out.setEncoding(QStringConverter::Utf8);
#else
    out.setCodec("UTF-8");
#endif

    if (m_opts.format == ExportOptions::CSV) {
        // UTF-8 BOM so Excel opens the file as UTF-8 (v1 audit E11).
        out << QChar(0xFEFF);
    }

    switch (m_opts.format) {
        case ExportOptions::TreeText:
            exportTreeText(out, m_root, 0, "", "");
            break;
        case ExportOptions::Markdown:
            writeMarkdownHeader(out);
            exportMarkdown(out, m_root, 0);
            writeMarkdownSummary(out);
            break;
        case ExportOptions::CSV: {
            // Header honours the option flags (v1 wrote Size/Extension/
            // Category unconditionally and ignored includeHidden).
            out << "Name,Path";
            if (m_opts.includeSize) out << ",Size (bytes),Size";
            if (m_opts.includeExtension) out << ",Extension";
            if (m_opts.includeCategory) out << ",Category";
            if (m_opts.includeModifiedDate) out << ",Modified";
            if (m_opts.includeCreatedDate)  out << ",Created";
            if (m_opts.includeOwner)        out << ",Owner";
            out << "\n";
            exportCsv(out, m_root, 0);
            break;
        }
    }

    // Cancel check BEFORE commit (v1 P0): a cancelled export must not
    // commit a partial file as a success. cancelWriting() discards the
    // temporary file, so no partial output is left behind.
    if (m_cancelRequested.load()) {
        file.cancelWriting();
        emit exportFinished(false, m_outputPath);
        return;
    }

    if (file.commit()) {
        emit exportFinished(true, m_outputPath);
    } else {
        emit exportFinished(false, m_outputPath);
    }
}

void ExportWorker::exportTreeText(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth, const QString& indent, const QString& connector) {
    if (m_cancelRequested.load()) return;
    if (!node || shouldSkipNode(node)) return;
    if (depth > m_opts.maxDepth) return;

    // Names are single-line in this format: strip CR/LF so one file can
    // never inject a fake tree row.
    QString name = node->getName();
    name.replace('\r', ' ').replace('\n', ' ');
    QString line = indent + connector + name;
    if (node->isDirectory()) line += "/";
    if (m_opts.includeSize) line += "  [" + formatBytes(node->getSize()) + "]";
    if (m_opts.includeCategory && !node->getCategory().isEmpty())
        line += "  (" + node->getCategory() + ")";
    if (m_opts.includeExtension && !node->isDirectory() && !node->getExtension().isEmpty())
        line += "  [." + node->getExtension() + "]";
    out << line << "\n";
    m_itemsWritten++;
    if (m_itemsWritten % 500 == 0)
        emit progressUpdated(m_itemsWritten, node->getName());

    if (node->isDirectory()) {
        // Continuation indent for this node's children: a "`-- " parent
        // contributes spaces, an "|-- " parent contributes a vertical bar.
        const QString childIndent = indent
            + (connector.isEmpty() ? QString() : (connector == "`-- " ? "    " : "|   "));
        const auto& children = node->getChildren();
        for (int i = 0; i < children.size(); i++) {
            if (m_cancelRequested.load()) return;
            const bool isLast = (i == children.size() - 1);
            exportTreeText(out, children[i], depth + 1, childIndent,
                           isLast ? "`-- " : "|-- ");
        }
    }
}

void ExportWorker::writeMarkdownHeader(QTextStream& out) {
    out << "# DiskLens Export Report\n\n";
    out << "**Generated**: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n\n";
    // Escape backticks so a hostile root path cannot break out of the
    // inline-code fence (v1 audit E7).
    const QString rootPath = QString(m_root->getPath()).replace('`', '\'');
    out << "**Root Path**: `" << rootPath << "`\n\n";
    out << "**Total Size**: " << formatBytes(m_root->getSize()) << "\n\n";
    out << "---\n\n";
    out << "## Directory Structure\n\n";
    out << "```\n";
}

void ExportWorker::writeMarkdownSummary(QTextStream& out) {
    out << "```\n\n";
    out << "---\n\n";
    out << "*Exported by DiskLens*\n";
}

void ExportWorker::exportMarkdown(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth) {
    if (m_cancelRequested.load()) return;
    if (!node || shouldSkipNode(node)) return;
    if (depth > m_opts.maxDepth) return;

    QString name = node->getName();
    name.replace('\r', ' ').replace('\n', ' ');
    // Fence breakout guard: a name containing ``` would close the code
    // fence opened in writeMarkdownHeader().
    name.replace("```", "'''");

    QString indent;
    for (int i = 0; i < depth; i++) indent += "  ";

    QString entry = indent + name;
    if (node->isDirectory()) entry += "/";
    if (m_opts.includeSize) entry += " (" + formatBytes(node->getSize()) + ")";
    if (m_opts.includeCategory && !node->getCategory().isEmpty())
        entry += " [" + node->getCategory() + "]";
    if (m_opts.includeExtension && !node->isDirectory() && !node->getExtension().isEmpty())
        entry += " [." + node->getExtension() + "]";
    out << entry << "\n";
    m_itemsWritten++;
    if (m_itemsWritten % 500 == 0)
        emit progressUpdated(m_itemsWritten, node->getName());

    if (node->isDirectory()) {
        for (const auto& child : node->getChildren()) {
            if (m_cancelRequested.load()) return;
            exportMarkdown(out, child, depth + 1);
        }
    }
}

void ExportWorker::exportCsv(QTextStream& out, std::shared_ptr<FileSystemNode> node, int depth) {
    if (m_cancelRequested.load()) return;
    if (!node || shouldSkipNode(node)) return;
    if (depth > m_opts.maxDepth) return;

    if (!node->isDirectory()) {
        out << csvField(node->getName()) << "," << csvField(node->getPath());
        if (m_opts.includeSize) {
            out << "," << node->getSize() << "," << csvField(formatBytes(node->getSize()));
        }
        if (m_opts.includeExtension) out << "," << csvField(node->getExtension());
        if (m_opts.includeCategory) out << "," << csvField(node->getCategory());
        if (m_opts.includeModifiedDate) {
            out << "," << csvField(node->getLastModified().toString("yyyy-MM-dd HH:mm:ss"));
        }
        if (m_opts.includeCreatedDate) {
            // FileSystemNode carries no creation date. v1 wrote the
            // modified date here; v2 leaves it empty rather than lying.
            out << "," << csvField(QString());
        }
        if (m_opts.includeOwner) {
            out << "," << csvField(QString()); // Owner is not tracked by the Qt port.
        }
        out << "\n";
        m_itemsWritten++;
        if (m_itemsWritten % 1000 == 0)
            emit progressUpdated(m_itemsWritten, node->getName());
    }

    if (node->isDirectory()) {
        for (const auto& child : node->getChildren()) {
            if (m_cancelRequested.load()) return;
            exportCsv(out, child, depth + 1);
        }
    }
}

// ─── ExportService ───────────────────────────────────────────────

ExportService::ExportService(QObject* parent) : QObject(parent) {}

ExportService::~ExportService() {
    cancelExport();
    // Never destroy a running QThread: after the bounded cancel above,
    // wait without a timeout. The worker checks the atomic cancel flag
    // before every node, so this only blocks on a worker stuck inside a
    // single node write.
    if (m_worker && m_worker->isRunning())
        m_worker->wait();
}

void ExportService::startExport(std::shared_ptr<FileSystemNode> root,
                                const QString& outputPath,
                                const ExportOptions& opts) {
    // Null-root guard (v1 P0 E6: a null root segfaulted the worker).
    if (!root || outputPath.trimmed().isEmpty()) {
        emit exportFinished(false, outputPath);
        return;
    }

    if (m_worker) {
        cancelExport();
        if (m_worker && !m_worker->isRunning()) {
            // The thread has finished but the queued finished() lambda
            // has not run yet. The thread is done, so dropping the
            // pointer is safe (deleteLater still deletes the object).
            m_worker = nullptr;
        }
        if (m_worker) {
            // The previous worker did not stop within the wait timeout.
            // Refuse the new export instead of overwriting m_worker and
            // orphaning a running thread (v1 bug: the old worker's
            // finished lambda then nulled m_worker under the new one).
            emit exportFinished(false, outputPath);
            return;
        }
    }

    ExportOptions clamped = opts;
    clamped.maxDepth = clampMaxDepth(clamped.maxDepth);

    m_worker = new ExportWorker(root, outputPath, clamped);
    connect(m_worker, &ExportWorker::progressUpdated, this, &ExportService::progressUpdated);
    connect(m_worker, &ExportWorker::exportFinished, this, &ExportService::exportFinished);
    connect(m_worker, &ExportWorker::finished, m_worker, &QObject::deleteLater);
    // Clear the pointer only if the finishing worker is still the
    // current one; a stale lambda must never null a newer worker.
    connect(m_worker, &ExportWorker::finished, this, [this, worker = QPointer<ExportWorker>(m_worker)]() {
        if (m_worker == worker) m_worker = nullptr;
    });
    m_worker->start();
}

void ExportService::cancelExport() {
    if (m_worker && m_worker->isRunning()) {
        m_worker->cancel();
        // Bounded wait: the worker checks the atomic flag before every
        // node, so it should stop promptly. If it does not, the caller
        // (startExport/destructor) treats it as still running instead
        // of destroying a live QThread.
        m_worker->wait(5000);
    }
}

bool ExportService::isExporting() const {
    return m_worker && m_worker->isRunning();
}
