#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "dashboardpage.h"
#include "historypage.h"
#include "settingspage.h"
#include <QPushButton>
#include <QLabel>
#include <QMessageBox>
#include <QGuiApplication>
#include <QScreen>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QStandardPaths>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QDate>
#include <QCoreApplication>
#include <QProcess>
#include <QStyle>

#include "helper/config/eijsonfile.h"
#include "helper/log/logger.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      ui(new Ui::MainWindow),
      powerStatus(POWER_OFF)
{
    ui->setupUi(this);

    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);


    // Initialize threads
    tcpThread = new QThread(this);
    eitcp.moveToThread(tcpThread);
    connect(tcpThread, &QThread::started, &eitcp, &EiTCPSocket::start);
    tcpThread->start();

    wsThread = new QThread(this);
    eiwb.moveToThread(wsThread);
    connect(wsThread, &QThread::started, &eiwb, &EiWebSocket::start);
    wsThread->start();

    // Create pages with their own .ui
    dashboard = new DashboardPage(this);
    history = new HistoryPage(this);
    settings = new SettingsPage(this);

    ui->stackedMain->insertWidget(0, dashboard);
    ui->stackedMain->insertWidget(1, history);
    ui->stackedMain->insertWidget(2, settings);
    ui->stackedMain->setCurrentIndex(0);

    // Setup toggle log action
    toggleLogAction = new QAction("Toggle Log", this);
    toggleLogAction->setShortcut(QKeySequence("Ctrl+L"));
    addAction(toggleLogAction);
    connect(toggleLogAction, &QAction::triggered, this, [this]() {
        if (ui->stackedMain->currentWidget() == dashboard) {
            dashboard->toggleLogVisibility();
        }
    });

    connectSignals();

    initWidget();

    // 初始化时将所有通信状态设置为"未连接"
    updateCommunicationStatus();
    // 初始化按钮状态
    updateDashboardButtons();

}

MainWindow::~MainWindow()
{
    tcpThread->quit();
    tcpThread->wait();
    wsThread->quit();
    wsThread->wait();
    delete ui;
}

void MainWindow::connectCom(){
    on_btnPower_clicked();
}

void MainWindow::initWidget()
{
    ui->PersonalInfoBtn->setIcon(QIcon(":/icon/icons/personal.png"));
    ui->PersonalInfoBtn->setIconSize(QSize(56,56));

    ui->logBtn->setIcon(QIcon(":/icon/icons/log.png"));
    ui->logBtn->setIconSize(QSize(56,56));

    ui->settingBtn->setIcon(QIcon(":/icon/icons/setting.png"));
    ui->settingBtn->setIconSize(QSize(56,56));

    ui->historyBtn->setIcon(QIcon(":/icon/icons/history.png"));
    ui->historyBtn->setIconSize(QSize(56,56));

    ui->calibrationBtn->setIcon(QIcon(":/icon/icons/calibration.png"));
    ui->calibrationBtn->setIconSize(QSize(56,56));

}

void MainWindow::resetButtons()
{
    if (!ui || !ui->calibrationBtn) {
        return;
    }

    // 恢复标定按钮：停止动画，清除特效
    // 先停止动画
    if (calibrationBtnAnimation) {
        calibrationBtnAnimation->stop();
    }
    // 移除按钮的图形效果
    if (calibrationBtnEffect) {
        ui->calibrationBtn->setGraphicsEffect(nullptr);
        calibrationBtnEffect = nullptr;
    }
    // 清除警告属性，恢复正常样式
    ui->calibrationBtn->setProperty("warning", false);
    ui->calibrationBtn->style()->unpolish(ui->calibrationBtn);
    ui->calibrationBtn->style()->polish(ui->calibrationBtn);
}

