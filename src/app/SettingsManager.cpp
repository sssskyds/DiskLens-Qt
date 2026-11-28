#include "app/SettingsManager.h"

#include <QDir>
#include <QMutexLocker>
#include <QtGlobal>

namespace {
// Clamp helper used on READ: a stored value outside the range (corrupt
// file, hand edit, older version) is returned clamped, never trusted.
int clampedRead(const QSettings& settings, const QString& key, int fallback, int low, int high) {
    return qBound(low, settings.value(key, fallback).toInt(), high);
}
} // namespace

SettingsManager& SettingsManager::instance() {
    static SettingsManager mgr;
    return mgr;
}

SettingsManager::SettingsManager(QObject* parent)
    : QObject(parent)
    , m_settings() // Default constructor: uses the application name set
                   // by main() via QCoreApplication::setOrganizationName()
                   // / setApplicationName(). Key names are unchanged from v1.
{
}

void SettingsManager::sync() {
    QMutexLocker locker(&m_mutex);
    m_settings.sync();
}

// --- Scan Settings ---
int SettingsManager::defaultScanDepth() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "scan/defaultDepth", DEFAULT_SCAN_DEPTH, 1, 50);
}
void SettingsManager::setDefaultScanDepth(int depth) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("scan/defaultDepth", qBound(1, depth, 50));
        m_settings.sync();
    }
    emit settingsChanged("scan/defaultDepth");
}

int SettingsManager::largeFileTopN() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "scan/largeFileTopN", DEFAULT_LARGE_FILE_TOP_N, 1, 1000);
}
void SettingsManager::setLargeFileTopN(int n) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("scan/largeFileTopN", qBound(1, n, 1000));
        m_settings.sync();
    }
    emit settingsChanged("scan/largeFileTopN");
}

bool SettingsManager::scanIncludeHidden() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("scan/includeHidden", false).toBool();
}
void SettingsManager::setScanIncludeHidden(bool include) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("scan/includeHidden", include);
        m_settings.sync();
    }
    emit settingsChanged("scan/includeHidden");
}

// --- UI Settings ---
int SettingsManager::sidebarWidth() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "ui/sidebarWidth", DEFAULT_SIDEBAR_WIDTH,
                       MIN_SIDEBAR_WIDTH, MAX_SIDEBAR_WIDTH);
}
void SettingsManager::setSidebarWidth(int width) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("ui/sidebarWidth",
                            qBound(MIN_SIDEBAR_WIDTH, width, MAX_SIDEBAR_WIDTH));
        m_settings.sync();
    }
    emit settingsChanged("ui/sidebarWidth");
}

QString SettingsManager::lastScanPath() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("ui/lastScanPath", "").toString();
}
void SettingsManager::setLastScanPath(const QString& path) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("ui/lastScanPath", QDir::cleanPath(path));
        m_settings.sync();
    }
    emit settingsChanged("ui/lastScanPath");
}

QStringList SettingsManager::recentPaths() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("ui/recentPaths").toStringList();
}
void SettingsManager::addRecentPath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty()) {
        return;
    }
    {
        QMutexLocker locker(&m_mutex);
        QStringList list = m_settings.value("ui/recentPaths").toStringList();
        list.removeAll(clean);
        list.prepend(clean);
        while (list.size() > MAX_RECENT_PATHS) {
            list.removeLast();
        }
        m_settings.setValue("ui/recentPaths", list);
        m_settings.sync();
    }
    emit settingsChanged("ui/recentPaths");
}
void SettingsManager::clearRecentPaths() {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("ui/recentPaths", QStringList());
        m_settings.sync();
    }
    emit settingsChanged("ui/recentPaths");
}

QStringList SettingsManager::favoritePaths() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("ui/favoritePaths").toStringList();
}
void SettingsManager::addFavoritePath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty()) {
        return;
    }
    {
        QMutexLocker locker(&m_mutex);
        QStringList list = m_settings.value("ui/favoritePaths").toStringList();
        if (!list.contains(clean)) {
            list.append(clean);
        }
        while (list.size() > MAX_LIST_PATHS) {
            list.removeFirst();
        }
        m_settings.setValue("ui/favoritePaths", list);
        m_settings.sync();
    }
    emit settingsChanged("ui/favoritePaths");
}
void SettingsManager::removeFavoritePath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    {
        QMutexLocker locker(&m_mutex);
        QStringList list = m_settings.value("ui/favoritePaths").toStringList();
        list.removeAll(clean);
        m_settings.setValue("ui/favoritePaths", list);
        m_settings.sync();
    }
    emit settingsChanged("ui/favoritePaths");
}

QStringList SettingsManager::ignoredPaths() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("scan/ignoredPaths").toStringList();
}
void SettingsManager::addIgnoredPath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty()) {
        return;
    }
    {
        QMutexLocker locker(&m_mutex);
        QStringList list = m_settings.value("scan/ignoredPaths").toStringList();
        if (!list.contains(clean)) {
            list.append(clean);
        }
        while (list.size() > MAX_LIST_PATHS) {
            list.removeFirst();
        }
        m_settings.setValue("scan/ignoredPaths", list);
        m_settings.sync();
    }
    emit settingsChanged("scan/ignoredPaths");
}
void SettingsManager::removeIgnoredPath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    {
        QMutexLocker locker(&m_mutex);
        QStringList list = m_settings.value("scan/ignoredPaths").toStringList();
        list.removeAll(clean);
        m_settings.setValue("scan/ignoredPaths", list);
        m_settings.sync();
    }
    emit settingsChanged("scan/ignoredPaths");
}

// --- Export Settings ---
int SettingsManager::exportMaxDepth() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "export/maxDepth", DEFAULT_EXPORT_DEPTH, 1, 50);
}
void SettingsManager::setExportMaxDepth(int depth) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("export/maxDepth", qBound(1, depth, 50));
        m_settings.sync();
    }
    emit settingsChanged("export/maxDepth");
}

bool SettingsManager::exportIncludeHidden() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("export/includeHidden", false).toBool();
}
void SettingsManager::setExportIncludeHidden(bool include) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("export/includeHidden", include);
        m_settings.sync();
    }
    emit settingsChanged("export/includeHidden");
}

// --- Network Drive Settings ---
int SettingsManager::networkScanDepth() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "network/scanDepth", DEFAULT_NETWORK_DEPTH, 1, 20);
}
void SettingsManager::setNetworkScanDepth(int depth) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("network/scanDepth", qBound(1, depth, 20));
        m_settings.sync();
    }
    emit settingsChanged("network/scanDepth");
}

int SettingsManager::networkConcurrency() const {
    QMutexLocker locker(&m_mutex);
    return clampedRead(m_settings, "network/concurrency", DEFAULT_NETWORK_CONCURRENCY, 1, 8);
}
void SettingsManager::setNetworkConcurrency(int c) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("network/concurrency", qBound(1, c, 8));
        m_settings.sync();
    }
    emit settingsChanged("network/concurrency");
}

// --- Window Geometry ---
QByteArray SettingsManager::windowGeometry() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("window/geometry").toByteArray();
}
void SettingsManager::setWindowGeometry(const QByteArray& geo) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("window/geometry", geo);
        m_settings.sync();
    }
    emit settingsChanged("window/geometry");
}

QByteArray SettingsManager::windowState() const {
    QMutexLocker locker(&m_mutex);
    return m_settings.value("window/state").toByteArray();
}
void SettingsManager::setWindowState(const QByteArray& state) {
    {
        QMutexLocker locker(&m_mutex);
        m_settings.setValue("window/state", state);
        m_settings.sync();
    }
    emit settingsChanged("window/state");
}
