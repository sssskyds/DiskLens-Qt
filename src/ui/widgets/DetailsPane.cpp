#include "ui/widgets/DetailsPane.h"

#include <QVBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QLocale>
#include <algorithm>
#include <cmath>

DetailsPane::DetailsPane(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
    clear();
}

void DetailsPane::setupUI() {
    auto outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outerLayout->addWidget(scroll);

    auto content = new QWidget(scroll);
    content->setObjectName("detailsPaneContent"); // v2.3: dark QSS rule
    scroll->setWidget(content);
    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);

    auto title = new QLabel("Details", this);
    title->setProperty("class", "heading-2");
    layout->addWidget(title);

    m_nameLabel = new QLabel(this);
    m_nameLabel->setWordWrap(true);
    m_nameLabel->setProperty("class", "heading-2");
    layout->addWidget(m_nameLabel);

    auto form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight);
    m_pathLabel = new QLabel(this);
    m_pathLabel->setWordWrap(true);
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_sizeLabel = new QLabel(this);
    m_modifiedLabel = new QLabel(this);
    m_typeLabel = new QLabel(this);
    form->addRow("Path:", m_pathLabel);
    form->addRow("Size:", m_sizeLabel);
    form->addRow("Modified:", m_modifiedLabel);
    form->addRow("Type:", m_typeLabel);
    layout->addLayout(form);

    auto shareLabel = new QLabel("Share of parent folder", this);
    shareLabel->setProperty("class", "muted-text");
    layout->addWidget(shareLabel);
    m_shareBar = new QProgressBar(this);
    m_shareBar->setRange(0, 1000); // per-mille for finer granularity
    m_shareBar->setTextVisible(false);
    layout->addWidget(m_shareBar);
    m_shareLabel = new QLabel(this);
    m_shareLabel->setProperty("class", "muted-text");
    layout->addWidget(m_shareLabel);

    auto analysisBox = new QGroupBox("Analysis", this);
    auto analysisLayout = new QVBoxLayout(analysisBox);
    m_analysisLabel = new QLabel(this);
    m_analysisLabel->setWordWrap(true);
    m_analysisLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    analysisLayout->addWidget(m_analysisLabel);
    layout->addWidget(analysisBox);

    auto actionsBox = new QGroupBox("Actions", this);
    auto actionsLayout = new QVBoxLayout(actionsBox);
    m_openBtn = new QPushButton("Open", this);
    m_analyseBtn = new QPushButton("Analyse", this);
    m_duplicatesBtn = new QPushButton("Find Duplicates", this);
    m_organiseBtn = new QPushButton("Organise", this);
    m_renameBtn = new QPushButton("Rename", this);
    m_deleteBtn = new QPushButton("Delete", this);
    m_deleteBtn->setProperty("class", "danger-btn");
    for (QPushButton* btn : {m_openBtn, m_analyseBtn, m_duplicatesBtn,
                             m_organiseBtn, m_renameBtn, m_deleteBtn}) {
        btn->setProperty("class", "secondary-btn");
        actionsLayout->addWidget(btn);
    }
    m_deleteBtn->setProperty("class", "danger-btn");

    const auto emitAction = [this](const QString& action) {
        if (m_node && !m_node->getPath().isEmpty()) {
            emit actionRequested(action, m_node->getPath());
        }
    };
    connect(m_openBtn, &QPushButton::clicked, this, [emitAction] { emitAction("open"); });
    connect(m_analyseBtn, &QPushButton::clicked, this, [emitAction] { emitAction("analyse"); });
    connect(m_duplicatesBtn, &QPushButton::clicked, this, [emitAction] { emitAction("duplicates"); });
    connect(m_organiseBtn, &QPushButton::clicked, this, [emitAction] { emitAction("organise"); });
    connect(m_renameBtn, &QPushButton::clicked, this, [emitAction] { emitAction("rename"); });
    connect(m_deleteBtn, &QPushButton::clicked, this, [emitAction] { emitAction("delete"); });
    layout->addWidget(actionsBox);

    layout->addStretch();
}