void MainWindow::connectSignals() {
    connect(&login, &LoginInterface::sendLoginInfoSig, this, &MainWindow::recvLoginInfoSlot);

    // History back
    connect(history, &HistoryPage::backRequested, this, [this]{ ui->stackedMain->setCurrentIndex(0); });

    //settings back
    connect(settings, &SettingsPage::backRequested, this, [this]{ui->stackedMain->setCurrentIndex(0);});

    connect(this, &MainWindow::connectToTcpSig, &eitcp, &EiTCPSocket::tcpConnectSlot);
    connect(this, &MainWindow::connectToWebsocketSig, &eiwb, &EiWebSocket::connectToWebsocketSlot);

    // 连接TCP和WebSocket的连接/断开信号来更新通信状态
    connect(&eitcp, &EiTCPSocket::connected, this, [this]() {
        tcpCommunicationStatus = true;
        // 相机状态在视觉端建立后等待上报，默认为ok
        cameraCommStatus = DeviceCommStatus::OK;
        updateCommunicationStatus();
        updateDashboardButtons();
    });
    connect(&eitcp, &EiTCPSocket::disconnected, this, [this]() {
        tcpCommunicationStatus = false;
        // 断开视觉时，相机跟随置为未知
//        cameraCommStatus = DeviceCommStatus::UNKNOWN;
        updateCommunicationStatus();
        updateDashboardButtons();


    });

    connect(&eiwb, &EiWebSocket::connected, this, [this]() {
        robotCommunicationStatus = true;
        // Start/reset topic watchdogs on connect
        if (!grinderTopicTimer) {
            grinderTopicTimer = new QTimer(this);
            grinderTopicTimer->setSingleShot(true);
            connect(grinderTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    grinderCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                    dashboard->SetGrinderStatus(grinderCommStatus);
                }
            });
        }
        if (!forceTopicTimer) {
            forceTopicTimer = new QTimer(this);
            forceTopicTimer->setSingleShot(true);
            connect(forceTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    forceControlCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                    dashboard->SetForceControlStatus(forceControlCommStatus);
                }
            });
        }
        if (!cameraStandTopicTimer) {
            cameraStandTopicTimer = new QTimer(this);
            cameraStandTopicTimer->setSingleShot(true);
            connect(cameraStandTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    cameraStandCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                    dashboard->SetCameraStandStatus(cameraStandCommStatus);
                }
            });
        }
        if (!kukaRobotTopicTimer) {
            kukaRobotTopicTimer = new QTimer(this);
            kukaRobotTopicTimer->setSingleShot(true);
            connect(kukaRobotTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    kukaRobotCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                    dashboard->SetKukaRobotStatus(kukaRobotCommStatus);
                }
            });
        }
        // 平移旋转系统定时器初始化
        if (!rotateMotorTopicTimer) {
            rotateMotorTopicTimer = new QTimer(this);
            rotateMotorTopicTimer->setSingleShot(true);
            connect(rotateMotorTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    rotateMotorCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                }
            });
        }
        if (!moveMotorTopicTimer) {
            moveMotorTopicTimer = new QTimer(this);
            moveMotorTopicTimer->setSingleShot(true);
            connect(moveMotorTopicTimer, &QTimer::timeout, this, [this]() {
                if (robotCommunicationStatus) {
                    moveMotorCommStatus = DeviceCommStatus::ERROR;
                    updateCommunicationStatus();
                    updateDashboardButtons();
                }
            });
        }
        // On connect, arm timers so that if no first topic arrives within 3s, they flip to UNKNOWN
        grinderTopicTimer->start(TOPIC_TIME);
        forceTopicTimer->start(TOPIC_TIME);
        cameraStandTopicTimer->start(TOPIC_TIME);
        kukaRobotTopicTimer->start(TOPIC_TIME);
        rotateMotorTopicTimer->start(TOPIC_TIME);
        moveMotorTopicTimer->start(TOPIC_TIME);
        updateCommunicationStatus();
        updateDashboardButtons();

        settings->robotConnectStatus(true);
    });
    connect(&eiwb, &EiWebSocket::disconnected, this, [this]() {
        robotCommunicationStatus = false;
        // 重置下位机各子设备状态为未知，避免显示残留为"正常"
        grinderCommStatus = DeviceCommStatus::UNKNOWN;
        forceControlCommStatus = DeviceCommStatus::UNKNOWN;
        cameraStandCommStatus = DeviceCommStatus::UNKNOWN;
        kukaRobotCommStatus = DeviceCommStatus::UNKNOWN;
        rotateMotorCommStatus = DeviceCommStatus::UNKNOWN;
        moveMotorCommStatus = DeviceCommStatus::UNKNOWN;
        // Stop timers
        if (grinderTopicTimer) grinderTopicTimer->stop();
        if (forceTopicTimer) forceTopicTimer->stop();
        if (cameraStandTopicTimer) cameraStandTopicTimer->stop();
        if (kukaRobotTopicTimer) kukaRobotTopicTimer->stop();
        if (rotateMotorTopicTimer) rotateMotorTopicTimer->stop();
        if (moveMotorTopicTimer) moveMotorTopicTimer->stop();
        updateCommunicationStatus();
        updateDashboardButtons();

        settings->robotConnectStatus(false);
    });

    connect(this, &MainWindow::calibrationSig, &eitcp, &EiTCPSocket::recvCalibrationSlot,Qt::QueuedConnection);
    connect(this, &MainWindow::sendCarMoveToZeroSig, &eiwb, &EiWebSocket::returnToZeroPub, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::carMoveOverSig, this, &MainWindow::recvCarMoveOverSlot,Qt::QueuedConnection);

    connect(&eitcp, &EiTCPSocket::sendCameraErrCode, this, &MainWindow::cameraCommStatusSlot,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::sendCalibrationSig, this, &MainWindow::recvCalibtationSlot,Qt::QueuedConnection);

    connect(&eitcp, &EiTCPSocket::logMessage, dashboard, &DashboardPage::showInfo,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::sendCameraWarmValueSig, dashboard, &DashboardPage::recvCameraWarmupSlot,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::fileProgress, dashboard, &DashboardPage::updateFileProgress,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::showMeshSig, dashboard, &DashboardPage::handle_show_mesh_file,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::sendTimeOutErr, dashboard, &DashboardPage::recvTimeOutSlot,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::sendRadiusDetectResult, dashboard, &DashboardPage::recvRadiusDetectResultSlot,Qt::QueuedConnection);

    connect(&eitcp, &EiTCPSocket::sendMeshInfoSig, dashboard, &DashboardPage::recvMeshInfoSlot,Qt::QueuedConnection);
    connect(&eitcp, &EiTCPSocket::showRGBImageSig, dashboard, &DashboardPage::recvRGBImageSlot, Qt::QueuedConnection);

    connect(&eiwb, &EiWebSocket::logMessage, dashboard, &DashboardPage::showInfo,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendRobotStatusSig, dashboard, &DashboardPage::recvRobotStatusSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::burningOverSig, dashboard, &DashboardPage::burningOverSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::carMoveOverSig, dashboard, &DashboardPage::recvCarMoveOverSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::motorRotationOverSig, dashboard, &DashboardPage::recvMotorRotationOverSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::robotHomingDoneNoContactSig, dashboard, &DashboardPage::recvRobotHomingDoneNoContactSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::carMotorCalibrationOriginStatusSig, this, &MainWindow::recvCarMotorCalibrationOriginStatusSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendRobotErrCodeSig, dashboard, &DashboardPage::recvRobotErrCodeSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendMeshUploadFlagSig, dashboard, &DashboardPage::recvMeshUploadFlagSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::robotHomingDoneSig, dashboard, &DashboardPage::recvRobotHomingDoneSlot,Qt::QueuedConnection);

    connect(&eiwb, &EiWebSocket::sendGrinderStatusSig, this, &MainWindow::grinderStatusSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendForcControlStatusSig, this, &MainWindow::forceControlStatusSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendCameraStandStatusSig, this, &MainWindow::cameraStandStatusSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendKukaRobotStatusSig, this, &MainWindow::kukaRobotStatusSlot,Qt::QueuedConnection);

    // 新增的ROS话题信号槽连接（从ROS接收）
    connect(&eiwb, &EiWebSocket::rotateMotorStatusSig, this, &MainWindow::rotateMotorStatusSlot, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::moveMotorStatusSig, this, &MainWindow::moveMotorStatusSlot, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::safeDoorStatusSig, dashboard, &DashboardPage::recvSafeDoorStatusSlot, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::resetBtnStatusSig, dashboard, &DashboardPage::recvResetBtnStatusSlot, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::polishingRateSig, dashboard, &DashboardPage::recvPolishingRateSlot, Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::facePolishingRateSig, dashboard, &DashboardPage::recvFacePolishingRateSlot, Qt::QueuedConnection);

    connect(&eiwb, &EiWebSocket::sendServiceResponseSig, settings, &SettingsPage::recvServiceResponseSlot,Qt::QueuedConnection);
    connect(&eiwb, &EiWebSocket::sendGetParamResponseSig, settings, &SettingsPage::recvGetParamResponseSlot,Qt::QueuedConnection);

    connect(dashboard, &DashboardPage::cameraWarmupSig, &eitcp, &EiTCPSocket::recvCameraWarmSlot,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::captureSig, &eitcp, &EiTCPSocket::sendTakePhoto,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendChectRadiusDetecSig, &eitcp, &EiTCPSocket::recvDetRadiusSlot, Qt::QueuedConnection);

    connect(dashboard, &DashboardPage::send3DBoxSig, &eiwb, &EiWebSocket::select3DBoxPub,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendStartPolishInfoSig, &eiwb, &EiWebSocket::startPolishPub,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendRobotHomingSig, &eiwb, &EiWebSocket::robotHomingPub,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendRobotStatusSig, &eiwb, &EiWebSocket::robotStatusPub,Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendMeshFile, &eiwb, &EiWebSocket::recvMeshFileSlot, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendRotateSig, &eiwb, &EiWebSocket::motorRotationPub, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendMaterialCartPosSig, &eiwb, &EiWebSocket::carMovePub, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendMaterialCarForwardSig, &eiwb, &EiWebSocket::carFineTuningPub, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendReturnToZeroSig, &eiwb, &EiWebSocket::returnToZeroPub, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendDiskRadiusSig, &eiwb, &EiWebSocket::recvDiskRadiusSlot, Qt::QueuedConnection);
    // 注释掉：不需要将直径数据发送到ROS端，仅在仪表盘显示
    connect(dashboard, &DashboardPage::sendDiameterSig, &eiwb, &EiWebSocket::recvDiameterSlot, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendCarMotorResetSig, &eiwb, &EiWebSocket::recvCarMotorResetSlot, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendCurrentWorkpieceSig, &eiwb, &EiWebSocket::recvCurrentWorkpieceSlot, Qt::QueuedConnection);
    connect(dashboard, &DashboardPage::sendDiscChangeSig, &eiwb, &EiWebSocket::discChangePub, Qt::QueuedConnection);
