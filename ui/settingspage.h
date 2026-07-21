#ifndef SETTINGSPAGE_H
#define SETTINGSPAGE_H

#include <QWidget>
#include <QSettings>
#include <QStringList>
#include "helper/common/eicommon.h"

namespace Ui { class SettingsPage; }

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent = nullptr);
    ~SettingsPage() override;

signals:
    void backRequested();
    void sendMeshFileSig(const QString& filename);
    void sendLineSpaceSig(const double& value);
    void sendMinHoleSizeSig(const double& value);
    void sendPointSpaceSig(const double& value);
    void sendGratingDirectionSig(const double& value);
    void sendToolToSurfaceOffsetSig(const double& value);
    void sendEdgeRemoveValueSig(const double& value);
    void sendEdgeLineRemoveValueSig(const double& value);
    void sendRotationSpeedSig(const double& value);
    void sendAlphaDegSig(const double& value);
    void sendPolishPowerSig(const double& value);
#if VERSION_2_6_2
    void sendGrindTcpSpeedSig(const double& value);
    void sendTravelTcpSpeedSig(const double& value);
#endif
    void sendJoint6LimitsSig(const double& minVal, const double& maxVal);
    void sendNoetherParamsSig(const NoetherParams& params);
    void sendDescartesParamsSig(const DescartesParams& params);
    void sendGetAllParam();

    // NoetherParams默认参数信号
    void sendJoinRasterStrategySig(const int& value);
    void sendMinSegmentSizeSig(const double& value);
    void sendSearchRadiusSig(const double& value);

    // DescartesParams默认参数信号
    void sendPlanningGroupSig(const QString& value);
    void sendPositionalToleranceSig(const double& value);
    void sendPositionalToleranceIncSig(const double& value);
    void sendRollOrientationToleranceSig(const double& value);
    void sendPitchOrientationToleranceSig(const double& value);
    void sendYawOrientationToleranceSig(const double& value);
    void sendOrientationToleranceIncSig(const double& value);
    void sendAvoidCollisionsSig(const bool& value);
    void sendJumpThresholdSig(const double& value);
    void sendEefStepSig(const double& value);

public:
    void sendAllParams();

public slots:
    void recvServiceResponseSlot(const QString& paramName, const bool& flag);
    void recvGetParamResponseSlot(const QString& paramName, const QString& value);
    void robotConnectStatus(const bool& flag);


private slots:
    void on_pushButton_back_clicked();

    void on_refreshBtn_clicked();
    void on_showDataBtn_clicked();
    void on_restartVisionBtn_clicked();

    void on_confirmChangeTcpBtn_clicked();
    void on_confirmChangeWSBtn_clicked();
    void on_confirmChangeMannageBtn_clicked();
    void on_btnManagePersonnel_clicked();

    void on_confirmCameraWarmupBtn_clicked();
    void on_confirmCameraCalibBtn_clicked();
    void on_confirmCameraPhotoBtn_clicked();
    void on_confirmDiscChangeDurationBtn_clicked();
    void on_confirmMaterialCartBtn_clicked();

    void on_selectFileBtn_clicked();
    void on_confirmFileBtn_clicked();

    void on_lineSpaceOKBtn_clicked();
    void on_pointSpaceOKBtn_clicked();
    void on_minHoleSizeOKBtn_clicked();
    void on_gratingDirectionOKBtn_clicked();
    void on_toolToSurfaceOffsetOKBtn_clicked();
    void on_edgeRemoveValueOKBtn_clicked();
    void on_edgeLineRemoveValueOKBtn_clicked();
    void on_rotationSpeedOKBtn_clicked();
    void on_alphaDegOKBtn_clicked();
    void on_polishPowerOKBtn_clicked();
#if VERSION_2_6_2
    void on_grindTcpSpeedOKBtn_clicked();
    void on_travelTcpSpeedOKBtn_clicked();
#endif
    void on_joint6LimitsOKBtn_clicked();
    void on_startGenerateSurfacePointsBtn_clicked();
    void on_startPlaneExecutBtn_clicked();
    void on_fileExportBtn_clicked();

private:
    Ui::SettingsPage* ui;
    void loadSettings();
    void initWidget();
    void sendParamsSequentially();

    // 用于异步发送参数的成员变量
    QTimer* paramSendTimer;
    int currentParamIndex;

};

#endif // SETTINGSPAGE_H


