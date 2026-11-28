#ifndef FILETYPESERVICE_H
#define FILETYPESERVICE_H

#include "core/models/FileSystemNode.h"
#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVector>
#include <memory>

struct ExtensionStat {
    QString ext; // Normalised: lower-case, no leading dot ("jpg", "").
    qint64 size = 0;
    qint64 count = 0;
};

struct CategoryStat {
    QString categoryName;
    qint64 totalSize = 0;
    qint64 fileCount = 0;
    double percentage = 0.0;
    QString color;
    QVector<ExtensionStat> extensionDetails;
};

class FileTypeService : public QObject {
    Q_OBJECT
public:
    explicit FileTypeService(QObject* parent = nullptr);
    ~FileTypeService() = default;

    // Analyses the tree and returns one CategoryStat per non-empty
    // category, sorted by size descending (name as tie-break). Extensions
    // are normalised (lower-case, leading dot stripped) and any category
    // not in the known list is folded into "Other", so no file is dropped
    // and the grand total always equals the sum of the categories.
    QVector<CategoryStat> analyzeFileTypes(std::shared_ptr<FileSystemNode> root);

    // The known category names. Anything else folds into "Other".
    static const QStringList& knownCategories();

private:
    void aggregateNode(std::shared_ptr<FileSystemNode> node,
                       QHash<QString, qint64>& catSizes,
                       QHash<QString, qint64>& catCounts,
                       QHash<QString, QHash<QString, ExtensionStat>>& extDetails);
};

#endif // FILETYPESERVICE_H