#if VERSION_2_6_2
    connect(dashboard, &DashboardPage::sendModbusDigitalOutputSig, &eiwb, &EiWebSocket::setModbusDigitalOutput, Qt::QueuedConnection);
#endif
    connect(this, &MainWindow::sendCalibrationModeSig, &eiwb, &EiWebSocket::calibrationModePub, Qt::QueuedConnection);
    connect(this, &MainWindow::sendHandEyeCalibrationSig, &eiwb, &EiWebSocket::handEyeCalibrationPub, Qt::QueuedConnection);

    connect(settings, &SettingsPage::sendGetAllParam, &eiwb, &EiWebSocket::recvGetAllParam,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendMeshFileSig, &eiwb, &EiWebSocket::recvMeshFileSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendLineSpaceSig, &eiwb, &EiWebSocket::recvLineSpaceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendPointSpaceSig, &eiwb, &EiWebSocket::recvPointSpaceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendMinHoleSizeSig, &eiwb, &EiWebSocket::recvMinHoleSizeSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendGratingDirectionSig, &eiwb, &EiWebSocket::recvGratingDirectionSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendToolToSurfaceOffsetSig, &eiwb, &EiWebSocket::recvToolToSurfaceOffsetSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendEdgeRemoveValueSig, &eiwb, &EiWebSocket::recvEdgeRemoveValueSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendEdgeLineRemoveValueSig, &eiwb, &EiWebSocket::recvEdgeLineRemoveValueSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendRotationSpeedSig, &eiwb, &EiWebSocket::recvRotationSpeedSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendAlphaDegSig, &eiwb, &EiWebSocket::recvAlphaDegSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendPolishPowerSig, &eiwb, &EiWebSocket::recvPolishPowerSlot,Qt::QueuedConnection);
