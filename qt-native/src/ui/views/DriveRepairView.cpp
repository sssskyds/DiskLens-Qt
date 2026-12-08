#include "DriveRepairView.h"

#include <QButtonGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QStringConverter>
#include <QTextStream>
#include <QVBoxLayout>

namespace disklens {

DriveRepairView::DriveRepairView(QWidget* parent)
    : QWidget(parent) {

    operations_ = DiskRepairEngine::allOperations();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    // ── Header Bar: Target Volume + Dirty Bit Status + Export PS1 ──
    auto* topBar = new QHBoxLayout();
    topBar->setSpacing(10);

    auto* titleLbl = new QLabel(QStringLiteral("Target Volume:"), this);
    titleLbl->setProperty("class", "MutedText");
    topBar->addWidget(titleLbl);

    driveCombo_ = new QComboBox(this);
    driveCombo_->setMinimumWidth(180);
    connect(driveCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx >= 0 && static_cast<size_t>(idx) < volumes_.size()) {
            const auto& v = volumes_[static_cast<size_t>(idx)];
            dirtyStatusLabel_->setText(v.dirtyBitSet
                ? QStringLiteral("NTFS Dirty Bit: SET (Repair Recommended)")
                : QStringLiteral("NTFS Dirty Bit: CLEAN"));
            dirtyStatusLabel_->setStyleSheet(v.dirtyBitSet
                ? "color: #F87171; font-weight: 600;"
                : "color: #34D399; font-weight: 600;");
        }
        rebuildCards();
    });
    topBar->addWidget(driveCombo_);

    dirtyStatusLabel_ = new QLabel(QStringLiteral("NTFS Dirty Bit: --"), this);
    topBar->addWidget(dirtyStatusLabel_);

    topBar->addStretch(1);

    auto* exportScriptBtn = new QPushButton(QStringLiteral("Export Elevated Repair Pack (.ps1)"), this);
    exportScriptBtn->setObjectName(QStringLiteral("PrimaryButton"));
    connect(exportScriptBtn, &QPushButton::clicked, this, &DriveRepairView::onExportElevationScript);
    topBar->addWidget(exportScriptBtn);

    root->addLayout(topBar);

    // ── Category Filter Buttons ──
    auto* filterBar = new QHBoxLayout();
    filterBar->setSpacing(6);
    filterGroup_ = new QButtonGroup(this);
    filterGroup_->setExclusive(true);

    auto addFilterBtn = [&](const QString& text, int id, bool checked) {
        auto* btn = new QPushButton(text, this);
        btn->setCheckable(true);
        btn->setChecked(checked);
        filterGroup_->addButton(btn, id);
        filterBar->addWidget(btn);
    };

    addFilterBtn(QStringLiteral("All Repair Tools (15)"), -1, true);
    addFilterBtn(QStringLiteral("NTFS & MFT (4)"), static_cast<int>(RepairCategory::NtfsMft), false);
    addFilterBtn(QStringLiteral("Partition & Boot (3)"), static_cast<int>(RepairCategory::PartitionBoot), false);
    addFilterBtn(QStringLiteral("NVMe & SMART (3)"), static_cast<int>(RepairCategory::PhysicalSmart), false);
    addFilterBtn(QStringLiteral("Windows Stack & Locks (5)"), static_cast<int>(RepairCategory::WindowsStack), false);
    filterBar->addStretch(1);
    root->addLayout(filterBar);

    connect(filterGroup_, &QButtonGroup::idClicked, this, &DriveRepairView::onCategoryFilterChanged);

    // ── Splitter: Scrollable Repair Cards + Live Execution Console ──
    auto* splitter = new QSplitter(Qt::Vertical, this);

    auto* scroll = new QScrollArea(splitter);
    scroll->setWidgetResizable(true);
    auto* cardsHost = new QWidget(scroll);
    cardsLayout_ = new QVBoxLayout(cardsHost);
    cardsLayout_->setContentsMargins(0, 0, 8, 0);
    cardsLayout_->setSpacing(10);
    scroll->setWidget(cardsHost);

    auto* consoleHost = new QFrame(splitter);
    consoleHost->setObjectName(QStringLiteral("PanelCard"));
    auto* consoleLayout = new QVBoxLayout(consoleHost);
    consoleLayout->setContentsMargins(10, 8, 10, 8);
    consoleLayout->setSpacing(6);

    auto* cHeader = new QHBoxLayout();
    auto* cTitle = new QLabel(QStringLiteral("EXECUTION & DIAGNOSTIC OUTPUT LOG"), consoleHost);
    cTitle->setObjectName(QStringLiteral("SectionHeading"));
    cHeader->addWidget(cTitle);
    cHeader->addStretch(1);
    auto* clearLogBtn = new QPushButton(QStringLiteral("Clear Log"), consoleHost);
    connect(clearLogBtn, &QPushButton::clicked, this, [this]() { consoleLog_->clear(); });
    cHeader->addWidget(clearLogBtn);
    consoleLayout->addLayout(cHeader);

    consoleLog_ = new QPlainTextEdit(consoleHost);
    consoleLog_->setObjectName(QStringLiteral("ConsoleLog"));
    consoleLog_->setReadOnly(true);
    consoleLog_->setPlaceholderText(QStringLiteral("Repair command previews, UAC elevation results, and IOCTL diagnostics appear here..."));
    consoleLayout->addWidget(consoleLog_, 1);

    splitter->addWidget(scroll);
    splitter->addWidget(consoleHost);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    root->addWidget(splitter, 1);

    rebuildCards();
}

