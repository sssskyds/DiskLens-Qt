#include "core/services/FileTypeService.h"

#include <algorithm>

FileTypeService::FileTypeService(QObject* parent)
    : QObject(parent)
{
}

const QStringList& FileTypeService::knownCategories() {
    static const QStringList categories = {
        "Images", "Videos", "Audio", "Documents", "Code",
        "Archives", "Executables", "Fonts", "Data", "Other"
    };
    return categories;
}

QVector<CategoryStat> FileTypeService::analyzeFileTypes(std::shared_ptr<FileSystemNode> root) {
    QVector<CategoryStat> stats;
    if (!root) {
        return stats;
    }

    QHash<QString, qint64> catSizes;
    QHash<QString, qint64> catCounts;
    QHash<QString, QHash<QString, ExtensionStat>> extDetails;

    aggregateNode(root, catSizes, catCounts, extDetails);

    // Grand total is the SUM of the categories, not root->getSize().
    // The root size is a cached roll-up that can disagree with the
    // categories (e.g. after a partial scan); summing the categories
    // keeps the percentages consistent so they always total 100%.
    qint64 grandTotalSize = 0;
    for (auto it = catSizes.begin(); it != catSizes.end(); ++it) {
        grandTotalSize += it.value();
    }

    static const QHash<QString, QString> catColors = {
        {"Images", "#00d4ff"},
        {"Videos", "#8b5cf6"},
        {"Audio", "#ec4899"},
        {"Documents", "#eab308"},
        {"Code", "#10b981"},
        {"Archives", "#f97316"},
        {"Executables", "#ef4444"},
        {"Fonts", "#14b8a6"},
        {"Data", "#3b82f6"},
        {"Other", "#64748b"}
    };

    for (const QString& cat : knownCategories()) {
        const qint64 size = catSizes.value(cat, 0);
        const qint64 count = catCounts.value(cat, 0);
        if (count == 0) {
            continue; // Skip empty categories.
        }

        CategoryStat catStat;
        catStat.categoryName = cat;
        catStat.totalSize = size;
        catStat.fileCount = count;
        catStat.color = catColors.value(cat, "#64748b");
        catStat.percentage = (grandTotalSize > 0)
            ? (static_cast<double>(size) / grandTotalSize) * 100.0
            : 0.0;

        const auto extHash = extDetails.value(cat);
        for (const auto& val : extHash) {
            catStat.extensionDetails.push_back(val);
        }

        std::stable_sort(catStat.extensionDetails.begin(),
                         catStat.extensionDetails.end(),
                         [](const ExtensionStat& a, const ExtensionStat& b) {
                             if (a.size != b.size) {
                                 return a.size > b.size;
                             }
                             return a.ext < b.ext;
                         });

        stats.push_back(catStat);
    }

    std::stable_sort(stats.begin(), stats.end(),
                     [](const CategoryStat& a, const CategoryStat& b) {
                         if (a.totalSize != b.totalSize) {
                             return a.totalSize > b.totalSize;
                         }
                         return a.categoryName < b.categoryName;
                     });

    return stats;
}

void FileTypeService::aggregateNode(std::shared_ptr<FileSystemNode> node,
                                    QHash<QString, qint64>& catSizes,
                                    QHash<QString, qint64>& catCounts,
                                    QHash<QString, QHash<QString, ExtensionStat>>& extDetails) {
    if (!node) {
        return;
    }

    if (!node->isDirectory()) {
        // Unknown or empty categories fold into "Other" so no file is
        // dropped from the totals.
        QString cat = node->getCategory();
        if (cat.isEmpty() || !knownCategories().contains(cat)) {
            cat = "Other";
        }
        const qint64 size = node->getSize();

        // Normalise the extension: lower-case, leading dot stripped, so
        // ".JPG", "jpg" and ".jpg" all land in one row. Extensionless
        // files are reported under "no extension".
        QString ext = node->getExtension().toLower();
        if (ext.startsWith('.')) {
            ext = ext.mid(1);
        }
        if (ext.isEmpty()) {
            ext = "no extension";
        }

        catSizes[cat] += size;
        catCounts[cat]++;

        auto& catExts = extDetails[cat];
        if (!catExts.contains(ext)) {
            ExtensionStat est;
            est.ext = ext;
            est.size = 0;
            est.count = 0;
            catExts[ext] = est;
        }
        catExts[ext].size += size;
        catExts[ext].count++;
        return;
    }

    for (const auto& child : node->getChildren()) {
        aggregateNode(child, catSizes, catCounts, extDetails);
    }
}
