// DiskLens-Qt v2 — ExportDialog
//
// Changes vs. v1:
//   * Format is selected BY DATA, not by combo index: each item carries
//     the ExportOptions::Format value in Qt::UserRole, so reordering
//     the combo items cannot silently change the format (the v1
//     format-by-index bug, audit H19 / E-section).
//   * includeHidden / includeSize / includeCategory / includeExtension
//     checkboxes are wired into ExportOptions and honoured by
//     ExportService in every format (v1 ignored them in CSV and
//     partly in Markdown).
//   * Overwrite prompt: if the output file already exists the user is
//     asked before the export starts; answering No aborts.
//   * Cancel is a real button wired to ExportService::cancelExport();
//     the export is cancellable while it runs (v1 had no Cancel).
//   * No auto-open: on success the dialog does NOT open the file and
//     does not ask to open it. An "Open File" button is enabled after
//     a successful export, so opening is an explicit user choice.

#ifndef EXPORTDIALOG_H
#define EXPORTDIALOG_H

#include "core/services/ExportService.h"
#include "core/models/FileSystemNode.h"
#include <QDialog>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QLabel>
#include <memory>

class ExportDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExportDialog(std::shared_ptr<FileSystemNode> root, QWidget* parent = nullptr);

private slots:
    void onBrowseClicked();
    void onExportClicked();
    void onCancelClicked();
    void onOpenFileClicked();
    void onFormatChanged();
    void onProgress(int itemsWritten, const QString& currentItem);
    void onFinished(bool success, const QString& outputPath);

private:
    void setupUI();
    ExportOptions::Format formatFromCombo() const;
    QString defaultSuffixForFormat(ExportOptions::Format format) const;
    ExportOptions buildOptions() const;

    std::shared_ptr<FileSystemNode> m_root;
    ExportService m_exportService;

    QComboBox*    m_formatCombo = nullptr;
    QSpinBox*     m_depthSpin = nullptr;
    QCheckBox*    m_includeHidden = nullptr;
    QCheckBox*    m_includeSize = nullptr;
    QCheckBox*    m_includeCreated = nullptr;
    QCheckBox*    m_includeModified = nullptr;
    QCheckBox*    m_includeOwner = nullptr;
    QCheckBox*    m_includeCategory = nullptr;
    QCheckBox*    m_includeExtension = nullptr;
    QLineEdit*    m_outputPathEdit = nullptr;
    QPushButton*  m_exportBtn = nullptr;
    QPushButton*  m_cancelBtn = nullptr;
    QPushButton*  m_openFileBtn = nullptr;
    QProgressBar* m_progress = nullptr;
    QLabel*       m_statusLabel = nullptr;
    QString m_lastOutputPath;
};

#endif // EXPORTDIALOG_H
