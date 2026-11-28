// DiskLens-Qt v2 — ExportDialog implementation.
// Format is chosen by DATA (see ExportDialog.h); nothing opens automatically.
#include "ui/dialogs/ExportDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QFile>
#include <QFileInfo>
#include <QDesktopServices>
#include <QUrl>

ExportDialog::ExportDialog(std::shared_ptr<FileSystemNode> root, QWidget* parent)
    : QDialog(parent), m_root(root) {
    setWindowTitle("Export — DiskLens");
    setMinimumSize(500, 480);
    setupUI();

    connect(&m_exportService, &ExportService::progressUpdated, this, &ExportDialog::onProgress);
    connect(&m_exportService, &ExportService::exportFinished, this, &ExportDialog::onFinished);
}

void ExportDialog::setupUI() {
    QVBoxLayout* main = new QVBoxLayout(this);

    QLabel* title = new QLabel("Export Scan Results");
    title->setStyleSheet("font-size: 18px; font-weight: bold;");
    main->addWidget(title);

    // Format — items carry the Format value as data, never by index.
    QGroupBox* formatGroup = new QGroupBox("Export Format");
    QHBoxLayout* formatLayout = new QHBoxLayout(formatGroup);
    m_formatCombo = new QComboBox();
    m_formatCombo->addItem("Tree Diagram (.txt)",
        QVariant::fromValue(static_cast<int>(ExportOptions::TreeText)));
    m_formatCombo->addItem("Markdown (.md)",
        QVariant::fromValue(static_cast<int>(ExportOptions::Markdown)));
    m_formatCombo->addItem("CSV (.csv)",
        QVariant::fromValue(static_cast<int>(ExportOptions::CSV)));
    m_formatCombo->setCurrentIndex(2); // CSV default, selected by data below.
    formatLayout->addWidget(new QLabel("Format:"));
    formatLayout->addWidget(m_formatCombo, 1);
    main->addWidget(formatGroup);
    connect(m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ExportDialog::onFormatChanged);

    // Options — every checkbox is wired into buildOptions().
    QGroupBox* optGroup = new QGroupBox("Include Columns");
    QGridLayout* optGrid = new QGridLayout(optGroup);

    m_includeSize = new QCheckBox("File Size"); m_includeSize->setChecked(true);
    m_includeModified = new QCheckBox("Modified Date"); m_includeModified->setChecked(true);
    m_includeCreated = new QCheckBox("Created Date"); m_includeCreated->setChecked(true);
    m_includeCategory = new QCheckBox("Category"); m_includeCategory->setChecked(true);
    m_includeExtension = new QCheckBox("Extension"); m_includeExtension->setChecked(true);
    m_includeOwner = new QCheckBox("Owner (may be unavailable)");
    m_includeHidden = new QCheckBox("Include Hidden Files");

    optGrid->addWidget(m_includeSize, 0, 0);
    optGrid->addWidget(m_includeModified, 0, 1);
    optGrid->addWidget(m_includeCreated, 1, 0);
    optGrid->addWidget(m_includeCategory, 1, 1);
    optGrid->addWidget(m_includeExtension, 2, 0);
    optGrid->addWidget(m_includeOwner, 2, 1);
    optGrid->addWidget(m_includeHidden, 3, 0, 1, 2);

    QHBoxLayout* depthLayout = new QHBoxLayout();
    depthLayout->addWidget(new QLabel("Max Depth:"));
    m_depthSpin = new QSpinBox();
    m_depthSpin->setRange(1, 50); // Matches ExportService::clampMaxDepth().
    m_depthSpin->setValue(6);
    depthLayout->addWidget(m_depthSpin);
    depthLayout->addStretch();
    optGrid->addLayout(depthLayout, 4, 0, 1, 2);

    main->addWidget(optGroup);

    // Output path
    QHBoxLayout* pathLayout = new QHBoxLayout();
    pathLayout->addWidget(new QLabel("Save to:"));
    m_outputPathEdit = new QLineEdit();
    m_outputPathEdit->setPlaceholderText("Select output file...");
    QPushButton* browseBtn = new QPushButton("Browse...");
    pathLayout->addWidget(m_outputPathEdit, 1);
    pathLayout->addWidget(browseBtn);
    main->addLayout(pathLayout);
    connect(browseBtn, &QPushButton::clicked, this, &ExportDialog::onBrowseClicked);

    // Progress
    m_progress = new QProgressBar();
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);
    main->addWidget(m_progress);

    m_statusLabel = new QLabel("");
    m_statusLabel->setWordWrap(true);
    main->addWidget(m_statusLabel);

    // Buttons: Export, Cancel (during export), Open File (after success).
    QHBoxLayout* buttonRow = new QHBoxLayout();
    m_exportBtn = new QPushButton("Export");
    m_cancelBtn = new QPushButton("Cancel");
    m_cancelBtn->setEnabled(false);
    m_openFileBtn = new QPushButton("Open File");
    m_openFileBtn->setEnabled(false);
    m_openFileBtn->setToolTip("Open the exported file (your choice — nothing opens automatically).");
    buttonRow->addWidget(m_exportBtn);
    buttonRow->addWidget(m_cancelBtn);
    buttonRow->addWidget(m_openFileBtn);
    buttonRow->addStretch();
    main->addLayout(buttonRow);

    connect(m_exportBtn, &QPushButton::clicked, this, &ExportDialog::onExportClicked);
    connect(m_cancelBtn, &QPushButton::clicked, this, &ExportDialog::onCancelClicked);
    connect(m_openFileBtn, &QPushButton::clicked, this, &ExportDialog::onOpenFileClicked);
}

