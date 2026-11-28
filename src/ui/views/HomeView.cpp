#include "ui/views/HomeView.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QMenu>
#include <QScrollArea>
#include <QGroupBox>
#include <QDateTime>
#include <algorithm>

namespace {
constexpr qint64 kLargeFileBytes = 100LL * 1024 * 1024; // 100 MB
constexpr int kRecentDays = 30;
constexpr int kOldDays = 365;
} // namespace

HomeView::HomeView(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
}

void HomeView::setupUI() {
    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outerLayout->addWidget(scroll);

    auto content = new QWidget(scroll);
    scroll->setWidget(content);
    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(16);

    auto title = new QLabel("Understand Your Drive", this);
    title->setProperty("class", "heading-1");
    layout->addWidget(title);

    m_summaryLabel = new QLabel("Scan a drive first", this);
    m_summaryLabel->setProperty("class", "muted-text");
    m_summaryLabel->setWordWrap(true);
    layout->addWidget(m_summaryLabel);

    // Top row: donut (by type) + age / health panels.
    auto topRow = new QHBoxLayout();
    topRow->setSpacing(16);

    auto typeBox = new QGroupBox("By Type", this);
    auto typeLayout = new QVBoxLayout(typeBox);
    m_donut = new DonutChartWidget(this);
    connect(m_donut, &DonutChartWidget::categoryHovered,
            this, &HomeView::onCategoryHovered);
    typeLayout->addWidget(m_donut);
    m_typeLabel = new QLabel("Scan a drive first", this);
    m_typeLabel->setProperty("class", "muted-text");
    m_typeLabel->setWordWrap(true);
    typeLayout->addWidget(m_typeLabel);
    topRow->addWidget(typeBox, 1);

    auto rightCol = new QVBoxLayout();
    auto ageBox = new QGroupBox("Age / Freshness", this);
    auto ageLayout = new QVBoxLayout(ageBox);
    m_ageLabel = new QLabel("Scan a drive first", this);
    m_ageLabel->setProperty("class", "muted-text");
    m_ageLabel->setWordWrap(true);
    ageLayout->addWidget(m_ageLabel);
    rightCol->addWidget(ageBox);

    auto healthBox = new QGroupBox("Health / Clutter", this);
    auto healthLayout = new QVBoxLayout(healthBox);
    m_healthLabel = new QLabel("Scan a drive first", this);
    m_healthLabel->setProperty("class", "muted-text");
    m_healthLabel->setWordWrap(true);
    healthLayout->addWidget(m_healthLabel);
    rightCol->addWidget(healthBox);
    rightCol->addStretch();
    topRow->addLayout(rightCol, 1);
    layout->addLayout(topRow);

    // Space Map treemap, embedded.
    auto mapBox = new QGroupBox("Space Map", this);
    auto mapLayout = new QVBoxLayout(mapBox);
    m_hoverLabel = new QLabel("Select a block to see its path.", this);
    m_hoverLabel->setProperty("class", "muted-text");
    mapLayout->addWidget(m_hoverLabel);
    m_treemap = new TreemapWidget(this);
    connect(m_treemap, &TreemapWidget::nodeClicked,
            this, &HomeView::onTreemapNodeClicked);
    connect(m_treemap, &TreemapWidget::nodeHovered, this,
            [this](std::shared_ptr<FileSystemNode> node) {
        m_hoverLabel->setText(node ? node->getPath()
                                  : QStringLiteral("Select a block to see its path."));
    });
    // v2.3: right-click menu on the embedded treemap — it had none.
    // (The donut gets no menu: no file or folder is ever under the
    // cursor there, only a category aggregate; hovering already shows
    // the category in the type label.)
    m_treemap->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_treemap, &TreemapWidget::customContextMenuRequested,
            this, &HomeView::onTreemapContextMenu);
    mapLayout->addWidget(m_treemap, 1);
    layout->addWidget(mapBox, 1);

    // Small link to Tools — the only tools affordance on this view.
    m_toolsLink = new QPushButton("Open Tools >", this);
    m_toolsLink->setFlat(true);
    m_toolsLink->setProperty("class", "secondary-btn");
    connect(m_toolsLink, &QPushButton::clicked, this, &HomeView::openToolsRequested);
    layout->addWidget(m_toolsLink, 0, Qt::AlignRight);
}

