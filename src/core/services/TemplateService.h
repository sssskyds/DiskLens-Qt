// DiskLens-Qt v2 — TemplateService
//
// This service owns ORGANIZER templates only: an id, a display name, a
// target folder (relative to the folder being organised) and a list of
// extension -> folder rules. It persists them and validates them. It
// creates NO files and NO folders.
//
// P0 fixes vs. the v1 audit (section 1.3):
//   * Template ids are validated against ^[A-Za-z0-9_-]+$ and are never
//     used as a file path, so an id can no longer traverse directories.
//   * Extension and folder values reject "/", "\", ".." and absolute
//     paths. Project/template names are sanitised (separators and
//     control characters become "_").
//   * There is no silent overwrite: addTemplate() refuses a duplicate
//     id, and updateTemplate() only replaces the template with the
//     same id. No file is ever written by this service.
//   * The v1 captureFromFolder() is REMOVED: it embedded .env / *.pem /
//     id_rsa / .git contents into template JSON and followed symlinks.
//     There is no capture API in v2.
//   * Persistence is QSettings JSON under the single key
//     "organizer/templates" (one QJsonDocument array). Values loaded
//     from QSettings are validated on load; invalid entries are skipped
//     with a warning instead of trusted.
//
// Where the file work lives: createFromTemplate / applyTemplate logic
// is in OrganizerService (previewFromTemplate() + applyTemplate()),
// NOT here — see OrganizerService.h. TemplateService answers "what
// templates exist and are they valid"; OrganizerService answers "what
// moves does this template produce, and are they safe to apply".
//
// API change vs. v1 (breaking, intentional): the v1 ProjectTemplate /
// allTemplates() / builtInTemplates() / customTemplates() /
// getTemplate() / createFromTemplate() (project scaffolding) /
// previewTemplate() / saveCustomTemplate() / deleteCustomTemplate() /
// captureFromFolder() API is removed. The v1 API wrote arbitrary files
// from unsanitised names/paths; it is replaced by the OrganizerTemplate
// API below. Callers that scaffolded projects must not use this
// service in v2.

#ifndef TEMPLATESERVICE_H
#define TEMPLATESERVICE_H

#include <QObject>
#include <QString>
#include <QVector>

/**
 * @brief One extension -> folder rule inside an organizer template.
 * `extension` is stored without a leading dot, lower-cased
 * (e.g. "jpg"). `folder` is a safe relative folder path under the
 * template's target folder (e.g. "Images", never "../x" or "/abs").
 */
struct OrganizerTemplate {
    struct Rule {
        QString extension; // e.g. "jpg" — no dot, no separators, no ".."
        QString folder;    // e.g. "Images" — safe relative path
        bool operator==(const Rule& other) const {
            return extension == other.extension && folder == other.folder;
        }
    };

    QString id;           // ^[A-Za-z0-9_-]+$ — never used as a file path
    QString name;         // Display name (sanitised on add/update)
    QString targetFolder; // Base folder under the organised source dir
    QVector<Rule> rules;
    bool operator==(const OrganizerTemplate& other) const {
        return id == other.id && name == other.name
            && targetFolder == other.targetFolder && rules == other.rules;
    }
};

/**
 * @brief Persists and validates organizer templates.
 *
 * Storage: QSettings, key "organizer/templates", value is one JSON
 * document (QJsonDocument array of template objects). No per-template
 * files are created, so template ids cannot escape into the filesystem.
 */
class TemplateService : public QObject {
    Q_OBJECT
public:
    explicit TemplateService(QObject* parent = nullptr);

    // All stored templates, in insertion order.
    QVector<OrganizerTemplate> templates() const { return m_templates; }

    // Template with this id, or a default-constructed template whose
    // id is empty when no such template exists.
    OrganizerTemplate templateById(const QString& id) const;
    bool hasTemplate(const QString& id) const { return !templateById(id).id.isEmpty(); }

    // Add a new template. Fails (returns false, emits error()) when the
    // template is invalid or an id already exists. Never overwrites.
    bool addTemplate(const OrganizerTemplate& tmpl);

    // Replace the stored template with the same id. Fails when the id
    // does not exist or the replacement is invalid. The id itself is
    // immutable: tmpl.id must match an existing template.
    bool updateTemplate(const OrganizerTemplate& tmpl);

    // Remove the template with this id. Returns false when absent.
    bool removeTemplate(const QString& id);

    // Copy of the template with a new unique id ("<id>-copy", then
    // "<id>-copy-2", ...) and name "<name> (copy)". Returns the new
    // template, or an empty-id template when the source id is unknown.
    OrganizerTemplate duplicateTemplate(const QString& id);

    // Last validation / persistence error, empty when the last call
    // succeeded.
    QString lastError() const { return m_lastError; }

    // Validation helpers (also used by OrganizerService and the UI).
    static bool isValidTemplateId(const QString& id);
    // Safe relative folder path: no absolute path, drive component,
    // ".." segment or empty segment. Nested "A/B" is allowed.
    static bool isSafeRelativeFolder(const QString& folder);
    // Extension without a leading dot: letters, digits, "+" and "-"
    // only, no separators, no "..". Empty is rejected.
    static bool isSafeExtension(const QString& extension);
    // Full template validation; `error` receives the first problem.
    static bool validateTemplate(const OrganizerTemplate& tmpl, QString* error = nullptr);
    // Sanitise a display/project name: trim, replace path separators,
    // control characters and "<>:\"/\\|?*" with "_", collapse repeats,
    // reject empty / "." / ".." (returns empty QString then).
    static QString sanitizeName(const QString& name);
    // Derive a valid template id from a display name (lower-cased,
    // separators become "-"); returns empty when nothing usable remains.
    static QString idFromName(const QString& name);

signals:
    void templatesChanged();
    void error(const QString& message);

private:
    void loadFromSettings();
    bool saveToSettings();

    QVector<OrganizerTemplate> m_templates;
    QString m_lastError;
};

#endif // TEMPLATESERVICE_H