#if VERSION_2_6_2
    connect(settings, &SettingsPage::sendGrindTcpSpeedSig, &eiwb, &EiWebSocket::recvGrindTcpSpeedSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendTravelTcpSpeedSig, &eiwb, &EiWebSocket::recvTravelTcpSpeedSlot,Qt::QueuedConnection);
#endif
    connect(settings, &SettingsPage::sendJoint6LimitsSig, &eiwb, &EiWebSocket::recvJoint6LimitsSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendNoetherParamsSig, &eiwb, &EiWebSocket::recvNoetherParamsSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendDescartesParamsSig, &eiwb, &EiWebSocket::recvDescartesParamsSlot,Qt::QueuedConnection);

    // 连接NoetherParams默认参数信号槽
    connect(settings, &SettingsPage::sendJoinRasterStrategySig, &eiwb, &EiWebSocket::recvJoinRasterStrategySlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendMinSegmentSizeSig, &eiwb, &EiWebSocket::recvMinSegmentSizeSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendSearchRadiusSig, &eiwb, &EiWebSocket::recvSearchRadiusSlot,Qt::QueuedConnection);

    // 连接DescartesParams默认参数信号槽
    connect(settings, &SettingsPage::sendPlanningGroupSig, &eiwb, &EiWebSocket::recvPlanningGroupSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendPositionalToleranceSig, &eiwb, &EiWebSocket::recvPositionalToleranceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendPositionalToleranceIncSig, &eiwb, &EiWebSocket::recvPositionalToleranceIncSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendRollOrientationToleranceSig, &eiwb, &EiWebSocket::recvRollOrientationToleranceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendPitchOrientationToleranceSig, &eiwb, &EiWebSocket::recvPitchOrientationToleranceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendYawOrientationToleranceSig, &eiwb, &EiWebSocket::recvYawOrientationToleranceSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendOrientationToleranceIncSig, &eiwb, &EiWebSocket::recvOrientationToleranceIncSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendAvoidCollisionsSig, &eiwb, &EiWebSocket::recvAvoidCollisionsSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendJumpThresholdSig, &eiwb, &EiWebSocket::recvJumpThresholdSlot,Qt::QueuedConnection);
    connect(settings, &SettingsPage::sendEefStepSig, &eiwb, &EiWebSocket::recvEefStepSlot,Qt::QueuedConnection);

    // 连接仪表盘页面的标定请求信号（圆盘检测发现需要标定时触发）
    connect(dashboard, &DashboardPage::requestCalibrationSig, this, &MainWindow::onCalibrationRequested, Qt::QueuedConnection);
}

void MainWindow::on_btnPower_clicked()
{
    if (powerStatus == PowerStatus::POWER_OFF)
    {
        powerStatus = PowerStatus::POWER_ON;
        ui->btnPower->setChecked(true);

        emit connectToTcpSig(true);
        emit connectToWebsocketSig(true);
        cameraCommStatus = DeviceCommStatus::OK;
//        cameraCommStatus = DeviceCommStatus::UNKNOWN;
        grinderCommStatus = DeviceCommStatus::UNKNOWN;
        forceControlCommStatus = DeviceCommStatus::UNKNOWN;
        cameraStandCommStatus = DeviceCommStatus::UNKNOWN;
        kukaRobotCommStatus = DeviceCommStatus::UNKNOWN;
        rotateMotorCommStatus = DeviceCommStatus::UNKNOWN;
        moveMotorCommStatus = DeviceCommStatus::UNKNOWN;

        // 执行脚本
        const QString launchKukaScript = ConfigJsonFile::getInstance()->getLaunchKukaScript();
        QProcess::startDetached(launchKukaScript);
//        QProcess::startDetached("bash", {"/home/user/start_status_topics.sh.sh"});
//        Logger::instance().log(spdlog::level::level_enum::info, "", QString("Executed Linux command: %1").arg(launchKukaScript).toStdString());
        dashboard->showInfo(QString("Executed Linux command: %1").arg(launchKukaScript), InfoLevel::INFO);
    }
    else if (powerStatus == PowerStatus::POWER_ON)
    {
        powerStatus = PowerStatus::POWER_OFF;
        ui->btnPower->setChecked(false);
        emit connectToTcpSig(false);
        emit connectToWebsocketSig(false);

        // 断开时重置所有通信状态
        tcpCommunicationStatus = false;
        robotCommunicationStatus = false;
        cameraCommStatus = DeviceCommStatus::OK;

        if (dashboard) {
            dashboard->resetFlowProgress();
            dashboard->clearDisplayedFile();
        }

        // 执行脚本
        const QString stopKukaScript = ConfigJsonFile::getInstance()->getStopKukaScript();
        QProcess::startDetached(stopKukaScript);
//        QProcess::startDetached("bash", {"/home/user/stop_status_topics.sh.sh"});
//        Logger::instance().log(spdlog::level::level_enum::info, "", QString("Executed Linux command: %1").arg(stopKukaScript).toStdString());
        dashboard->showInfo(QString("Executed Linux command: %1").arg(stopKukaScript), InfoLevel::INFO);
    }

    // 更新通信状态显示
    updateCommunicationStatus();
    // 更新按钮状态
    updateDashboardButtons();
}

