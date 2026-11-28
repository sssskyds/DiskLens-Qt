#ifndef BROWSERVIEW_H
#define BROWSERVIEW_H

#include "core/models/FileSystemNode.h"
#include <QWidget>
#include <QAbstractTableModel>
#include <QTableView>
#include <QListView>
#include <QLineEdit>
#include <QLabel>
#include <QStack>
#include <memory>

// Model choice (documented): FileTableModel lives in BrowserView.h/.cpp
// rather than a separate BrowserModel file, because it is only ever used
// by BrowserView's table and grid views, which share the same instance.
// Navigation choice (documented): folders are navigated via breadcrumb
// (owned by MainWindow) + double-click, not a separate QTreeView — the
// tree would duplicate the scan tree the treemap already shows, and the
// breadcrumb + double-click covers the same navigation with less state.
class FileTableModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { NameColumn = 0, SizeColumn, TypeColumn, ModifiedColumn, PathColumn,
                  ColumnCount };

    explicit FileTableModel(QObject* parent = nullptr);

    void setItems(const QVector<std::shared_ptr<FileSystemNode>>& items);
    void setFilter(const QString& text);
    std::shared_ptr<FileSystemNode> nodeAt(int row) const;
    std::shared_ptr<FileSystemNode> nodeAt(const QModelIndex& index) const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

private:
    QVector<std::shared_ptr<FileSystemNode>> m_allItems;      // unfiltered
    QVector<std::shared_ptr<FileSystemNode>> m_visibleItems;  // after filter
    QString m_filter;
    int m_sortColumn = NameColumn;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    void applyFilterAndSort();
    static QString formatBytes(qint64 bytes);
};

class BrowserView : public QWidget {
    Q_OBJECT
public:
    explicit BrowserView(QWidget* parent = nullptr);
    ~BrowserView() override = default;

    // Show the children of `folder` (nullptr = empty state).
    void setRoot(std::shared_ptr<FileSystemNode> root);
    void setCurrentFolder(std::shared_ptr<FileSystemNode> folder);
    std::shared_ptr<FileSystemNode> currentFolder() const { return m_currentFolder; }
    QString currentPath() const;
    void setViewMode(int mode); // 0 = List, 1 = Grid, 2 = Treemap (handled by MainWindow)
    void setFilter(const QString& text); // global search box feeds the in-folder filter
    void navigateToPath(const QString& path); // breadcrumb navigation by path
    void clear();

public slots:
    void goBack();
    void goForward();
    void goUp();
    bool canGoBack() const { return !m_backStack.isEmpty(); }
    bool canGoForward() const { return !m_forwardStack.isEmpty(); }

signals:
    void navigateRequested(const QString& path);
    void openFileRequested(const QString& path);
    void itemActionRequested(const QString& action, const QString& path);
    void selectionChanged(const QString& path);
    void currentPathChanged(const QString& path);
    void historyChanged();

private slots:
    void onDoubleClicked(const QModelIndex& index);
    void onCustomContextMenu(const QPoint& pos);
    void onSelectionChanged();
    void onSearchTextChanged(const QString& text);

private:
    void setupUI();
    void navigateTo(std::shared_ptr<FileSystemNode> folder, bool recordHistory);
    std::shared_ptr<FileSystemNode> findNodeByPath(const QString& path) const;
    void updateEmptyState();

    std::shared_ptr<FileSystemNode> m_root;
    std::shared_ptr<FileSystemNode> m_currentFolder;
    QStack<std::shared_ptr<FileSystemNode>> m_backStack;
    QStack<std::shared_ptr<FileSystemNode>> m_forwardStack;

    FileTableModel* m_model = nullptr;
    QTableView* m_tableView = nullptr;
    QListView* m_gridView = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
};

#endif // BROWSERVIEW_H
