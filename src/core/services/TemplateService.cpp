// DiskLens-Qt v2 — TemplateService implementation.
// See TemplateService.h for the storage contract and API change vs. v1.
#include "core/services/TemplateService.h"
#include <QSettings>
#include <QDir>
#include <QSet>
#include <QDebug>
#include <QtGlobal>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>

namespace {
constexpr const char* kSettingsKey = "organizer/templates";
constexpr int kMaxNameLength = 128;
constexpr int kMaxRules = 256;
constexpr int kMaxFolderLength = 256;
}

TemplateService::TemplateService(QObject* parent) : QObject(parent) {
    loadFromSettings();
}

OrganizerTemplate TemplateService::templateById(const QString& id) const {
    for (const auto& t : m_templates) {
        if (t.id == id) return t;
    }
    return {};
}

bool TemplateService::addTemplate(const OrganizerTemplate& tmpl) {
    m_lastError.clear();
    OrganizerTemplate clean = tmpl;
    clean.name = sanitizeName(tmpl.name);
    // NOTE: do NOT name this local "error" - it shadows the error() signal
    // and "emit error(...)" then fails with C2064 on MSVC.
    QString validationError;
    if (!validateTemplate(clean, &validationError)) {
        m_lastError = validationError;
        emit error(m_lastError);
        return false;
    }
    if (hasTemplate(clean.id)) {
        m_lastError = QString("A template with id \"%1\" already exists; refusing to overwrite.").arg(clean.id);
        emit error(m_lastError);
        return false;
    }
    m_templates.append(clean);
    if (!saveToSettings()) return false;
    emit templatesChanged();
    return true;
}

bool TemplateService::updateTemplate(const OrganizerTemplate& tmpl) {
    m_lastError.clear();
    OrganizerTemplate clean = tmpl;
    clean.name = sanitizeName(tmpl.name);
    // NOTE: do NOT name this local "error" - it shadows the error() signal
    // and "emit error(...)" then fails with C2064 on MSVC.
    QString validationError;
    if (!validateTemplate(clean, &validationError)) {
        m_lastError = validationError;
        emit error(m_lastError);
        return false;
    }
    for (int i = 0; i < m_templates.size(); i++) {
        if (m_templates[i].id == clean.id) {
            m_templates[i] = clean;
            if (!saveToSettings()) return false;
            emit templatesChanged();
            return true;
        }
    }
    m_lastError = QString("No template with id \"%1\" exists; update refused.").arg(clean.id);
    emit error(m_lastError);
    return false;
}

bool TemplateService::removeTemplate(const QString& id) {
    m_lastError.clear();
    if (!isValidTemplateId(id)) {
        m_lastError = QString("Invalid template id: \"%1\"").arg(id);
        emit error(m_lastError);
        return false;
    }
    for (int i = 0; i < m_templates.size(); i++) {
        if (m_templates[i].id == id) {
            m_templates.removeAt(i);
            if (!saveToSettings()) return false;
            emit templatesChanged();
            return true;
        }
    }
    m_lastError = QString("No template with id \"%1\" exists.").arg(id);
    emit error(m_lastError);
    return false;
}

OrganizerTemplate TemplateService::duplicateTemplate(const QString& id) {
    m_lastError.clear();
    const OrganizerTemplate source = templateById(id);
    if (source.id.isEmpty()) {
        m_lastError = QString("No template with id \"%1\" exists.").arg(id);
        emit error(m_lastError);
        return {};
    }
    OrganizerTemplate copy = source;
    copy.name = sanitizeName(source.name + " (copy)");
    QString baseId = source.id + "-copy";
    QString newId = baseId;
    for (int n = 2; hasTemplate(newId); n++)
        newId = QString("%1-%2").arg(baseId).arg(n);
    copy.id = newId;
    if (!addTemplate(copy)) return {};
    return copy;
}

// ─── Validation ──────────────────────────────────────────────────

bool TemplateService::isValidTemplateId(const QString& id) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]+$"));
    return !id.isEmpty() && id.length() <= 128 && re.match(id).hasMatch();
}

bool TemplateService::isSafeRelativeFolder(const QString& folder) {
    if (folder.isEmpty() || folder.length() > kMaxFolderLength) return false;
    if (folder.contains(QChar('\0'))) return false;
    if (QDir::isAbsolutePath(folder)) return false;
    if (folder.startsWith("\\\\")) return false;
    if (folder.length() >= 2 && folder[1] == QChar(':')) return false;
    const QString cleaned = QDir::cleanPath(folder);
    if (cleaned.isEmpty() || cleaned == "." || cleaned == "..") return false;
    if (cleaned.startsWith("../") || cleaned.endsWith("/..")) return false;
    for (const QString& segment : cleaned.split('/')) {
        if (segment.isEmpty() || segment == "." || segment == "..") return false;
    }
    return true;
}

bool TemplateService::isSafeExtension(const QString& extension) {
    if (extension.isEmpty() || extension.length() > 32) return false;
    // No leading dot, no separators, no "..". Letters, digits, "+" and
    // "-" cover real extensions (jpg, c++, tar, 7z) and nothing else.
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9+\\-]*$"));
    return re.match(extension).hasMatch();
}