void MainWindow::on_PersonalInfoBtn_clicked()
{
    if (pinfo == PersonalInfo::NONE)
        login.show();
    else {
        QDialog dialog(this);
        QVBoxLayout layout(&dialog);

        const QString accountText = currentAccount.isEmpty() ? "未知账号" : currentAccount;
        QLabel label("账号: " + accountText, &dialog);
        QPushButton logoutBtn("退出登录", &dialog);

        connect(&logoutBtn, &QPushButton::clicked, this, [this, &dialog](){
            pinfo = PersonalInfo::NONE;
            currentAccount.clear();
            dashboard->recvCurrentAccountSlot("");
            dialog.close();
        });

        layout.addWidget(&label);
        layout.addWidget(&logoutBtn);

        dialog.exec();
    }
}

void MainWindow::on_logBtn_clicked()
{
    // 用户主目录下的 log 子目录
    const QString logDirPath = QDir::homePath() + "/log";
    QDir logDir(logDirPath);

    if (!logDir.exists()) {
        QMessageBox::warning(this, tr("日志导出"),
            tr("未找到日志目录: %1").arg(logDirPath));
        return;
    }

    // 查找所有 .log 文件
    const QStringList logFiles = logDir.entryList(QStringList() << "*.log", QDir::Files | QDir::Readable);
    if (logFiles.isEmpty()) {
        QMessageBox::information(this, tr("日志导出"), tr("日志目录中没有 .log 文件。"));
        return;
    }

    // 桌面目录（Linux 下会解析为 ~/Desktop 或发行版对应路径）
    const QString desktopPath = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (desktopPath.isEmpty()) {
        QMessageBox::critical(this, tr("日志导出"), tr("无法获取桌面路径。"));
        return;
    }

    QDir desktopDir(desktopPath);
    if (!desktopDir.exists()) {
        // 尝试创建桌面目录（一般应该已经存在）
        if (!QDir().mkpath(desktopPath)) {
            QMessageBox::critical(this, tr("日志导出"), tr("桌面路径不存在且创建失败: %1").arg(desktopPath));
            return;
        }
    }

    int successCount = 0;
    int failCount = 0;

    for (const QString &fileName : logFiles) {
        const QString srcPath = logDir.absoluteFilePath(fileName);
        const QString dstPath = desktopDir.absoluteFilePath(fileName);

        // 若目标已存在，先删除以便覆盖
        if (QFile::exists(dstPath)) {
            QFile::remove(dstPath);
        }

        if (QFile::copy(srcPath, dstPath)) {
            ++successCount;
        } else {
            ++failCount;
        }
    }

    if (successCount > 0 && failCount == 0) {
        QMessageBox::information(this, tr("日志导出"),
                                 tr("已成功将 %1 个日志文件复制到桌面。").arg(successCount));
    } else if (successCount > 0) {
        QMessageBox::warning(this, tr("日志导出"),
                             tr("已复制 %1 个日志文件到桌面，%2 个文件复制失败。")
                                 .arg(successCount)
                                 .arg(failCount));
    } else {
        QMessageBox::critical(this, tr("日志导出"),
                              tr("日志文件复制失败，请检查权限或路径。"));
    }
}

void MainWindow::on_settingBtn_clicked()
{
    if (pinfo == PersonalInfo::MANAGER)
        ui->stackedMain->setCurrentIndex(2);
    else {
        QMessageBox::critical(this, "错误", "管理员身份才能进入");
    }
}

void MainWindow::on_historyBtn_clicked()
{
    if (pinfo == PersonalInfo::MANAGER)
        ui->stackedMain->setCurrentIndex(1);
    else {
        QMessageBox::critical(this, "错误", "管理员身份才能进入");
    }
}

