#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QThread>
#include <QAction>

#include "commuication/tcp/eitcpsocket.h"
#include "commuication/websocket/eiwebsocket.h"
#include "logininterface.h"

enum PowerStatus
{
    POWER_OFF,
    POWER_ON
};


enum class PersonalInfo {MANAGER,WORKER,NONE};

class DashboardPage;
class HistoryPage;
class SettingsPage;
class QLabel;
class QGraphicsOpacityEffect;
class QPropertyAnimation;

namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    bool performLogin();

signals:
    void connectToTcpSig(bool flag);
    void connectToWebsocketSig(bool flag);
    void checkCameraCommunicationStatus();
    void sendLoginPersonIdSig(const QString& account);
    void calibrationSig();
    void sendCalibrationModeSig(bool flag);
    void sendHandEyeCalibrationSig(bool flag);
    void sendCarMoveToZeroSig(int value);

public slots:
    // 视觉端上报的相机通信状态（接口占位，不改动其他文件）
    void updateCameraCommStatus(bool ok);
    void cameraCommStatusSlot(int code);
    void grinderStatusSlot(int code);
    void forceControlStatusSlot(int code);
    void cameraStandStatusSlot(int code);
    void kukaRobotStatusSlot(const bool& flag);
    void rotateMotorStatusSlot(int status);
    void moveMotorStatusSlot(int status);
    void recvCalibtationSlot(const bool& flag);
    void recvCarMoveOverSlot( bool flag);
    void recvLoginInfoSlot(const QString& account, const QString& pswd);
    void recvCarMotorCalibrationOriginStatusSlot(const bool& flag);

    // 接收仪表盘页面的标定请求信号（圆盘检测发现需要标定）
    void onCalibrationRequested();

public:
    void connectCom();

private slots:
    void on_btnPower_clicked();
    void on_PersonalInfoBtn_clicked();
    void on_logBtn_clicked();
    void on_settingBtn_clicked();
    void on_historyBtn_clicked();
    void on_calibrationBtn_clicked();

private:
    void initWidget();
    void connectSignals();
    void updateCommunicationStatus();  // 更新所有通信状态显示
    void setStatusLabelStyle(QLabel* label, const QString& text, const QString& color);  // 设置状态标签样式
    void updateDashboardButtons();  // 更新操作界面按钮状态
    void resetButtons();

private:
    Ui::MainWindow *ui;

    DashboardPage* dashboard = nullptr;
    HistoryPage* history = nullptr;
    SettingsPage* settings = nullptr;

    EiTCPSocket eitcp;
    EiWebSocket eiwb;
    LoginInterface login;

    QThread *tcpThread;
    QThread *wsThread;

    PowerStatus powerStatus;
    PersonalInfo pinfo = PersonalInfo::MANAGER;

    bool tcpCommunicationStatus = false;
    bool robotCommunicationStatus = false; // 其他设备逻辑保留


    DeviceCommStatus cameraCommStatus = DeviceCommStatus::UNKNOWN;
    DeviceCommStatus grinderCommStatus = DeviceCommStatus::UNKNOWN;
    DeviceCommStatus forceControlCommStatus = DeviceCommStatus::UNKNOWN;
    DeviceCommStatus cameraStandCommStatus = DeviceCommStatus::UNKNOWN;
    DeviceCommStatus kukaRobotCommStatus = DeviceCommStatus::UNKNOWN;

    // 平移旋转系统设备状态
    DeviceCommStatus rotateMotorCommStatus = DeviceCommStatus::UNKNOWN;
    DeviceCommStatus moveMotorCommStatus = DeviceCommStatus::UNKNOWN;

    // Robot sub-device topic watchdogs (3s timeout to UNKNOWN)
    QTimer* grinderTopicTimer = nullptr;
    QTimer* forceTopicTimer = nullptr;
    QTimer* cameraStandTopicTimer = nullptr;
    QTimer* kukaRobotTopicTimer = nullptr;

    // 平移旋转系统设备看门狗定时器
    QTimer* rotateMotorTopicTimer = nullptr;
    QTimer* moveMotorTopicTimer = nullptr;

    QString currentAccount="";

    QAction* toggleLogAction = nullptr;

    const int TOPIC_TIME = 3000;

    // 标定按钮呼吸灯效果
    QGraphicsOpacityEffect* calibrationBtnEffect = nullptr;
    QPropertyAnimation* calibrationBtnAnimation = nullptr;

    bool isCalib = false;
};

#endif // MAINWINDOW_H