void DriveRepairView::setVolumes(const std::vector<VolumeSnapshot>& volumes) {
    volumes_ = volumes;
    driveCombo_->blockSignals(true);
    driveCombo_->clear();
    for (const auto& v : volumes_) {
        QString text = QStringLiteral("%1 (%2 — %3)")
            .arg(QString::fromStdString(v.letter))
            .arg(QString::fromStdString(v.label))
            .arg(QString::fromStdString(v.fileSystem));
        driveCombo_->addItem(text, QString::fromStdString(v.letter));
    }
    driveCombo_->blockSignals(false);
    if (!volumes_.empty()) {
        driveCombo_->setCurrentIndex(0);
        const auto& v = volumes_[0];
        dirtyStatusLabel_->setText(v.dirtyBitSet
            ? QStringLiteral("NTFS Dirty Bit: SET (Repair Recommended)")
            : QStringLiteral("NTFS Dirty Bit: CLEAN"));
        dirtyStatusLabel_->setStyleSheet(v.dirtyBitSet
            ? "color: #F87171; font-weight: 600;"
            : "color: #34D399; font-weight: 600;");
    }
    rebuildCards();
}

QString DriveRepairView::selectedDriveLetter() const {
    QString val = driveCombo_->currentData().toString();
    return val.isEmpty() ? QStringLiteral("C:") : val;
}

void DriveRepairView::onCategoryFilterChanged(int categoryId) {
    activeCategoryFilter_ = categoryId;
    rebuildCards();
}

