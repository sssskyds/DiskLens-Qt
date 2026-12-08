#pragma once

#include "core/FileSystemNode.h"

#include <QAbstractTableModel>
#include <QString>
#include <memory>
#include <vector>

namespace disklens {

/**
 * Virtualized QAbstractTableModel powering the high-speed developer file table.
 * Replaces QTableWidget so tens of thousands of entries render at 60 FPS with minimal RAM.
 * Dynamically displays the Disk Usage Bar column whenever Analyze Storage Mode is enabled.
 */
class FolderUsageModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColName = 0,
        ColUsageBar = 1,
        ColSize = 2,
        ColItems = 3,
        ColKind = 4,
        ColModified = 5
    };

    enum CustomRole {
        BarWidthPctRole = Qt::UserRole + 1,
        SharePctRole = Qt::UserRole + 2,
        BarColorRole = Qt::UserRole + 3,
        IsDirectoryRole = Qt::UserRole + 4,
        IsArtifactRole = Qt::UserRole + 5,
        NodePathRole = Qt::UserRole + 6,
        RawBytesRole = Qt::UserRole + 7
    };

    explicit FolderUsageModel(QObject* parent = nullptr);

    void setFolder(const std::shared_ptr<FSNode>& folder);
    void setAnalyzeStorageMode(bool enabled);
    bool analyzeStorageMode() const { return analyzeStorageMode_; }

    void setFilterText(const QString& filter);
    void setSort(FolderSortColumn col, bool ascending);

    const std::vector<FolderUsageRow>& rows() const { return rows_; }
    std::shared_ptr<FSNode> nodeAt(int row) const;
    uint64_t totalFolderBytes() const { return folder_ ? folder_->size : 0; }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::DescendingOrder) override;

private:
    void rebuildRows();
    int logicalColumn(int visualCol) const;

    std::shared_ptr<FSNode> folder_;
    std::vector<FolderUsageRow> rows_;
    bool analyzeStorageMode_ = true;
    QString filterText_;
    FolderSortColumn sortColumn_ = FolderSortColumn::Size;
    bool sortAscending_ = false;
};

} // namespace disklens