void HomeView::collectFiles(std::shared_ptr<FileSystemNode> root,
                            QVector<std::shared_ptr<FileSystemNode>>& files,
                            QVector<std::shared_ptr<FileSystemNode>>& folders) {
    if (!root) {
        return;
    }
    QVector<std::shared_ptr<FileSystemNode>> stack = {root};
    while (!stack.isEmpty()) {
        auto node = stack.takeLast();
        if (!node) {
            continue;
        }
        if (node->isDirectory()) {
            folders.push_back(node);
            for (const auto& child : node->getChildren()) {
                stack.push_back(child);
            }
        } else {
            files.push_back(node);
        }
    }
}

void HomeView::setScanResult(std::shared_ptr<FileSystemNode> root) {
    m_root = root;
    m_partialSkipped = 0;
    m_treemap->setRootNode(root);
    refreshStats();
}

void HomeView::setPartialScanNotice(qint64 skippedCount) {
    m_partialSkipped = (skippedCount < 0) ? 0 : skippedCount;
    refreshStats();
}

void HomeView::refreshStats() {
    if (!m_root) {
        m_summaryLabel->setText("Scan a drive first");
        m_typeLabel->setText("Scan a drive first");
        m_ageLabel->setText("Scan a drive first");
        m_healthLabel->setText("Scan a drive first");
        m_donut->clear();
        return;
    }

    const QVector<CategoryStat> categories = m_fileTypeService.analyzeFileTypes(m_root);
    m_donut->setData(categories);

    QVector<std::shared_ptr<FileSystemNode>> files;
    QVector<std::shared_ptr<FileSystemNode>> folders;
    collectFiles(m_root, files, folders);

    QString summary = QStringLiteral("%1 — %2 files in %3 folders, %4 total")
                            .arg(m_root->getPath())
                            .arg(files.size())
                            .arg(folders.size())
                            .arg(formatBytes(m_root->getSize()));
    if (m_partialSkipped > 0) {
        // Never present a partial total as the drive total.
        summary += QStringLiteral("\nPARTIAL SCAN: %1 entries were not fully "
                                  "scanned (scan depth limit / skipped entries) — "
                                  "totals above are lower bounds, not the full drive. "
                                  "Raise the scan depth and rescan for the complete picture.")
                       .arg(m_partialSkipped);
    }
    m_summaryLabel->setText(summary);

    // By-type breakdown (top 5 by size).
    QStringList typeLines;
    // QVector::size() is qsizetype in Qt 6; std::min(5, size) is ambiguous
    // (int vs qsizetype) on MSVC, so cast the literal.
    const int typeShown = static_cast<int>(std::min(categories.size(), static_cast<qsizetype>(5)));
    for (int i = 0; i < typeShown; ++i) {
        const auto& cat = categories[i];
        typeLines << QStringLiteral("%1: %2 (%3 files, %4%)")
                         .arg(cat.categoryName, formatBytes(cat.totalSize))
                         .arg(cat.fileCount)
                         .arg(QString::number(cat.percentage, 'f', 1));
    }
    m_typeLabel->setText(typeLines.isEmpty() ? QStringLiteral("No files found.")
                                             : typeLines.join('\n'));

    // Age / freshness buckets by last-modified date.
    const QDateTime now = QDateTime::currentDateTime();
    qint64 recent = 0, medium = 0, old = 0, unknown = 0;
    qint64 recentBytes = 0, oldBytes = 0;
    for (const auto& file : files) {
        const QDateTime modified = file->getLastModified();
        if (!modified.isValid()) {
            ++unknown;
            continue;
        }
        const qint64 days = modified.daysTo(now);
        if (days < 0) {
            ++unknown; // future-dated: clock skew, not a real bucket
        } else if (days <= kRecentDays) {
            ++recent;
            recentBytes += file->getSize();
        } else if (days <= kOldDays) {
            ++medium;
        } else {
            ++old;
            oldBytes += file->getSize();
        }
    }
    m_ageLabel->setText(QStringLiteral(
        "Last %1 days: %2 files (%3)\n"
        "%4–%5 days: %6 files\n"
        "Older than %7 days: %8 files (%9)\n"
        "Unknown date: %10 files")
        .arg(kRecentDays).arg(recent).arg(formatBytes(recentBytes))
        .arg(kRecentDays + 1).arg(kOldDays).arg(medium)
        .arg(kOldDays).arg(old).arg(formatBytes(oldBytes))
        .arg(unknown));

    // Health / clutter signals.
    qint64 largeCount = 0;
    qint64 largeBytes = 0;
    for (const auto& file : files) {
        if (file->getSize() >= kLargeFileBytes) {
            ++largeCount;
            largeBytes += file->getSize();
        }
    }
    // Duplicates estimate: files sharing the same (size, extension) pair
    // with more than one member. This is an estimate only — it is not a
    // hash-based duplicate result and must not be presented as one.
    QHash<QPair<qint64, QString>, qint64> sizeGroups;
    for (const auto& file : files) {
        sizeGroups[qMakePair(file->getSize(), file->getExtension())]++;
    }
    qint64 possibleDuplicateFiles = 0;
    for (auto count : sizeGroups) {
        if (count > 1) {
            possibleDuplicateFiles += count - 1;
        }
    }
    m_healthLabel->setText(QStringLiteral(
        "Large files (over %1): %2 (%3)\n"
        "Possible duplicates (same size + type, estimate): %4 files\n"
        "Files not modified in over a year: %5 (%6)")
        .arg(formatBytes(kLargeFileBytes)).arg(largeCount).arg(formatBytes(largeBytes))
        .arg(possibleDuplicateFiles)
        .arg(old).arg(formatBytes(oldBytes)));
}

