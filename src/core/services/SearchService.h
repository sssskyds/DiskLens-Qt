#ifndef SEARCHSERVICE_H
#define SEARCHSERVICE_H

#include "core/models/FileSystemNode.h"
#include <QObject>
#include <QThread>
#include <QDateTime>
#include <QStringList>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <atomic>
#include <optional>
#include <memory>

/**
 * @brief Full search criteria with all supported filters.
 * Filters are evaluated cheapest-first: name -> extension -> hidden ->
 * size -> date -> category -> content (most expensive, last).
 */
struct SearchCriteria {
    QString nameText;                          // filename contains
    QString globPattern;                       // glob match (e.g., "*.log")
    QStringList extensions;                    // filter by extensions (leading dot optional)
    std::optional<quint64> minSize;
    std::optional<quint64> maxSize;
    std::optional<QDateTime> modifiedAfter;
    std::optional<QDateTime> modifiedBefore;
    std::optional<QDateTime> createdAfter;
    std::optional<QDateTime> createdBefore;
    QStringList categories;                    // e.g., "Images", "Videos"
    int maxDepth = 10;                         // Must be >= 0; > 50 is clamped to 50.
    bool includeHidden = false;
    QStringList excludePatterns;               // Glob patterns matched against the full path.
    QString containsText;                      // content search (text files only)
    bool regex = false;
    bool caseSensitive = false;
    // Directory symlinks are NOT followed when false (the default), so a
    // symlink loop cannot hang the search. Set true only when the caller
    // deliberately wants to search through linked directories.
    bool followSymlinks = false;
};

/**
 * @brief Worker thread that performs the actual search traversal.
 * Streams results back in batches via signals.
 */
class SearchWorker : public QThread {
    Q_OBJECT
public:
    SearchWorker(const QString& rootPath, const SearchCriteria& criteria, QObject* parent = nullptr);
    void cancel();
    // Resets the cancel flag. Called only by SearchService::startSearch(),
    // before start(); run() NEVER resets it.
    void resetCancel() { m_cancelRequested.store(false); }
    bool isCancelled() const { return m_cancelRequested.load(); }

signals:
    void resultsBatch(QVector<std::shared_ptr<FileSystemNode>> results);
    void progressUpdated(qint64 filesChecked, qint64 matchesFound, const QString& currentPath);
    void searchFinished(qint64 totalMatches, bool wasCancelled);
    // Emitted once when the search cannot start (empty root, invalid
    // maxDepth, invalid regex). searchFinished(0, false) follows it.
    void searchError(const QString& message);

protected:
    void run() override;

private:
    // Iterative traversal with an explicit stack (no recursion) and one
    // QDirIterator per directory (streamed, not loaded whole).
    void searchTree();
    bool matchesCriteria(const QFileInfo& fi, const QString& category);
    bool matchesContent(const QString& filePath);
    QString classifyCategory(const QString& ext);

    QString m_rootPath;
    SearchCriteria m_criteria;
    // std::atomic_bool cancel flag. Reset only in startSearch() before
    // start(); run() NEVER resets it.
    std::atomic_bool m_cancelRequested{false};

    qint64 m_filesChecked = 0;
    qint64 m_matchesFound = 0;
    QVector<std::shared_ptr<FileSystemNode>> m_batch;
    static const int BATCH_SIZE = 50;

    // Compiled ONCE in run() before traversal starts -- never per file
    // or per line. Empty when the corresponding criterion is unused.
    QRegularExpression m_nameRegex;
    QRegularExpression m_contentRegex;
    QRegularExpression m_globRegex;
    QVector<QRegularExpression> m_excludeRegexes;
    // Normalised extension set (lower-case, no leading dot).
    QSet<QString> m_extensionSet;
};

/**
 * @brief Service facade for advanced search.
 * Manages the worker thread lifecycle.
 */
class SearchService : public QObject {
    Q_OBJECT
public:
    explicit SearchService(QObject* parent = nullptr);
    ~SearchService();

    void startSearch(const QString& rootPath, const SearchCriteria& criteria);
    void cancelSearch();
    bool isSearching() const;

signals:
    void resultsBatch(QVector<std::shared_ptr<FileSystemNode>> results);
    void progressUpdated(qint64 filesChecked, qint64 matchesFound, const QString& currentPath);
    void searchFinished(qint64 totalMatches, bool wasCancelled);
    void searchError(const QString& message);

private:
    SearchWorker* m_worker = nullptr;
};

#endif // SEARCHSERVICE_H
