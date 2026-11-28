// DiskLens-Qt v2 — DeleteDialog implementation.
// This dialog deletes nothing; see DeleteDialog.h for the wiring contract.
#include "ui/dialogs/DeleteDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDir>

DeleteDialog::DeleteDialog(const QString& filePath, QWidget* parent)
    : QDialog(parent), m_filePath(filePath) {
    QFileInfo info(filePath);
    const QString name = info.fileName().isEmpty() ? filePath : info.fileName();
    setWindowTitle(QString("Delete '%1'?").arg(name));
    setMinimumSize(480, 260);
    setModal(true);

    QVBoxLayout* main = new QVBoxLayout(this);

    QLabel* heading = new QLabel(QString("Delete '%1'?").arg(name));
    heading->setStyleSheet("font-size: 18px; font-weight: bold;");
    heading->setWordWrap(true);
    main->addWidget(heading);

    QLabel* pathLabel = new QLabel(info.absoluteFilePath());
    pathLabel->setWordWrap(true);
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    main->addWidget(pathLabel);

    QLabel* body = new QLabel(
        "Choose how to delete it:\n\n"
        "Move to Recycle Bin — the item can be restored later from the "
        "Recycle Bin. This is the safe choice.\n\n"
        "Delete Permanently — the item is removed immediately and cannot "
        "be restored.");
    body->setWordWrap(true);
    main->addWidget(body);

    QLabel* warning = new QLabel(
        "Skips the Recycle Bin — frees space immediately and cannot be undone.");
    warning->setWordWrap(true);
    warning->setStyleSheet("color: #f87171; font-weight: bold;");
    main->addWidget(warning);

    main->addStretch();

    QHBoxLayout* buttonRow = new QHBoxLayout();
    m_cancelBtn = new QPushButton("Cancel");
    m_cancelBtn->setDefault(true);
    m_trashBtn = new QPushButton("Move to Recycle Bin");
    m_permanentBtn = new QPushButton("Delete Permanently");
    // Distinct red danger style for the permanent action only.
    m_permanentBtn->setStyleSheet(
        "background-color: #dc2626; color: #ffffff; font-weight: bold;"
        "border: 1px solid #991b1b; padding: 8px 16px; border-radius: 6px;");
    m_trashBtn->setStyleSheet(
        "background-color: #2563eb; color: #ffffff; font-weight: bold;"
        "padding: 8px 16px; border-radius: 6px;");
    buttonRow->addWidget(m_cancelBtn);
    buttonRow->addStretch();
    buttonRow->addWidget(m_trashBtn);
    buttonRow->addWidget(m_permanentBtn);
    main->addLayout(buttonRow);

    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        chooseAction(DeleteAction::Cancelled);
    });
    connect(m_trashBtn, &QPushButton::clicked, this, [this]() {
        chooseAction(DeleteAction::MoveToTrash);
    });
    connect(m_permanentBtn, &QPushButton::clicked, this, [this]() {
        chooseAction(DeleteAction::PermanentDelete);
    });
}

void DeleteDialog::chooseAction(DeleteAction action) {
    m_result = action;
    if (action == DeleteAction::Cancelled) {
        reject();
    } else {
        accept();
    }
}

DeleteAction DeleteDialog::ask(QWidget* parent, const QString& filePath) {
    DeleteDialog dialog(filePath, parent);
    if (dialog.exec() == QDialog::Accepted)
        return dialog.result();
    return DeleteAction::Cancelled;
}

namespace {
// Batch dialog only — mirrors the per-view formatBytes helpers.
QString formatBatchBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes >= (qint64)1099511627776LL) return QString::number(bytes / 1099511627776.0, 'f', 2) + " TB";
    if (bytes >= 1073741824LL) return QString::number(bytes / 1073741824.0, 'f', 2) + " GB";
    if (bytes >= 1048576LL)    return QString::number(bytes / 1048576.0, 'f', 2) + " MB";
    if (bytes >= 1024LL)       return QString::number(bytes / 1024.0, 'f', 1) + " KB";
    return QString::number(bytes) + " B";
}
} // namespace

DeleteAction DeleteDialog::askBatch(QWidget* parent, const QStringList& paths,
                                    qint64 totalBytes, DeleteAction action) {
    if (paths.isEmpty() || action == DeleteAction::Cancelled) {
        return DeleteAction::Cancelled;
    }
    const bool permanent = (action == DeleteAction::PermanentDelete);
    QDialog dialog(parent);
    dialog.setWindowTitle(permanent
        ? QString("Delete %1 files permanently?").arg(paths.size())
        : QString("Move %1 files to the Recycle Bin?").arg(paths.size()));
    dialog.setMinimumSize(480, 260);
    dialog.setModal(true);

    auto* main = new QVBoxLayout(&dialog);
    auto* heading = new QLabel(dialog.windowTitle(), &dialog);
    heading->setStyleSheet("font-size: 18px; font-weight: bold;");
    heading->setWordWrap(true);
    main->addWidget(heading);

    auto* body = new QLabel(QString("%1 files, %2 total.")
                                .arg(paths.size()).arg(formatBatchBytes(totalBytes)), &dialog);
    body->setWordWrap(true);
    main->addWidget(body);

    // First few paths, so the user can see what the batch covers.
    auto* list = new QLabel(paths.mid(0, 5).join('\n'), &dialog);
    list->setWordWrap(true);
    list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    main->addWidget(list);
    if (paths.size() > 5) {
        main->addWidget(new QLabel(QString("...and %1 more.").arg(paths.size() - 5), &dialog));
    }
    if (permanent) {
        auto* warning = new QLabel(
            "Skips the Recycle Bin — frees space immediately and cannot be undone.", &dialog);
        warning->setWordWrap(true);
        warning->setStyleSheet("color: #f87171; font-weight: bold;");
        main->addWidget(warning);
    }
    main->addStretch();

    auto* buttonRow = new QHBoxLayout();
    auto* cancelBtn = new QPushButton("Cancel", &dialog);
    cancelBtn->setDefault(true);
    auto* confirmBtn = new QPushButton(
        permanent ? "Delete Permanently" : "Move to Recycle Bin", &dialog);
    if (permanent) {
        confirmBtn->setStyleSheet(
            "background-color: #dc2626; color: #ffffff; font-weight: bold;"
            "border: 1px solid #991b1b; padding: 8px 16px; border-radius: 6px;");
    } else {
        confirmBtn->setStyleSheet(
            "background-color: #2563eb; color: #ffffff; font-weight: bold;"
            "padding: 8px 16px; border-radius: 6px;");
    }
    buttonRow->addWidget(cancelBtn);
    buttonRow->addStretch();
    buttonRow->addWidget(confirmBtn);
    main->addLayout(buttonRow);

    DeleteAction result = DeleteAction::Cancelled;
    connect(cancelBtn, &QPushButton::clicked, &dialog, [&dialog] { dialog.reject(); });
    connect(confirmBtn, &QPushButton::clicked, &dialog, [&dialog, &result, action] {
        result = action;
        dialog.accept();
    });
    dialog.exec();
    return result;
}