void MainWindow::on_calibrationBtn_clicked()
{
    //只有检测到需要标定才能点击此按钮
//    if (!isCalib) return;
    QMessageBox::StandardButton reply = QMessageBox::question(nullptr,
                                          "确认操作",
                                          "是否需要继续标定",
                                          QMessageBox::Yes | QMessageBox::No);
            if (reply == QMessageBox::No)
            {
                return;
            }

    // 计算各通信状态是否正常
    bool visionOk = (powerStatus == PowerStatus::POWER_ON) &&
                    tcpCommunicationStatus &&
                    (cameraCommStatus == DeviceCommStatus::OK);
    bool robotOk = (powerStatus == PowerStatus::POWER_ON) &&
                   robotCommunicationStatus &&
                   (grinderCommStatus == DeviceCommStatus::OK) &&
                   (forceControlCommStatus == DeviceCommStatus::OK) &&
                   (cameraStandCommStatus == DeviceCommStatus::OK) &&
                   (kukaRobotCommStatus == DeviceCommStatus::OK);

    bool motorOk = (rotateMotorCommStatus == DeviceCommStatus::OK &&
                    moveMotorCommStatus == DeviceCommStatus::OK);

    bool allOk = false;
    if (visionOk and robotOk and motorOk) allOk = true;

    if (!allOk){
        QMessageBox::critical(this, "错误!", "请确定设备连接全部正常!!!");
        return;
    }

    //QMessageBox::information(this, "提示", "拉开安全门，安装标定板，关上安全门，点击复位按钮进行自动手眼标定");

    // 发送标定模式开始信号 发送给机器人进入标定模式
    emit sendCalibrationModeSig(true);
    emit sendHandEyeCalibrationSig(true);

    isCalib = true;

    dashboard->showInfo("标定模式已开启", InfoLevel::INFO);
    dashboard->showWaitingAnimation("小车正在归位，请稍后...");

    emit sendCarMoveToZeroSig(0);

//    // 发送标定信号 发送给视觉系统，相机开始手眼标定
//    emit calibrationSig();
//    dashboard->showInfo("已发送相机标定请求...", InfoLevel::INFO);
}

void MainWindow::recvCalibtationSlot(const bool& flag)
{
    dashboard->hideWaitingAnimation();
    // 标定结束，发送标定模式关闭信号
    emit sendCalibrationModeSig(false);
    emit sendHandEyeCalibrationSig(false);
    dashboard->showInfo("标定模式已关闭", InfoLevel::INFO);

    if (flag){
        QMessageBox::information(this, "提示", "相机标定成功，点击确定按钮后，完成以下步骤再进行作业操作!!!");
        dashboard->showInfo(flag ? "相机标定成功" : "相机标定失败", flag ? InfoLevel::INFO : InfoLevel::ERROR);

        ConfigJsonFile* cfg = ConfigJsonFile::getInstance();
        cfg->setLastCalibrationDate(QDate::currentDate());
        // 更新标定按钮样式
        resetButtons();

        dashboard->showCalibTipImage(2);

        isCalib = false;
    } else {
        QMessageBox::critical(this, "错误", "标定失败请重试!!!");
    }
}

void MainWindow::recvCarMotorCalibrationOriginStatusSlot(const bool& flag)
{
//    dashboard->showInfo(flag ? "标定模式下小车到达原点成功" : "标定模式下小车到达原点失败", flag ? InfoLevel::INFO : InfoLevel::ERROR);

}

void MainWindow::recvCarMoveOverSlot( bool flag)
{
    if (flag == false) return;

    dashboard->showInfo("接收到小车到位信号", InfoLevel::INFO);

    if (!isCalib) return;

    dashboard->hideWaitingAnimation();

    if (flag){
        dashboard->showWaitingAnimation("相机正在标定，请稍后...");
        emit calibrationSig();
        dashboard->showInfo("已发送相机请求标定请求...", InfoLevel::INFO);
    }else {
        dashboard->showInfo("小车移动失败", InfoLevel::WARNING);
        return;
    }

    isCalib = false;
}

void MainWindow::onCalibrationRequested()
{
    // 圆盘检测发现需要标定，启动标定按钮呼吸灯效果提醒用户
    if (!ui || !ui->calibrationBtn) {
        return;
    }

    QMessageBox::warning(this, "提示", "检测到目标需要手眼标定，请点击确认按钮，完成以下步骤");

    // 显示标定提示图片（带关闭按钮）
    dashboard->showCalibTipImage();

    isCalib = true;

    dashboard->showInfo("圆盘检测发现需要手眼标定，请点击标定按钮进行标定", InfoLevel::WARNING);

    // 使用动态属性触发 QSS 中的警告样式，不覆盖全局样式
    ui->calibrationBtn->setProperty("warning", true);
    ui->calibrationBtn->style()->unpolish(ui->calibrationBtn);
    ui->calibrationBtn->style()->polish(ui->calibrationBtn);

    // 创建或复用呼吸灯效果
    if (!calibrationBtnEffect) {
        calibrationBtnEffect = new QGraphicsOpacityEffect(this);
        ui->calibrationBtn->setGraphicsEffect(calibrationBtnEffect);
    }

    if (!calibrationBtnAnimation) {
        calibrationBtnAnimation = new QPropertyAnimation(calibrationBtnEffect, "opacity", this);
        calibrationBtnAnimation->setDuration(1500);
        calibrationBtnAnimation->setStartValue(0.4);
        calibrationBtnAnimation->setEndValue(1.0);
        calibrationBtnAnimation->setEasingCurve(QEasingCurve::InOutQuad);
        calibrationBtnAnimation->setLoopCount(-1); // 无限循环
    }

    if (calibrationBtnAnimation->state() != QAbstractAnimation::Running) {
        calibrationBtnAnimation->start();
    }


}

