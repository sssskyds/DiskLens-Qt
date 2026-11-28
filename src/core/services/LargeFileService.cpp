#include "core/services/LargeFileService.h"

#include <QtGlobal>
#include <algorithm>
#include <queue>
#include <vector>

LargeFileService::LargeFileService(QObject* parent)
    : QObject(parent)
{
}

QVector<FileInfoSummary> LargeFileService::findLargeFiles(std::shared_ptr<FileSystemNode> root, int limit) {
    QVector<FileInfoSummary> result;
    if (!root) {
        return result;
    }
    // Clamp the limit: 1..1000. A negative limit previously reached
    // QVector::resize() unchecked; it now yields one file instead.
    const int clampedLimit = qBound(1, limit, 1000);
    collectTopFiles(root, clampedLimit, result);
    return result;
}

void LargeFileService::collectTopFiles(std::shared_ptr<FileSystemNode> root, int limit,
                                       QVector<FileInfoSummary>& out) {
    // Bounded min-heap: the smallest of the current top-N sits on top, so
    // each new file is compared once and the heap never holds more than
    // `limit` entries. Total work is O(N log limit), memory O(limit).
    // Ordering for the heap is size ascending, then path descending, so
    // the evicted entry is always the smallest (and, on a size tie, the
    // lexicographically largest path) -- the final sort below then
    // decides ties deterministically by size, then path.
    struct HeapEntry {
        FileInfoSummary summary;
    };
    struct Greater {
        bool operator()(const HeapEntry& a, const HeapEntry& b) const {
            if (a.summary.size != b.summary.size) {
                return a.summary.size > b.summary.size;
            }
            return a.summary.path < b.summary.path;
        }
    };
    std::priority_queue<HeapEntry, std::vector<HeapEntry>, Greater> heap;

    // Iterative traversal with an explicit stack (no recursion).
    QVector<std::shared_ptr<FileSystemNode>> stack;
    stack.push_back(root);
    while (!stack.isEmpty()) {
        const std::shared_ptr<FileSystemNode> node = stack.takeLast();
        if (!node) {
            continue;
        }
        if (!node->isDirectory()) {
            FileInfoSummary summary;
            summary.name = node->getName();
            summary.path = node->getPath();
            summary.size = node->getSize();
            summary.lastModified = node->getLastModified();
            summary.category = node->getCategory();

            if (static_cast<int>(heap.size()) < limit) {
                heap.push(HeapEntry{summary});
            } else if (!heap.empty()) {
                const FileInfoSummary& smallest = heap.top().summary;
                if (summary.size > smallest.size ||
                    (summary.size == smallest.size && summary.path < smallest.path)) {
                    heap.pop();
                    heap.push(HeapEntry{summary});
                }
            }
        } else {
            for (const auto& child : node->getChildren()) {
                stack.push_back(child);
            }
        }
    }

    out.reserve(static_cast<int>(heap.size()));
    while (!heap.empty()) {
        out.push_back(heap.top().summary);
        heap.pop();
    }

    // Final order: size descending, path ascending as tie-break, via a
    // stable sort so equal-size files always appear in the same order.
    std::stable_sort(out.begin(), out.end(),
                     [](const FileInfoSummary& a, const FileInfoSummary& b) {
                         if (a.size != b.size) {
                             return a.size > b.size;
                         }
                         return a.path < b.path;
                     });
}
