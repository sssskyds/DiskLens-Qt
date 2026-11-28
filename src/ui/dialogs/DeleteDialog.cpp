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