bool TemplateService::validateTemplate(const OrganizerTemplate& tmpl, QString* error) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (!isValidTemplateId(tmpl.id))
        return fail(QString("Invalid template id \"%1\": use letters, digits, \"-\" and \"_\" only.").arg(tmpl.id));
    if (tmpl.name.trimmed().isEmpty())
        return fail("Template name must not be empty.");
    if (tmpl.name.length() > kMaxNameLength)
        return fail("Template name is too long (max 128 characters).");
    if (tmpl.name.trimmed() == "." || tmpl.name.trimmed() == "..")
        return fail("Template name must not be \".\" or \"..\".");
    // targetFolder is optional (empty = organise directly under the
    // source folder), but when set it must be a safe relative path.
    if (!tmpl.targetFolder.isEmpty() && !isSafeRelativeFolder(tmpl.targetFolder))
        return fail(QString("Target folder \"%1\" is not a safe relative folder.").arg(tmpl.targetFolder));
    if (tmpl.rules.isEmpty())
        return fail("Template must contain at least one extension -> folder rule.");
    if (tmpl.rules.size() > kMaxRules)
        return fail("Template has too many rules (max 256).");
    QSet<QString> seenExtensions;
    for (const auto& rule : tmpl.rules) {
        const QString ext = rule.extension.startsWith('.')
            ? rule.extension.mid(1) : rule.extension;
        if (!isSafeExtension(ext))
            return fail(QString("Invalid extension \"%1\": use an extension without a leading dot or separators.").arg(rule.extension));
        if (!isSafeRelativeFolder(rule.folder))
            return fail(QString("Invalid folder \"%1\" for extension \"%2\".").arg(rule.folder, rule.extension));
        const QString key = ext.toLower();
        if (seenExtensions.contains(key))
            return fail(QString("Duplicate rule for extension \"%1\".").arg(ext));
        seenExtensions.insert(key);
    }
    if (error) error->clear();
    return true;
}

QString TemplateService::sanitizeName(const QString& name) {
    QString clean = name.trimmed();
    for (int i = 0; i < clean.size(); i++) {
        const QChar c = clean[i];
        if (c < QChar(0x20) || c == '/' || c == '\\' || c == ':' || c == '*'
            || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
            clean[i] = '_';
    }
    // Collapse runs of "_" and spaces left by replacement.
    static const QRegularExpression runs(QStringLiteral("[_ ]{2,}"));
    clean.replace(runs, "_");
    clean = clean.trimmed();
    if (clean.isEmpty() || clean == "." || clean == "..") return QString();
    if (clean.length() > kMaxNameLength) clean = clean.left(kMaxNameLength).trimmed();
    return clean;
}

QString TemplateService::idFromName(const QString& name) {
    QString id = sanitizeName(name).toLower();
    id.replace('_', '-');
    static const QRegularExpression bad(QStringLiteral("[^a-z0-9\\-]"));
    id.remove(bad);
    static const QRegularExpression dashes(QStringLiteral("-{2,}"));
    id.replace(dashes, "-");
    id = id.trimmed();
    while (id.startsWith('-')) id.remove(0, 1);
    while (id.endsWith('-')) id.chop(1);
    return id;
}

// ─── Persistence (QSettings JSON, key "organizer/templates") ─────

void TemplateService::loadFromSettings() {
    m_templates.clear();
    QSettings settings;
    const QString json = settings.value(QString::fromLatin1(kSettingsKey)).toString();
    if (json.isEmpty()) return;
    // Bound the stored document: a template store has no business being
    // megabytes of JSON.
    if (json.size() > 1024 * 1024) {
        qWarning("TemplateService: stored templates exceed 1 MB; ignoring.");
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        qWarning("TemplateService: stored templates are not valid JSON; ignoring.");
        return;
    }
    for (const QJsonValue& value : doc.array()) {
        if (!value.isObject()) continue;
        const QJsonObject obj = value.toObject();
        OrganizerTemplate tmpl;
        tmpl.id = obj.value("id").toString();
        tmpl.name = obj.value("name").toString();
        tmpl.targetFolder = obj.value("targetFolder").toString();
        const QJsonArray rules = obj.value("rules").toArray();
        for (const QJsonValue& ruleValue : rules) {
            if (!ruleValue.isObject()) continue;
            const QJsonObject ruleObj = ruleValue.toObject();
            OrganizerTemplate::Rule rule;
            rule.extension = ruleObj.value("extension").toString();
            rule.folder = ruleObj.value("folder").toString();
            tmpl.rules.append(rule);
        }
        // Validate on load: stored data is untrusted input, not ground
        // truth. Invalid or duplicate entries are skipped, not trusted.
        QString error;
        if (!validateTemplate(tmpl, &error)) {
            qWarning("TemplateService: skipping invalid stored template \"%s\": %s",
                     qPrintable(tmpl.id), qPrintable(error));
            continue;
        }
        if (hasTemplate(tmpl.id)) {
            qWarning("TemplateService: skipping duplicate stored template id \"%s\".",
                     qPrintable(tmpl.id));
            continue;
        }
        // Normalise stored extensions (strip a leading dot, lower-case).
        for (auto& rule : tmpl.rules) {
            if (rule.extension.startsWith('.')) rule.extension.remove(0, 1);
            rule.extension = rule.extension.toLower();
        }
        m_templates.append(tmpl);
    }
}

bool TemplateService::saveToSettings() {
    QJsonArray array;
    for (const auto& tmpl : m_templates) {
        QJsonObject obj;
        obj["id"] = tmpl.id;
        obj["name"] = tmpl.name;
        obj["targetFolder"] = tmpl.targetFolder;
        QJsonArray rules;
        for (const auto& rule : tmpl.rules) {
            QJsonObject ruleObj;
            ruleObj["extension"] = rule.extension.toLower();
            ruleObj["folder"] = rule.folder;
            rules.append(ruleObj);
        }
        obj["rules"] = rules;
        array.append(obj);
    }
    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsKey),
                      QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact)));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        m_lastError = "Could not save templates to settings.";
        emit error(m_lastError);
        return false;
    }
    return true;
}