void MainWindow::recvLoginInfoSlot(const QString& account, const QString& pswd)
{
    // 登录界面已经验证了账号和密码，这里只需要判断是管理员还是普通人员
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    MannagerConfig config = jsonfile->getManagerConfig();

    // 保存当前登录账号，供个人信息弹窗显示
    currentAccount = account;

    // 判断是否为管理员
    if (config.userName == account && config.passWord == pswd) {
        pinfo = PersonalInfo::MANAGER;
    } else {
        // 否则是普通人员（已经在登录界面验证过，一定是已保存的人员）
        pinfo = PersonalInfo::WORKER;
    }

    login.accept();

    dashboard->recvCurrentAccountSlot(account);
}

bool MainWindow::performLogin() {
    //test
//    return true;
    return login.exec() == QDialog::Accepted;
}

void MainWindow::updateCameraCommStatus(bool ok)
{
    // 仅当已与视觉建立TCP连接时才更新相机通信状态
    DeviceCommStatus oldStatus = cameraCommStatus;
    if (!tcpCommunicationStatus) {
        cameraCommStatus = DeviceCommStatus::UNKNOWN;
    } else  {
        cameraCommStatus = ok ? DeviceCommStatus::OK : DeviceCommStatus::ERROR;
    }
    // 只有状态改变时才更新
    if (oldStatus != cameraCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }
}

void MainWindow::updateCommunicationStatus()
{
    // 定义颜色：未连接为灰色，已连接为绿色
    static QString disconnectedColor = "#6b7682";  // 灰色
    static QString connectedColor = "#3bdc84";     // 绿色
    static QString warningColor = "#ff6363";       // 红色（异常）

    // 根据电源状态和实际连接状态更新显示
    if (powerStatus == PowerStatus::POWER_OFF) {
        // 电源关闭时，所有状态显示为"未连接"
        setStatusLabelStyle(ui->visionCommStatusLabel, "视觉系统通信 未连接", disconnectedColor);
        setStatusLabelStyle(ui->robotCommStatusLabel, "机器人系统通信 未连接", disconnectedColor);
        setStatusLabelStyle(ui->translationRotationCommStatusLabel, "平移旋转系统 未连接", disconnectedColor);

    } else {
        bool visionOverallOk = tcpCommunicationStatus && (cameraCommStatus == DeviceCommStatus::OK);
        setStatusLabelStyle(ui->visionCommStatusLabel,
                           visionOverallOk ? "视觉系统通信 已连接" : "视觉系统通信 异常",
                           visionOverallOk ? connectedColor : warningColor);


        // 相机通信：当与视觉建立连接后，由视觉上报；否则显示未连接
        if (!tcpCommunicationStatus) {
           //tode
        } else {
            dashboard->SetCameraStatus(cameraCommStatus);

        }

        bool robotOverallOk = robotCommunicationStatus &&
                             (grinderCommStatus == DeviceCommStatus::OK) &&
                             (forceControlCommStatus == DeviceCommStatus::OK) &&
                             (cameraStandCommStatus == DeviceCommStatus::OK) &&
                             (kukaRobotCommStatus == DeviceCommStatus::OK);
        setStatusLabelStyle(ui->robotCommStatusLabel,
                           robotOverallOk ? "机器人系统通信 已连接" : "机器人系统通信 异常",
                           robotOverallOk ? connectedColor : warningColor);
        if (robotOverallOk) settings->sendAllParams();
        if (robotCommunicationStatus){
            dashboard->SetGrinderStatus(grinderCommStatus);
            dashboard->SetForceControlStatus(forceControlCommStatus);
            dashboard->SetCameraStandStatus(cameraStandCommStatus);
            dashboard->SetKukaRobotStatus(kukaRobotCommStatus);
        }

        // 平移旋转系统状态
        bool translationRotationOk = robotCommunicationStatus &&
                                     (rotateMotorCommStatus == DeviceCommStatus::OK) &&
                                     (moveMotorCommStatus == DeviceCommStatus::OK);
        setStatusLabelStyle(ui->translationRotationCommStatusLabel,
                           translationRotationOk ? "平移旋转系统 已连接" : "平移旋转系统 异常",
                           translationRotationOk ? connectedColor : warningColor);
    }
}

void MainWindow::cameraCommStatusSlot(int code)
{
    DeviceCommStatus oldStatus = cameraCommStatus;
    switch (code) {
    case 0:
        cameraCommStatus = DeviceCommStatus::OK;
        break;
    case 1:
        cameraCommStatus = DeviceCommStatus::ERROR;
        break;
    default:
        cameraCommStatus = DeviceCommStatus::UNKNOWN;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != cameraCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }
}

