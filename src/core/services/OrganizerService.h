// DiskLens-Qt v2 — OrganizerService
//
// P0 fixes vs. the v1 audit (DiskLens-Qt-Audit-2026-11-28, section 1.2):
//   * preview() is a stale snapshot in v1. apply() now re-checks
//     QFile::exists(dest) at apply time instead of trusting
//     OrganizeAction::hasConflict from preview.
//   * Duplicate destinationPaths inside one batch are detected (QSet):
//     the 2nd and later actions for the same destination are forced to
//     AutoRename (or Skip when the mode is Skip); they are never allowed
//     to overwrite the file the first action just moved there.
//   * Self-move (canonical source == canonical destination) is counted
//     as skipped, not failed and never deleted.
//   * customFolder / template rule folders are validated: the cleaned
//     destination must stay under the canonical source directory.
//     "..", absolute paths and drive components are rejected.
//   * resolveConflict() NEVER returns the occupied path on exhaustion:
//     it returns an empty QString and the caller counts that action
//     as failed/skipped.
//   * Cancel uses std::atomic_bool and is checked once per file.
//
// Template support: applyTemplate / previewFromTemplate live HERE, not
// in TemplateService. TemplateService only persists and validates
// OrganizerTemplate objects (QSettings JSON); this service turns a
// validated template into moves. That split keeps file-system effects
// in exactly one service.
//
// API changes vs. v1:
//   * ConflictResolution gains the alias ConflictMode (same enum).
//   * OrganizeAction gains `skippedReason` (why preview/apply skipped it).
//   * New: previewFromTemplate(), applyTemplate(), isSafeTargetFolder(),
//     isPathUnder(), cancel() now uses std::atomic_bool.
//   * applyFinished() signature is unchanged (succeeded, failed, skipped).
//   * The v1 `bool m_cancelRequested` member is replaced by
//     std::atomic_bool m_cancelRequested.

#ifndef ORGANIZERSERVICE_H
#define ORGANIZERSERVICE_H

#include "core/services/TemplateService.h"
#include <QObject>
#include <QString>
#include <QVector>
#include <QDateTime>
#include <atomic>

/**
 * @brief Describes a single planned file move during organization.
 */
struct OrganizeAction {
    QString sourcePath;
    QString destinationPath;
    QString ruleApplied;
    qint64  sizeBytes = 0;
    bool    hasConflict = false;
    QString conflictInfo;
    // Set by preview()/apply() when the action will not / did not run,
    // e.g. "already in target folder", "duplicate destination in batch",
    // "destination escapes source folder". Empty when the action is live.
    QString skippedReason;
};

/**
 * @brief Conflict resolution strategy.
 */
enum class ConflictResolution {
    Skip,
    AutoRename,
    Overwrite
};

// Task-facing name for the same enum; existing callers use
// ConflictResolution, new code may use ConflictMode.
using ConflictMode = ConflictResolution;

/**
 * @brief Organizer rule types (unchanged from v1).
 */
enum class OrganizerRule {
    ByExtensionCategory,    // Images/, Videos/, Documents/, etc.
    ByYearMonth,            // 2024/01/ (based on modified time)
    BySizeTier,             // Tiny/, Small/, Medium/, Large/, Huge/
    ByFirstLetter,          // A/, B/, C/, ...
    ByCustomGlob            // User-defined glob → folder mapping
};

/**
 * @brief Service for rule-based bulk file organization.
 * Supports preview (dry-run) before applying changes.
 *
 * Safety contract (P0):
 *  - preview() never touches the filesystem.
 *  - apply() re-validates every action immediately before moving it:
 *    source must still exist, destination is re-checked for existence,
 *    self-moves are skipped, and a destination that is already taken
 *    inside this batch is never overwritten.
 *  - No destination is ever created outside the canonical source
 *    directory. A target folder that escapes it is rejected outright.
 *  - Overwrite mode removes an existing destination file only after
 *    verifying it exists and is not the source file itself.
 */
class OrganizerService : public QObject {
    Q_OBJECT
public:
    explicit OrganizerService(QObject* parent = nullptr);

    // Preview generates actions without touching the filesystem.
    // An empty return with no error signal means "nothing matched" or
    // "source directory invalid / target folder rejected" — check
    // lastError() to distinguish them.
    QVector<OrganizeAction> preview(const QString& sourceDir,
                                     OrganizerRule rule,
                                     bool recursive = false,
                                     const QString& customGlob = "",
                                     const QString& customFolder = "");

    // Preview moves for one validated organizer template. Files with no
    // matching rule are returned as actions whose destinationPath is
    // empty and skippedReason is "no matching rule (stays put)", so the
    // UI can show them instead of silently dropping them.
    QVector<OrganizeAction> previewFromTemplate(const OrganizerTemplate& tmpl,
                                                 const QString& sourceDir,
                                                 bool recursive = false);

    // Apply executes the planned actions. Safe to call with the output
    // of preview() or previewFromTemplate().
    void apply(const QVector<OrganizeAction>& actions,
               ConflictResolution conflictMode);

    // Convenience: preview + apply for one template in a single call.
    // Returns false (and emits error()) when the template is invalid
    // or the preview is empty; otherwise behaves exactly like apply().
    bool applyTemplate(const OrganizerTemplate& tmpl,
                       const QString& sourceDir,
                       ConflictResolution conflictMode,
                       bool recursive = false);

    // Cancel a running apply() (or previewFromTemplate()). Checked once
    // per file; apply() reports the unprocessed remainder as skipped.
    void cancel();
    bool isCancelled() const { return m_cancelRequested.load(); }

    // Last validation / apply error, empty when the last call succeeded.
    QString lastError() const { return m_lastError; }

    // Static helpers
    static QString ruleToString(OrganizerRule rule);
    static QStringList availableRules();

    // Returns true when `folder` is a safe relative folder path: no
    // absolute path, no drive component, no ".." segment, no empty
    // segment, no NUL. Nested "Images/2024" is allowed; "../x" is not.
    static bool isSafeTargetFolder(const QString& folder);

    // Returns true when `child` (cleaned) is `parent` itself or lies
    // strictly under it. Both paths are cleaned before comparison; on
    // Windows the comparison is case-insensitive.
    static bool isPathUnder(const QString& parent, const QString& child);

    // Cleaned absolute destination for (sourceDir, targetFolder, fileName),
    // or an empty QString when the folder is unsafe or the result would
    // escape sourceDir. Never returns a path outside sourceDir.
    static QString safeDestinationPath(const QString& sourceDir,
                                       const QString& targetFolder,
                                       const QString& fileName);

signals:
    void applyProgress(int completed, int total, const QString& currentFile);
    void applyFinished(int succeeded, int failed, int skipped);
    void error(const QString& message);

private:
    QString classifyByExtension(const QString& ext);
    QString classifyBySizeTier(qint64 bytes);
    QString classifyByYearMonth(const QDateTime& modified);
    QString classifyByFirstLetter(const QString& name);
    // Returns the first free "name (2).ext" style path, or an EMPTY
    // QString when no free name exists within the attempt budget.
    // NEVER returns the occupied path.
    QString resolveConflict(const QString& destPath, ConflictResolution mode);

    std::atomic_bool m_cancelRequested{false};
    QString m_lastError;
};

#endif // ORGANIZERSERVICE_H
