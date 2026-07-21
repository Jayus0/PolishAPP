#ifndef DASHBOARDPAGE_H
#define DASHBOARDPAGE_H

#include <QWidget>
#include <QPoint>
#include <QRect>
#include <QLabel>
#include <QMovie>
#include <QGraphicsDropShadowEffect>
#include <QMap>
#include <QMessageBox>
#include <QSettings>
#include <QVector>
#include <QVector3D>


#include "helper/common/eicommon.h"
#include "helper/vtk/eivtkshow.h"
#include "helper/config/eijsonfile.h"

// 按钮状态缓存，用于避免不必要的更新
struct ButtonStates {
    bool warmupEnabled = false;
    bool calibrationEnabled = false;
    bool captureEnabled = false;
    bool selectRegionEnabled = false;
    bool clearSelectionEnabled = false;
    bool confirmSelectionEnabled = false;
    bool startGrindEnabled = false;
    bool robotHomeEnabled = false;
    bool robotPauseResumeEnabled = false;
};

// 自动流程阶段枚举
enum class FlowStage {
    IDLE,                   // 空闲
    WARMUP,                 // 相机预热中
    WARMUP_DONE,            // 预热完成，等待倒计时
    DISK_DETECT,            // 圆盘检测中
    DISK_DETECT_DONE,       // 圆盘检测完成
    NEED_CALIBRATION,       // 需要标定，等待用户操作
    CAPTURE,                // 拍照中
    CAPTURE_DONE,           // 拍照完成，等待倒计时
    WAITING_MESH_LOAD,      // 等待机器人加载mesh文件
    SELECT_REGION,          // 选择区域中
    SELECT_REGION_DONE,     //选择区域完成
    GRIND     ,             // 打磨中
    GRIND_DONE,              //打磨结束
};

// 流程阶段UI配置结构
struct StageConfig {
    // 按钮启用状态
    bool enableWarmup;
    bool enableCapture;
    bool enableSelectRegion;
    bool enableClearSelection;
    bool enableConfirmSelection;
    bool enableStartGrind;

    // 呼吸效果控制
    bool breathWarmup;
    bool breathCapture;
    bool breathSelectRegion;
    bool breathStartGrind;

    // 流程指示标签状态 (0=灰色, 1=绿色)
    int label1;
    int label2;
    int label3;
};

namespace Ui { class DashboardPage; }

class DashboardPage : public QWidget {
    Q_OBJECT
public:
    explicit DashboardPage(QWidget* parent = nullptr);
    ~DashboardPage() override;

signals:
    void historyRequested();
    void settingsRequested();

    void cameraWarmupSig();
    void captureSig(TakePhotoType);
    void sendPolishRecordSig(PolishRecord);
    void send3DBoxSig(Ei3DBox);
    void sendStartPolishInfoSig(bool);
    void sendRobotHomingSig(bool);
    void sendRobotStatusSig(bool);
    void sendMeshFile(const QString& filename);
    void sendEndGrindingSig();

    void sendRotateSig(double angle);
    void sendStopRotationSig();
    void sendDetRadiusSig();
    void sendMaterialCartPosSig(const double& pos);
    void sendMaterialCarForwardSig(const double& dis);
    void sendChectRadiusDetecSig();
    void sendReturnToZeroSig(int value);
    void sendDiskRadiusSig(float radius);
    void sendDiameterSig(const float diameter);

    void sendPointsDataSig(const QVector<QVector3D>& points);
    void sendCarMotorResetSig(bool flag);  // 小车触发归0信号
    void sendCurrentWorkpieceSig(const WorkpieceInfo& info);  // 发送当前工件信息
    void requestCalibrationSig();  // 请求标定信号（需要标定时通知主窗口）
    void sendDiscChangeSig(bool flag);  // 换盘信号（true=开始换盘，false=换盘结束）
    void sendDiameterDataSig(double diameter);  // 发送直径数据到机器人端
#if VERSION_2_6_2
    void sendModbusDigitalOutputSig(int index, bool value);  // 发送DO输出控制信号
#endif

public slots:
    void showInfo(const QString& msg, const InfoLevel& level);
    void handle_show_mesh_file(const QString& filename, const TakePhotoType& type, const bool& success);
    void recvRobotStatusSlot(const RobotStatus& status);
    void recvCameraWarmupSlot(const bool& flag);
    void updateFileProgress(const qint64& bytesReceived, const qint64& totalBytes);
    void updateButtonStates(bool allOk);
    void resetFlowProgress();
    void burningOverSlot(const bool& flag);
    void clearDisplayedFile();
    void recvTimeOutSlot(const RequestType& type);
    void recvCurrentAccountSlot(const QString& account);