void DetailsPane::setNode(std::shared_ptr<FileSystemNode> node) {
    m_node = node;
    if (!m_node) {
        clear();
        return;
    }
    const bool hasParent = m_node->getParent() != nullptr;
    for (QPushButton* btn : {m_openBtn, m_analyseBtn, m_duplicatesBtn,
                             m_organiseBtn, m_renameBtn, m_deleteBtn}) {
        btn->setEnabled(true);
    }
    // The scan root itself has no parent: renaming / deleting it is not offered.
    m_renameBtn->setEnabled(hasParent);
    m_deleteBtn->setEnabled(hasParent);

    m_nameLabel->setText(m_node->getName());
    m_pathLabel->setText(m_node->getPath());
    // v2.2: same partial-size convention as the Browser list — a
    // partially-scanned folder's size is a lower bound ("≥ X"), and a
    // pruned folder whose contents were never entered says so.
    if (m_node->isDirectory() && m_node->isPartiallyScanned()) {
        m_sizeLabel->setText(m_node->getSize() <= 0
                                 ? QStringLiteral("not scanned")
                                 : QStringLiteral("≥ %1").arg(formatBytes(m_node->getSize())));
    } else {
        m_sizeLabel->setText(formatBytes(m_node->getSize()));
    }
    const QDateTime modified = m_node->getLastModified();
    // Qt 6 removed Qt::DefaultLocaleShortDate; the documented replacement
    // is QLocale().toString(date, QLocale::ShortFormat).
    m_modifiedLabel->setText(modified.isValid()
                                 ? QLocale().toString(modified, QLocale::ShortFormat)
                                 : QStringLiteral("Unknown"));
    m_typeLabel->setText(m_node->isDirectory()
                             ? QStringLiteral("Folder")
                             : QStringLiteral("File (%1)").arg(
                                   m_node->getExtension().isEmpty()
                                       ? m_node->getCategory()
                                       : m_node->getExtension()));

    // Share of the parent folder (per-mille, guarded against zero/NaN).
    double share = 0.0;
    if (auto parent = m_node->getParent()) {
        const qint64 parentSize = parent->getSize();
        if (parentSize > 0) {
            share = static_cast<double>(m_node->getSize())
                    / static_cast<double>(parentSize);
        }
    } else {
        share = 1.0; // scan root is 100% of itself
    }
    if (!std::isfinite(share) || share < 0.0) {
        share = 0.0;
    }
    share = std::clamp(share, 0.0, 1.0);
    m_shareBar->setValue(static_cast<int>(share * 1000.0));
    m_shareLabel->setText(QStringLiteral("%1% of parent folder")
                              .arg(QString::number(share * 100.0, 'f', 1)));

    refreshAnalysis();
}

void DetailsPane::refreshAnalysis() {
    if (!m_node) {
        m_analysisLabel->setText("No item selected.");
        return;
    }
    if (!m_node->isDirectory()) {
        const QString category = m_node->getCategory();
        m_analysisLabel->setText(category.isEmpty()
            ? QStringLiteral("File of %1.").arg(formatBytes(m_node->getSize()))
            : QStringLiteral("Category: %1\nSize: %2")
                  .arg(category, formatBytes(m_node->getSize())));
        return;
    }

    // Largest direct children (top 5, size desc, name tie-break for stability).
    QVector<std::shared_ptr<FileSystemNode>> children = m_node->getChildren();
    std::sort(children.begin(), children.end(), [](const auto& a, const auto& b) {
        if (a->getSize() != b->getSize()) {
            return a->getSize() > b->getSize();
        }
        return a->getName() < b->getName();
    });

    QStringList lines;
    lines << QStringLiteral("Items: %1").arg(children.size());
    // QVector::size() is qsizetype in Qt 6; std::min(5, size) is ambiguous
    // (int vs qsizetype) on MSVC, so cast the literal.
    const int shown = static_cast<int>(std::min(children.size(), static_cast<qsizetype>(5)));
    if (shown > 0) {
        lines << "Largest children:";
        for (int i = 0; i < shown; ++i) {
            lines << QStringLiteral("  %1 — %2")
                         .arg(children[i]->getName(),
                              formatBytes(children[i]->getSize()));
        }
    }

    // Type breakdown over the whole subtree (iterative, no recursion).
    QHash<QString, qint64> byCategory;
    QVector<std::shared_ptr<FileSystemNode>> stack = m_node->getChildren();
    while (!stack.isEmpty()) {
        auto current = stack.takeLast();
        if (!current) {
            continue;
        }
        if (current->isDirectory()) {
            for (const auto& child : current->getChildren()) {
                stack.push_back(child);
            }
        } else {
            const QString cat = current->getCategory().isEmpty()
                                    ? QStringLiteral("Other")
                                    : current->getCategory();
            byCategory[cat] += current->getSize();
        }
    }
    if (!byCategory.isEmpty()) {
        QList<QString> cats = byCategory.keys();
        std::sort(cats.begin(), cats.end(), [&byCategory](const QString& a, const QString& b) {
            return byCategory[a] > byCategory[b];
        });
        lines << "By type:";
        for (const QString& cat : cats) {
            lines << QStringLiteral("  %1 — %2").arg(cat, formatBytes(byCategory[cat]));
        }
    }
    m_analysisLabel->setText(lines.join('\n'));
}

void DetailsPane::clear() {
    m_node.reset();
    m_nameLabel->setText("No item selected");
    m_pathLabel->setText("—");
    m_sizeLabel->setText("—");
    m_modifiedLabel->setText("—");
    m_typeLabel->setText("—");
    m_shareBar->setValue(0);
    m_shareLabel->setText("—");
    m_analysisLabel->setText("Select a file or folder to see details.");
    for (QPushButton* btn : {m_openBtn, m_analyseBtn, m_duplicatesBtn,
                             m_organiseBtn, m_renameBtn, m_deleteBtn}) {
        btn->setEnabled(false);
    }
}

QString DetailsPane::formatBytes(qint64 bytes) {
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
