#include "FolderUsageModel.h"

#include <QColor>
#include <QDateTime>
#include <QFont>

namespace disklens {

FolderUsageModel::FolderUsageModel(QObject* parent)
    : QAbstractTableModel(parent) {}

void FolderUsageModel::setFolder(const std::shared_ptr<FSNode>& folder) {
    beginResetModel();
    folder_ = folder;
    rebuildRows();
    endResetModel();
}

void FolderUsageModel::setAnalyzeStorageMode(bool enabled) {
    if (analyzeStorageMode_ == enabled) return;
    beginResetModel();
    analyzeStorageMode_ = enabled;
    endResetModel();
}

void FolderUsageModel::setFilterText(const QString& filter) {
    if (filterText_ == filter) return;
    beginResetModel();
    filterText_ = filter;
    rebuildRows();
    endResetModel();
}

void FolderUsageModel::setSort(FolderSortColumn col, bool ascending) {
    beginResetModel();
    sortColumn_ = col;
    sortAscending_ = ascending;
    rebuildRows();
    endResetModel();
}

std::shared_ptr<FSNode> FolderUsageModel::nodeAt(int row) const {
    if (row < 0 || static_cast<size_t>(row) >= rows_.size()) return nullptr;
    return rows_[static_cast<size_t>(row)].node;
}

void FolderUsageModel::rebuildRows() {
    rows_ = computeFolderUsage(folder_, sortColumn_, sortAscending_, filterText_.toStdString());
}

int FolderUsageModel::logicalColumn(int visualCol) const {
    if (analyzeStorageMode_) return visualCol;
    // When Analyze Storage Mode is OFF, hide ColUsageBar (column 1)
    return visualCol >= ColUsageBar ? (visualCol + 1) : visualCol;
}

int FolderUsageModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(rows_.size());
}

int FolderUsageModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return analyzeStorageMode_ ? 6 : 5;
}

QVariant FolderUsageModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || static_cast<size_t>(index.row()) >= rows_.size()) {
        return {};
    }

    const auto& row = rows_[static_cast<size_t>(index.row())];
    const auto& node = row.node;
    const int col = logicalColumn(index.column());

    if (role == BarWidthPctRole) return row.barWidthPct;
    if (role == SharePctRole) return row.shareOfParentPct;
    if (role == IsDirectoryRole) return node->isDir;
    if (role == IsArtifactRole) return node->artifactKind != DevArtifactKind::None;
    if (role == NodePathRole) return QString::fromStdString(node->path);
    if (role == RawBytesRole) return static_cast<qulonglong>(row.bytes);
    if (role == BarColorRole) {
        if (node->artifactKind != DevArtifactKind::None) return QColor("#F59E0B");
        if (node->isDir) return QColor("#3B82F6");
        return QColor(QString::fromStdString(categoryHexColor(node->category)));
    }

    if (role == Qt::DisplayRole) {
        switch (col) {
            case ColName: {
                QString prefix = node->isDir ? QStringLiteral("[DIR] ") : QStringLiteral("      ");
                QString suffix;
                if (node->artifactKind != DevArtifactKind::None) suffix += QStringLiteral("  [ARTIFACT]");
                if (isWindowsLongPath(node->path)) suffix += QStringLiteral("  [>260]");
                if (node->isReparsePoint) suffix += QStringLiteral("  [LINK]");
                return prefix + QString::fromStdString(node->name) + suffix;
            }
            case ColUsageBar:
                return QString::number(row.shareOfParentPct, 'f', row.shareOfParentPct >= 10.0 ? 1 : 2) + "%";
            case ColSize:
                if (node->isDir && !analyzeStorageMode_ && row.bytes == 0) {
                    return QStringLiteral("--");
                }
                return QString::fromStdString(row.formattedSize.text);
            case ColItems:
                if (!node->isDir) return QStringLiteral("1 file");
                if (!analyzeStorageMode_ && node->fileCount == 0 && node->folderCount == 0) {
                    return QStringLiteral("--");
                }
                return QStringLiteral("%1f / %2d").arg(node->fileCount).arg(node->folderCount);
            case ColKind:
                if (node->isDir) return QStringLiteral("Folder");
                return node->extension.empty()
                    ? QStringLiteral("File")
                    : QString::fromStdString(node->extension).toUpper();
            case ColModified:
                if (node->modifiedEpochSec <= 0) return QStringLiteral("--");
                return QDateTime::fromSecsSinceEpoch(node->modifiedEpochSec).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        }
    }

    if (role == Qt::TextAlignmentRole) {
        if (col == ColSize || col == ColItems || col == ColModified) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if (role == Qt::FontRole) {
        if (col == ColSize || col == ColItems || col == ColModified || col == ColUsageBar) {
            QFont mono(QStringLiteral("Cascadia Mono"));
            mono.setStyleHint(QFont::Monospace);
            mono.setPointSize(9);
            if (col == ColSize && row.formattedSize.unit >= SizeUnit::GB) {
                mono.setBold(true);
            }
            return mono;
        }
        if (col == ColName && node->isDir) {
            QFont f;
            f.setBold(true);
            return f;
        }
    }

    if (role == Qt::ForegroundRole) {
        if (col == ColName) {
            if (node->artifactKind != DevArtifactKind::None) return QColor("#FCD34D");
            if (node->isDir) return QColor("#93C5FD");
            return QColor("#E5E7EB");
        }
        if (col == ColSize) {
            if (row.formattedSize.unit == SizeUnit::TB) return QColor("#F87171");
            if (row.formattedSize.unit == SizeUnit::GB) return QColor("#FBBF24");
            if (row.formattedSize.unit == SizeUnit::MB) return QColor("#60A5FA");
            return QColor("#9CA3AF");
        }
        if (col == ColKind || col == ColItems || col == ColModified) {
            return QColor("#8B95A5");
        }
    }

    if (role == Qt::ToolTipRole) {
        return QStringLiteral("%1\nSize: %2 (%3% of folder)")
            .arg(QString::fromStdString(node->path))
            .arg(QString::fromStdString(row.formattedSize.text))
            .arg(QString::number(row.shareOfParentPct, 'f', 1));
    }

    return {};
}

QVariant FolderUsageModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (logicalColumn(section)) {
        case ColName: return QStringLiteral("Name");
        case ColUsageBar: return QStringLiteral("Disk Usage");
        case ColSize: return QStringLiteral("Size");
        case ColItems: return QStringLiteral("Items");
        case ColKind: return QStringLiteral("Kind");
        case ColModified: return QStringLiteral("Modified");
    }
    return {};
}

void FolderUsageModel::sort(int column, Qt::SortOrder order) {
    const int logCol = logicalColumn(column);
    FolderSortColumn next = FolderSortColumn::Size;
    switch (logCol) {
        case ColName: next = FolderSortColumn::Name; break;
        case ColUsageBar:
        case ColSize:
        case ColItems: next = FolderSortColumn::Size; break;
        case ColKind: next = FolderSortColumn::Kind; break;
        case ColModified: next = FolderSortColumn::Modified; break;
    }
    setSort(next, order == Qt::AscendingOrder);
}

} // namespace disklens