void MainWindow::grinderStatusSlot(int code)
{
    // refresh watchdog (3s)
    if (robotCommunicationStatus && grinderTopicTimer) {
        grinderTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = grinderCommStatus;
    switch (code) {
    case 0:
        grinderCommStatus = DeviceCommStatus::ERROR;
        break;
    case 1:
        grinderCommStatus = DeviceCommStatus::OK;
        break;
    default:
        grinderCommStatus = DeviceCommStatus::ERROR;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != grinderCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }
}

void MainWindow::forceControlStatusSlot(int code)
{
    // refresh watchdog (3s)
    if (robotCommunicationStatus && forceTopicTimer) {
        forceTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = forceControlCommStatus;
    switch (code) {
    case 0:
        forceControlCommStatus = DeviceCommStatus::ERROR;
        break;
    case 1:
        forceControlCommStatus = DeviceCommStatus::OK;
        break;
    default:
        forceControlCommStatus = DeviceCommStatus::UNKNOWN;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != forceControlCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }

}

void MainWindow::cameraStandStatusSlot(int code)
{
    // refresh watchdog (3s)
    if (robotCommunicationStatus && cameraStandTopicTimer) {
        cameraStandTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = cameraStandCommStatus;
    switch (code) {
    case 0:
        cameraStandCommStatus = DeviceCommStatus::ERROR;
        break;
    case 1:
        cameraStandCommStatus = DeviceCommStatus::OK;
        break;
    default:
        cameraStandCommStatus = DeviceCommStatus::UNKNOWN;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != cameraStandCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }

}

void MainWindow::kukaRobotStatusSlot(const bool& flag )
{
    // refresh watchdog (3s)
    if (robotCommunicationStatus && kukaRobotTopicTimer) {
        kukaRobotTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = kukaRobotCommStatus;
    if (flag){
        kukaRobotCommStatus = DeviceCommStatus::OK;
    } else{
        kukaRobotCommStatus = DeviceCommStatus::ERROR;
    }

    // 只有状态改变时才更新
    if (oldStatus != kukaRobotCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }

}

void MainWindow::rotateMotorStatusSlot(int status)
{
    // 刷新看门狗定时器 (3s)
    if (robotCommunicationStatus && rotateMotorTopicTimer) {
        rotateMotorTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = rotateMotorCommStatus;
    switch (status) {
    case 0:
        rotateMotorCommStatus = DeviceCommStatus::OK;
        break;
    case 1:
        rotateMotorCommStatus = DeviceCommStatus::OK;
        break;
    default:
        rotateMotorCommStatus = DeviceCommStatus::UNKNOWN;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != rotateMotorCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }
}

void MainWindow::moveMotorStatusSlot(int status)
{
    // 刷新看门狗定时器 (3s)
    if (robotCommunicationStatus && moveMotorTopicTimer) {
        moveMotorTopicTimer->start(TOPIC_TIME);
    }

    DeviceCommStatus oldStatus = moveMotorCommStatus;
    switch (status) {
    case 0:
        moveMotorCommStatus = DeviceCommStatus::OK;
        break;
    case 1:
        moveMotorCommStatus = DeviceCommStatus::OK;
        break;
    default:
        moveMotorCommStatus = DeviceCommStatus::UNKNOWN;
        break;
    }
    // 只有状态改变时才更新
    if (oldStatus != moveMotorCommStatus) {
        updateCommunicationStatus();
        updateDashboardButtons();
    }
}

void MainWindow::setStatusLabelStyle(QLabel* label, const QString& text, const QString& color)
{
    if (!label) return;

    label->setText(text);

    // 设置样式：背景色、边框色、文字颜色
    QString style = QString(
        "QLabel {"
        "  background-color: #15202b;"
        "  color: %1;"
        "  border: 1px solid %1;"
        "  border-radius: 12px;"
        "  padding: 4px 12px;"
        "  font-size: 16pt;"
        "}"
    ).arg(color);

    label->setStyleSheet(style);
}

void MainWindow::updateDashboardButtons()
{
    if (!dashboard) return;

    // 计算各通信状态是否正常
    bool visionOk = (powerStatus == PowerStatus::POWER_ON) &&
                    tcpCommunicationStatus &&
                    (cameraCommStatus == DeviceCommStatus::OK);
    bool robotOk = (powerStatus == PowerStatus::POWER_ON) &&
                   robotCommunicationStatus &&
                   (grinderCommStatus == DeviceCommStatus::OK) &&
                   (forceControlCommStatus == DeviceCommStatus::OK) &&
                   (cameraStandCommStatus == DeviceCommStatus::OK) &&
                   (kukaRobotCommStatus == DeviceCommStatus::OK);

    bool motorOk = (powerStatus == PowerStatus::POWER_ON) &&
                   robotCommunicationStatus &&
                   (rotateMotorCommStatus == DeviceCommStatus::OK) &&
                   (moveMotorCommStatus == DeviceCommStatus::OK);

    bool allOk = true;
    if (!visionOk or !robotOk or !motorOk) allOk = false;

    // 调用dashboard的更新方法
    dashboard->updateButtonStates(allOk);
}


