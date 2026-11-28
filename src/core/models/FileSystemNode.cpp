#include "core/models/FileSystemNode.h"

#include <limits>

FileSystemNode::FileSystemNode(const QString& name, const QString& path, bool isDir)
    : m_name(name), m_path(path), m_isDir(isDir)
{
    if (!m_isDir) {
        // Extension is the part from the last dot, lower-cased, including
        // the dot (".jpg"). Dotfiles (".gitignore", dot at index 0) and
        // names ending in a dot ("name.") have no extension.
        const int dotIndex = name.lastIndexOf('.');
        if (dotIndex > 0 && dotIndex < name.length() - 1) {
            m_extension = name.mid(dotIndex).toLower();
        } else {
            m_extension = QString();
        }
    }
}

void FileSystemNode::addChild(std::shared_ptr<FileSystemNode> child) {
    if (!child) {
        return;
    }
    if (child.get() == this) {
        return;
    }
    if (m_children.contains(child)) {
        return;
    }
    if (auto existingParent = child->getParent()) {
        if (existingParent.get() != this) {
            return;
        }
    }
    child->setParent(shared_from_this());
    m_children.push_back(child);
}

void FileSystemNode::addSize(qint64 size) {
    if (size <= 0) {
        return;
    }
    // Walk up the parent chain iteratively (no recursion: a deep tree
    // must not overflow the stack) and saturate instead of overflowing.
    FileSystemNode* node = this;
    while (node != nullptr) {
        const qint64 max = std::numeric_limits<qint64>::max();
        node->m_size = (node->m_size > max - size) ? max : node->m_size + size;
        node = node->getParent().get();
    }
}

int FileSystemNode::getDepth() const {
    int depth = 0;
    auto parent = getParent();
    while (parent) {
        ++depth;
        parent = parent->getParent();
    }
    return depth;
}
