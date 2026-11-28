#ifndef SETTINGSMANAGER_H
#define SETTINGSMANAGER_H

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariant>
#include <QMutex>

/**
 * @brief Centralized settings manager using QSettings for persistence.
 * Provides typed getters/setters for all application configuration.
 *
 * Clamping: every numeric getter clamps on READ as well as every setter
 * clamping on write, so a corrupt or hand-edited settings file can never
 * produce an out-of-range value (depth 1..50, top-N 1..1000, and so on).
 * Every setter calls sync() so a crash does not lose the change, and
 * emits settingsChanged(key) so listeners stay in sync.
 *
 * Storage: QSettings is constructed with the default constructor, so it
 * uses QCoreApplication::organizationName() / applicationName(). The
 * application entry point MUST set both (e.g. "DiskLens" / "DiskLens")
 * before first use; otherwise settings land under a fallback location.
 * Key names are unchanged from v1.
 *
 * Thread safety: all access is serialised by an internal mutex. The
 * singleton itself is a function-local static (thread-safe init).
 */
class SettingsManager : public QObject {
    Q_OBJECT
public:
    static SettingsManager& instance();

    // --- Scan Settings ---
    int defaultScanDepth() const;
    void setDefaultScanDepth(int depth);

    int largeFileTopN() const;
    void setLargeFileTopN(int n);

    bool scanIncludeHidden() const;
    void setScanIncludeHidden(bool include);

    // --- UI Settings ---
    int sidebarWidth() const;
    void setSidebarWidth(int width);

    QString lastScanPath() const;
    void setLastScanPath(const QString& path);

    QStringList recentPaths() const;
    void addRecentPath(const QString& path);
    void clearRecentPaths();

    QStringList favoritePaths() const;
    void addFavoritePath(const QString& path);
    void removeFavoritePath(const QString& path);

    QStringList ignoredPaths() const;
    void addIgnoredPath(const QString& path);
    void removeIgnoredPath(const QString& path);

    // --- Export Settings ---
    int exportMaxDepth() const;
    void setExportMaxDepth(int depth);

    bool exportIncludeHidden() const;
    void setExportIncludeHidden(bool include);

    // --- Network Drive Settings ---
    int networkScanDepth() const;
    void setNetworkScanDepth(int depth);

    int networkConcurrency() const;
    void setNetworkConcurrency(int c);

    // --- Window Geometry ---
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geo);

    QByteArray windowState() const;
    void setWindowState(const QByteArray& state);

    // Flushes pending writes to disk immediately.
    void sync();

signals:
    void settingsChanged(const QString& key);

private:
    explicit SettingsManager(QObject* parent = nullptr);
    ~SettingsManager() = default;
    Q_DISABLE_COPY(SettingsManager)

    mutable QMutex m_mutex;
    QSettings m_settings;

    static const int DEFAULT_SCAN_DEPTH = 4;
    static const int DEFAULT_LARGE_FILE_TOP_N = 100;
    static const int DEFAULT_EXPORT_DEPTH = 6;
    static const int DEFAULT_NETWORK_DEPTH = 3;
    static const int DEFAULT_NETWORK_CONCURRENCY = 2;
    static const int DEFAULT_SIDEBAR_WIDTH = 220;
    static const int MAX_RECENT_PATHS = 10;
    static const int MAX_LIST_PATHS = 100;
    static const int MIN_SIDEBAR_WIDTH = 100;
    static const int MAX_SIDEBAR_WIDTH = 600;
};

#endif // SETTINGSMANAGER_H