void HomeView::onCategoryHovered(const QString& categoryName, qint64 size, double percentage) {
    m_typeLabel->setText(QStringLiteral("%1: %2 (%3%)")
                             .arg(categoryName, formatBytes(size))
                             .arg(QString::number(percentage, 'f', 1)));
}

void HomeView::onTreemapNodeClicked(std::shared_ptr<FileSystemNode> node) {
    if (!node) {
        return;
    }
    m_hoverLabel->setText(node->getPath());
    if (node->isDirectory()) {
        emit analyseFolderRequested(node->getPath());
    }
}

// v2.3 — right-click menu on the embedded treemap --------------------------
void HomeView::onTreemapContextMenu(const QPoint& pos) {
    // Hit-test from this event's own position; nodeAt() returns nullptr
    // for empty space and for synthetic "Other" cells, which get no menu.
    const auto node = m_treemap->nodeAt(pos);
    if (!node || node->getPath().isEmpty()) {
        return;
    }
    const QString path = node->getPath();
    m_hoverLabel->setText(path);
    QMenu menu(this);
    QAction* openAction = menu.addAction(node->isDirectory() ? "Open Folder" : "Open");
    QAction* analyseAction = menu.addAction("Analyse");
    QAction* duplicatesAction = menu.addAction("Find Duplicates");
    QAction* organiseAction = menu.addAction("Organise");
    QAction* renameAction = menu.addAction("Rename");
    menu.addSeparator();
    QAction* deleteAction = menu.addAction("Delete");
    QAction* chosen = menu.exec(m_treemap->mapToGlobal(pos));
    if (chosen == openAction) {
        if (node->isDirectory()) {
            emit navigateRequested(path);
        } else {
            emit openFileRequested(path);
        }
    } else if (chosen == analyseAction) {
        emit itemActionRequested("analyse", path);
    } else if (chosen == duplicatesAction) {
        emit itemActionRequested("duplicates", path);
    } else if (chosen == organiseAction) {
        emit itemActionRequested("organise", path);
    } else if (chosen == renameAction) {
        emit itemActionRequested("rename", path);
    } else if (chosen == deleteAction) {
        emit itemActionRequested("delete", path);
    }
}

void HomeView::clear() {
    m_root.reset();
    m_treemap->clear();
    m_donut->clear();
    refreshStats();
}

QString HomeView::formatBytes(qint64 bytes) {
    if (bytes < 0) {
        bytes = 0;
    }
    double size = static_cast<double>(bytes);
    const QStringList units = {"B", "KB", "MB", "GB", "TB", "PB"};
    int u = 0;
    while (size >= 1024.0 && u < units.size() - 1) {
        size /= 1024.0;
        ++u;
    }
    return QString::number(size, 'f', u > 0 ? 1 : 0) + " " + units[u];
}