    void recvCarMoveOverSlot(const bool& flag);
    void recvMotorRotationOverSlot(const bool& flag);
    void recvRobotHomingDoneNoContactSlot(const bool& flag);
    void recvRadiusDetectResultSlot(bool success, float radius, bool needCali);
    void recvRobotErrCodeSlot(const int& code);
    void recvMeshUploadFlagSlot(const bool& flag);
    void recvRobotHomingDoneSlot(const bool& flag);

    // 接收相机额外数据
    void recvMeshInfoSlot(const Ei3DBox& box, const QVector<QVector3D>& points, const float diameter, const float x, const float y, const float z, const float carMove, const QString& fixY);

    // 接收RGB图像路径
    void recvRGBImageSlot(const QString& path, const TakePhotoType& type);

    // 接收ROS话题数据
    void recvRotateMotorStatusSlot(const int& status);
    void recvMoveMotorStatusSlot(const int& status);
    void recvSafeDoorStatusSlot(const bool& isOpen);
    void recvResetBtnStatusSlot(const bool& isPressed);
    void recvPolishingRateSlot(const float& rate);
    void recvFacePolishingRateSlot(const float& rate);

    // 标定完成回调
    void recvCalibrationDoneSlot(const bool& success);

public:
    void resetAutoFlowState();  // 重置自动流程状态
    void processManage();

    // 等待动画控制函数
    void showWaitingAnimation(const QString& message);  // 显示等待动画，传入显示的文字
    void hideWaitingAnimation();  // 隐藏等待动画

    // 标定提示图片控制函数
    void showCalibTipImage(int tipNumber = 1);  // 显示标定提示图片 (1=calib_tip1, 2=calib_tip2)
    void hideCalibTipImage();  // 隐藏标定提示图片


private slots:
    void on_btnWarmup_clicked();
    void on_btnCapture_clicked();
    void on_btnSelectRegion_clicked();
    void on_btnClearSelection_clicked();
#if VERSION_2_6_3
    void on_btnUnlockFlow_toggled(bool checked);
#endif
    void on_btnConfirmSelection_clicked();
    void on_btnStartGrind_clicked();

    void on_btnRotateForward_clicked();
    void on_btnRotateReverse_clicked();
    void on_btnRotateForwardFineTune_clicked();
    void on_btnRotateReverseFineTune_clicked();
    void on_btnEndGrinding_clicked();

    void on_btnInlet_clicked();
    void on_btnInlet_2_clicked();
    void on_btnForward_clicked();
    void on_btnBackward_clicked();
    void on_btnOutlet_clicked();
#if VERSION_2_6_2
    void on_btnReleaseDiskClamp_clicked();
    void on_btnClampDiskClamp_clicked();
    void on_btnReleaseGrinderClamp_clicked();
    void on_btnClampGrinderClamp_clicked();
#endif

    void on_testBtn_clicked();
    void on_autoBtn_clicked();
    void on_pauseResumeBtn_clicked();

    void onSplitterMoved(int pos, int index);


private:
    void allBtnEnable(bool flag);
    void saveSplitterState();
    void restoreSplitterState();
    void applyStageConfig(const StageConfig& config);  // 应用阶段配置
    void setLabelIcon(QLabel* label, int state);  // 设置标签图标 (0=灰色, 1=绿色)
    StageConfig getStageConfig(FlowStage stage);  // 获取阶段配置


protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void handleMousePress(int x, int y);
    void handleMouseMove(int x, int y);
    void handleMouseRelease(int x, int y);
    void initVtk();
    void initWidget();
    void clearBox();
    void snapshotCurrentButtonStates();


    ButtonStates lastButtonStates;
    ButtonStates persistedButtonStates;
    bool persistedInitialized = false;

public:
    void restoreButtonStates();
    void allButtonsDisableForRobotStatusTimeout();
    bool hasPersistedButtonStates() const;
    void toggleLogVisibility();

    void SetCameraStatus(const DeviceCommStatus& status);
    void SetGrinderStatus(const DeviceCommStatus& status);
    void SetForceControlStatus(const DeviceCommStatus& status);
    void SetCameraStandStatus(const DeviceCommStatus& status);
    void SetKukaRobotStatus(const DeviceCommStatus& status);

private:
    bool cameraWarmedUp = false;
    bool calibrationDone = false;
    bool fileLoaded = false;
    bool selectionConfirmed = false;
    bool meshLoadedByRobot = false;  // 机器人是否已加载mesh文件