ExportOptions::Format ExportDialog::formatFromCombo() const {
    const int value = m_formatCombo->currentData().toInt();
    switch (value) {
        case static_cast<int>(ExportOptions::TreeText): return ExportOptions::TreeText;
        case static_cast<int>(ExportOptions::Markdown): return ExportOptions::Markdown;
        case static_cast<int>(ExportOptions::CSV):
        default: return ExportOptions::CSV;
    }
}

QString ExportDialog::defaultSuffixForFormat(ExportOptions::Format format) const {
    switch (format) {
        case ExportOptions::TreeText: return "txt";
        case ExportOptions::Markdown: return "md";
        case ExportOptions::CSV:      return "csv";
    }
    return "csv";
}

void ExportDialog::onFormatChanged() {
    // Keep a typed output path consistent with the chosen format.
    const QString path = m_outputPathEdit->text().trimmed();
    if (path.isEmpty()) return;
    QFileInfo info(path);
    const QString wanted = defaultSuffixForFormat(formatFromCombo());
    if (!info.suffix().isEmpty() && info.suffix().compare(wanted, Qt::CaseInsensitive) != 0) {
        m_outputPathEdit->setText(info.absolutePath() + "/" + info.completeBaseName() + "." + wanted);
    }
}

ExportOptions ExportDialog::buildOptions() const {
    ExportOptions opts;
    opts.format = formatFromCombo();
    opts.maxDepth = m_depthSpin->value();
    opts.includeHidden = m_includeHidden->isChecked();
    opts.includeSize = m_includeSize->isChecked();
    opts.includeCreatedDate = m_includeCreated->isChecked();
    opts.includeModifiedDate = m_includeModified->isChecked();
    opts.includeOwner = m_includeOwner->isChecked();
    opts.includeCategory = m_includeCategory->isChecked();
    opts.includeExtension = m_includeExtension->isChecked();
    return opts;
}

void ExportDialog::onBrowseClicked() {
    QString filter;
    switch (formatFromCombo()) {
        case ExportOptions::TreeText: filter = "Text files (*.txt)"; break;
        case ExportOptions::Markdown: filter = "Markdown files (*.md)"; break;
        case ExportOptions::CSV:      filter = "CSV files (*.csv)"; break;
    }
    filter += ";;All files (*)";

    QString path = QFileDialog::getSaveFileName(this, "Export File", "", filter);
    if (!path.isEmpty()) m_outputPathEdit->setText(path);
}

void ExportDialog::onExportClicked() {
    if (!m_root) {
        QMessageBox::warning(this, "No Data", "No scan data available. Scan a drive first.");
        return;
    }

    QString outputPath = m_outputPathEdit->text().trimmed();
    if (outputPath.isEmpty()) {
        onBrowseClicked();
        outputPath = m_outputPathEdit->text().trimmed();
        if (outputPath.isEmpty()) return;
    }

    // Append the format suffix when the user typed a bare name.
    QFileInfo info(outputPath);
    if (info.suffix().isEmpty()) {
        outputPath += "." + defaultSuffixForFormat(formatFromCombo());
        m_outputPathEdit->setText(outputPath);
    }

    // Overwrite prompt (v1 E5): a typed path bypassed the file dialog's
    // own prompt and could overwrite a scanned file itself.
    if (QFile::exists(outputPath)) {
        auto reply = QMessageBox::question(this, "File Exists",
            QString("The file already exists:\n%1\n\nOverwrite it?").arg(outputPath));
        if (reply != QMessageBox::Yes) return;
    }

    m_lastOutputPath = outputPath;
    m_openFileBtn->setEnabled(false);
    m_exportBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progress->setVisible(true);
    m_statusLabel->setText("Exporting...");

    m_exportService.startExport(m_root, outputPath, buildOptions());
}

void ExportDialog::onCancelClicked() {
    m_exportService.cancelExport();
    m_statusLabel->setText("Cancelling export...");
}

void ExportDialog::onOpenFileClicked() {
    if (m_lastOutputPath.isEmpty() || !QFile::exists(m_lastOutputPath)) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_lastOutputPath));
}

void ExportDialog::onProgress(int itemsWritten, const QString& currentItem) {
    m_statusLabel->setText(QString("Exported %1 items — %2").arg(itemsWritten).arg(currentItem));
}

void ExportDialog::onFinished(bool success, const QString& outputPath) {
    m_exportBtn->setEnabled(true);
    m_cancelBtn->setEnabled(false);
    m_progress->setVisible(false);

    if (success) {
        m_lastOutputPath = outputPath;
        m_statusLabel->setText("Export complete!");
        // No auto-open and no open-prompt: opening is the user's explicit
        // choice via the "Open File" button.
        m_openFileBtn->setEnabled(true);
    } else {
        m_statusLabel->setText("Export failed or cancelled.");
        QMessageBox::critical(this, "Export Failed",
            "The export did not complete. No partial file was kept — check permissions and try again.");
    }
}