void DriveRepairView::rebuildCards() {
    while (QLayoutItem* item = cardsLayout_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    const std::string drive = selectedDriveLetter().toStdString();

    for (const auto& op : operations_) {
        if (activeCategoryFilter_ != -1 && static_cast<int>(op.category) != activeCategoryFilter_) {
            continue;
        }

        auto* card = new QFrame(this);
        card->setObjectName(QStringLiteral("RepairCard"));
        auto* cLayout = new QVBoxLayout(card);
        cLayout->setContentsMargins(14, 12, 14, 12);
        cLayout->setSpacing(6);

        // Top row: Title + Risk badge + Win32 API spec
        auto* hdr = new QHBoxLayout();
        auto* title = new QLabel(QString::fromStdString(op.title), card);
        title->setStyleSheet("font-size: 14px; font-weight: 600; color: #F9FAFB;");
        hdr->addWidget(title);

        hdr->addStretch(1);

        auto* risk = new QLabel(QString::fromStdString(op.riskLevel), card);
        if (op.riskLevel == "Read-Only" || op.riskLevel == "Non-Destructive") {
            risk->setProperty("class", "RiskReadOnly");
        } else if (op.riskLevel == "Offline Lock Required") {
            risk->setProperty("class", "RiskOffline");
        } else {
            risk->setProperty("class", "RiskCaution");
        }
        hdr->addWidget(risk);
        cLayout->addLayout(hdr);

        // Gap in Windows GUI callout
        auto* gap = new QLabel(QStringLiteral("Missing from Windows UI: %1")
            .arg(QString::fromStdString(op.whyNotInWindowsGui)), card);
        gap->setWordWrap(true);
        gap->setStyleSheet("color: #FCD34D; font-size: 12px;");
        cLayout->addWidget(gap);

        auto* desc = new QLabel(QString::fromStdString(op.description), card);
        desc->setWordWrap(true);
        desc->setProperty("class", "MutedText");
        cLayout->addWidget(desc);

        // Formatted native CLI / IOCTL line
        const QString formattedCmd = QString::fromStdString(
            DiskRepairEngine::formatCommand(op.cliCommandTemplate, drive));
        auto* cmdLabel = new QLabel(QStringLiteral("IOCTL/API: %1  |  CLI: %2")
            .arg(QString::fromStdString(op.win32ApiOrIoctl))
            .arg(formattedCmd), card);
        cmdLabel->setWordWrap(true);
        cmdLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        cmdLabel->setStyleSheet("font-family: 'Cascadia Mono', monospace; font-size: 11px; color: #93C5FD; background-color: #090D14; padding: 6px 8px; border-radius: 4px;");
        cLayout->addWidget(cmdLabel);

        // Action buttons
        auto* btnRow = new QHBoxLayout();
        auto* copyBtn = new QPushButton(QStringLiteral("Copy CLI"), card);
        connect(copyBtn, &QPushButton::clicked, this, [this, formattedCmd, op]() {
            if (auto* cb = QGuiApplication::clipboard()) cb->setText(formattedCmd);
            emit statusMessage(QStringLiteral("Copied command for '%1'").arg(QString::fromStdString(op.title)));
        });
        btnRow->addWidget(copyBtn);

        auto* dryRunBtn = new QPushButton(QStringLiteral("Preview Script"), card);
        connect(dryRunBtn, &QPushButton::clicked, this, [this, op]() {
            executeOperation(op, true);
        });
        btnRow->addWidget(dryRunBtn);

        auto* runBtn = new QPushButton(op.requiresAdmin
            ? QStringLiteral("Execute Elevated (UAC)")
            : QStringLiteral("Run Diagnostic"), card);
        runBtn->setObjectName(op.riskLevel == "Offline Lock Required"
            ? QStringLiteral("DangerButton")
            : QStringLiteral("PrimaryButton"));
        connect(runBtn, &QPushButton::clicked, this, [this, op]() {
            if (op.riskLevel == "Offline Lock Required" || op.riskLevel == "Online Spot-Fix") {
                auto reply = QMessageBox::warning(
                    this,
                    QStringLiteral("Confirm Low-Level Drive Repair"),
                    QStringLiteral("Run '%1' on volume %2?\n\nRisk Profile: %3\nAPI: %4")
                        .arg(QString::fromStdString(op.title))
                        .arg(selectedDriveLetter())
                        .arg(QString::fromStdString(op.riskLevel))
                        .arg(QString::fromStdString(op.win32ApiOrIoctl)),
                    QMessageBox::Yes | QMessageBox::Cancel,
                    QMessageBox::Cancel);
                if (reply != QMessageBox::Yes) return;
            }
            executeOperation(op, false);
        });
        btnRow->addWidget(runBtn);
        btnRow->addStretch(1);

        cLayout->addLayout(btnRow);
        cardsLayout_->addWidget(card);
    }

    cardsLayout_->addStretch(1);
}

void DriveRepairView::executeOperation(const RepairOperation& op, bool dryRun) {
    const QString drive = selectedDriveLetter();
    const RepairRunOutput out = DiskRepairEngine::runOperationElevated(op, drive.toStdString(), dryRun);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));

    consoleLog_->appendPlainText(QStringLiteral("[%1] %2 (%3) — %4")
        .arg(stamp)
        .arg(QString::fromStdString(op.title))
        .arg(drive)
        .arg(dryRun ? QStringLiteral("DRY RUN") : QStringLiteral("EXECUTED")));
    consoleLog_->appendPlainText(QString::fromStdString(out.outputLog));
    consoleLog_->appendPlainText(QStringLiteral("------------------------------------------------------------"));

    emit statusMessage(QStringLiteral("%1: %2 on %3")
        .arg(dryRun ? QStringLiteral("Previewed") : QStringLiteral("Launched"))
        .arg(QString::fromStdString(op.title))
        .arg(drive));
}

void DriveRepairView::onExportElevationScript() {
    const QString drive = selectedDriveLetter();
    QString savePath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export Elevated Windows Repair Pack"),
        QStringLiteral("DiskLens_Repair_%1.ps1").arg(drive.left(1)),
        QStringLiteral("PowerShell Script (*.ps1)"));
    if (savePath.isEmpty()) return;

    std::vector<RepairOperation> filtered;
    for (const auto& op : operations_) {
        if (activeCategoryFilter_ == -1 || static_cast<int>(op.category) == activeCategoryFilter_) {
            filtered.push_back(op);
        }
    }

    const std::string script = DiskRepairEngine::buildElevationScript(drive.toStdString(), filtered);
    QFile f(savePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Unable to write %1").arg(savePath));
        return;
    }
    QTextStream ts(&f);
    ts.setEncoding(QStringConverter::Utf8);
    ts << QString::fromStdString(script);
    f.close();

    emit statusMessage(QStringLiteral("Exported %1 repair operations to %2").arg(filtered.size()).arg(savePath));
}

} // namespace disklens