    QString currentAccount = "";
    QString currentMeshFileName="";
    bool selectionMode = false;
    bool isSelecting = false;
    QPoint selectionStart;
    QPoint selectionEnd;

    TakePhotoType takeType;
    PolishRecord plrcd;
    Ei3DBox box ;

    RobotStatus rstatus;

    EiVTKShow* eiVtkPtr;
    Ui::DashboardPage* ui;

    QLabel* waitingLabel;
    QLabel* waitingTextLabel;  // 等待动画的文字提示
    QMovie* waitingMovie;

    // 标定提示相关控件
    QLabel* calibTipLabel;  // 标定提示图片容器
    QPushButton* calibTipCloseBtn;  // 标定提示关闭按钮
    int currentCalibTipNumber;  // 当前显示的标定提示图片编号 (1 或 2)

    // RGB图片预览小窗口（显示在 glView 右下角）
    QLabel*  rgbPreviewLabel   = nullptr;
    QString  rgbPreviewPath;
    bool     rgbPreviewExpanded = false;

    void showRGBPreview(const QString& path);
    void hideRGBPreview();
    void updateRGBPreviewGeometry();

    // 流程状态 Overlay（显示在 glView 右上角）
    QLabel*  statusOverlayLabel  = nullptr;
    QTimer*  statusBlinkTimer    = nullptr;
    bool     statusBlinkVisible  = true;   // 圆点当前是否可见（用于闪烁）
    void     updateStatusOverlay();
    void     applyStatusOverlayText(const QString& text, const QString& dotColor);

    QMessageBox* countdownDialog = nullptr;
    QTimer* countdownTimer = nullptr;
    int countdownSeconds = 5;
    QString currentCountdownMessage;
    bool autoModeManualSelection = false;  // 自动模式下的手动选择标志
    bool isRunning = false;
    bool waitMeshBeforeGrinding = false;  // 选择区域完成后等待机器人加载mesh


    void showCountdownDialog(const QString& title, const QString& message);
    void showSelectionChoiceDialog(const QString& errorMessage = "");
    void updateCountdownDialog();
    void proceedToNextStep();
    void cancelAutoFlow();
    void proceedToAutoSelection();
    void proceedToManualSelection();
    void handleRotationAndContinue();  // 处理旋转并继续循环
    void startBreathing(QPushButton *btn);
    void stopBreathing(QPushButton *btn);
    void stopAllBreathing();

    FlowStage currentAutoFlowStage = FlowStage::IDLE;
    FlowStage currentMaunalFlowStage = FlowStage::IDLE;

#if VERSION_2_6_3
    bool m_forceFlowUnlocked = false;  // 解锁流程标志：true时跳过状态机，所有流程按钮强制可用
#endif
    bool autoEnabled = true;   //默认为自动模式
    int currentGrindCount = 0;  // 当前已完成的打磨次数
    bool isPaused = false;  // 流程是否暂停
    bool needCalibrationRestart = false;  // 标定完成后是否需要重启流程

    QDateTime polishStartTime;  // 本次打磨开始时间（用于累计打磨时长）
    QTimer* polishDurationTimer = nullptr;  // 打磨过程中实时监测定时器
    int discChangeContinueCount = 0;        // "继续打磨"已点击次数（最多4次）
    static const int MAX_CONTINUE_COUNT = 4;       // 最大继续打磨次数
    static const int CONTINUE_REMIND_INTERVAL = 1800; // 继续打磨后再次提醒间隔（秒）= 30分钟
    int nextDiscChangeCheckTime = 0;        // 下次触发换盘提醒的累计时长阈值
    bool waitingDiscChangeHoming = false;   // 等待换盘归位完成
    void checkPolishDuration();             // 打磨结束时累计时长
    void onPolishDurationTimerTick();       // 定时器回调：实时检查是否需要换盘
    void showDiscChangeTipAndRestart();     // 显示换盘操作提示并重启流程


    WorkpieceInfo wpinfo;
    int m_head = 1;
    int m_face = 1;
    bool m_isNew = true;
    bool hasRotatedSinceLastGrind = false;  // 上次打磨后是否翻转过

    float m_carMove = 0.0f;   // 小车参考移动距离（米）
    QString m_fixY;           // Y范围限制（"y_min" 或 "y_max"）
    float m_facePolishingRate = 0.0f;  // 面部打磨进度

};


#endif // DASHBOARDPAGE_H


