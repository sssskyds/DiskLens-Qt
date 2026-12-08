#pragma once

#include "core/DiskRepairEngine.h"
#include "core/Win32FastIO.h"

#include <QWidget>
#include <vector>

class QButtonGroup;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QVBoxLayout;

namespace disklens {

/**
 * Low-Level Windows Disk & Drive Repair Suite:
 * Exposes all 15 kernel/IOCTL/NTFS/GPT/NVMe/Windows-stack repair tools
 * that are missing from standard Windows Explorer and Settings GUIs.
 */
class DriveRepairView : public QWidget {
    Q_OBJECT

public:
    explicit DriveRepairView(QWidget* parent = nullptr);

    void setVolumes(const std::vector<VolumeSnapshot>& volumes);

signals:
    void statusMessage(const QString& message);

private slots:
    void onCategoryFilterChanged(int categoryId);
    void onExportElevationScript();

private:
    void rebuildCards();
    void executeOperation(const RepairOperation& op, bool dryRun);
    QString selectedDriveLetter() const;

    std::vector<RepairOperation> operations_;
    std::vector<VolumeSnapshot> volumes_;
    int activeCategoryFilter_ = -1; // -1 = All

    QComboBox* driveCombo_ = nullptr;
    QLabel* dirtyStatusLabel_ = nullptr;
    QButtonGroup* filterGroup_ = nullptr;
    QVBoxLayout* cardsLayout_ = nullptr;
    QPlainTextEdit* consoleLog_ = nullptr;
};

} // namespace disklens
