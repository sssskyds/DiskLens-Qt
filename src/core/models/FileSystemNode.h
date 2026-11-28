#ifndef FILESYSTEMNODE_H
#define FILESYSTEMNODE_H

#include <QString>
#include <QVector>
#include <QDateTime>
#include <memory>

// FileSystemNode: one node of the in-memory scan tree (DiskLens-Qt v2).
// A node is either a directory (children, size = sum of descendants) or a
// regular file (leaf, size = file size). Nodes are always owned through
// std::shared_ptr; addChild() uses shared_from_this(), so a node must
// already be owned by a shared_ptr before addChild() is called on it.
// Non-regular files (symlinks, FIFOs, sockets, devices) are never added
// to the tree by ScanService; see ScanService for the traversal rules.
class FileSystemNode : public std::enable_shared_from_this<FileSystemNode> {
public:
    FileSystemNode(const QString& name, const QString& path, bool isDir);
    ~FileSystemNode() = default;

    QString getName() const { return m_name; }
    QString getPath() const { return m_path; }
    bool isDirectory() const { return m_isDir; }

    qint64 getSize() const { return m_size; }
    void setSize(qint64 size) { m_size = (size < 0) ? 0 : size; }
    // True when this directory was NOT fully descended into during the
    // scan (depth limit reached), so getSize() is a LOWER BOUND, not the
    // real size — and 0 for a directory whose contents were never entered
    // at all. Ancestors of a pruned directory are partial too, since
    // their totals also miss the pruned subtree. Files are never partial.
    // Set only by ScanService; the UI shows partial sizes as "≥ X" (or
    // "not scanned" when the size is still 0) instead of a bare number.
    bool isPartiallyScanned() const { return m_partiallyScanned; }
    void setPartiallyScanned(bool partial) { m_partiallyScanned = partial; }
    // Adds size to this node and propagates it up the parent chain.
    // Iterative (no recursion) and saturates at the qint64 maximum
    // instead of overflowing on very large trees.
    void addSize(qint64 size);

    QDateTime getLastModified() const { return m_lastModified; }
    void setLastModified(const QDateTime& dt) { m_lastModified = dt; }

    QString getExtension() const { return m_extension; }
    void setExtension(const QString& ext) { m_extension = ext; }

    QString getCategory() const { return m_category; }
    void setCategory(const QString& cat) { m_category = cat; }

    std::shared_ptr<FileSystemNode> getParent() const { return m_parent.lock(); }
    void setParent(std::shared_ptr<FileSystemNode> parent) { m_parent = parent; }

    // Adds a child. Ignored when the child is null, is this node itself,
    // is already a child of this node, or already has a different parent.
    // (A child with a different parent must be detached by its owner first;
    // silently reparenting would corrupt the other subtree's sizes.)
    void addChild(std::shared_ptr<FileSystemNode> child);
    const QVector<std::shared_ptr<FileSystemNode>>& getChildren() const { return m_children; }

    // Depth of the node in the scan tree (root = 0). Iterative.
    int getDepth() const;

private:
    QString m_name;
    QString m_path;
    bool m_isDir;
    qint64 m_size = 0;
    bool m_partiallyScanned = false;
    QDateTime m_lastModified;
    QString m_extension;
    QString m_category;

    std::weak_ptr<FileSystemNode> m_parent;
    QVector<std::shared_ptr<FileSystemNode>> m_children;
};

#endif // FILESYSTEMNODE_H
