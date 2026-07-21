#ifndef EIWEBSOCKET_H
#define EIWEBSOCKET_H

#include <QObject>
#include <QWebSocket>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTimer>
#include <QElapsedTimer>
#include <QThread>
#include <QHash>
#include <QVector>
#include <QVector3D>

#include "helper/common/eicommon.h"

/**
 * @brief ROS WebSocket 通信封装类
 * 管理 rosbridge_websocket 通信，提供发布/订阅接口
 */
class EiWebSocket : public QObject
{
    Q_OBJECT

public:
    explicit EiWebSocket(QObject *parent = nullptr);
    ~EiWebSocket();

    void connectToRos(const QString &url);
    void disconnectFromRos();

    void subscribeTopic(const QString &topic, const QString &type);
    void publishTopic(const QString &topic, const QJsonObject &msg);

    void advertiseTopic(const QString &topic, const QString &type);

private:
    void subscribeAllTopics();
    void advertiseAllTopics();

    void setParam(const QString &name, const QJsonValue &value);
    void setParam(const QString &name, const QString &value);
    void setParam(const QString &name, double value);
    void setParam(const QString &name, int value);
    void setParam(const QString &name, bool value);
    void getParam(const QString &name);

signals:
    void connected();
    void disconnected();
    void rosMessageReceived(const QString &topic, const QJsonObject &msg);
    void errorOccurred(const QString &error);
    void logMessage(const QString &msg, InfoLevel);
    void burningOverSig(const bool& flag);
    void sendRobotStatusSig(const RobotStatus& status);
    void sendGrinderStatusSig(const int& code);
    void sendForcControlStatusSig(const int& code);
    void sendCameraStandStatusSig(const int& code);
    void sendKukaRobotStatusSig(const bool& flag);
    void sendServiceResponseSig(const QString& paramName, const bool& flag);
    void sendGetParamResponseSig(const QString& paramName, const QString& value);
    void carMoveOverSig(const bool& flag);
    void motorRotationOverSig(const bool& flag);
    void robotHomingDoneNoContactSig(const bool& flag);
    void carMotorCalibrationOriginStatusSig(const bool& flag);
    void sendRobotErrCodeSig(const int& code);
    void sendMeshUploadFlagSig(const bool& flag);
    void robotHomingDoneSig(const bool& flag);

    // 新增的ROS话题信号
    void rotateMotorStatusSig(const int& status);           // 旋转电机状态
    void moveMotorStatusSig(const int& status);             // 移动电机状态
    void safeDoorStatusSig(const bool& isOpen);             // 安全门状态 (true-打开, false-关闭)
    void resetBtnStatusSig(const bool& isPressed);          // 复位按钮状态 (true-按下, false-松开)
    void polishingRateSig(const float& rate);               // 打磨进度
    void facePolishingRateSig(const float& rate);           // 面部打磨进度

public slots:
    void start();
    void connectToWebsocketSlot(bool flag);

    void recvMeshFileSlot(const QString& filename);
    void recvLineSpaceSlot(const double& value);
    void recvPointSpaceSlot(const double& value);
    void recvMinHoleSizeSlot(const double& value);
    void recvGratingDirectionSlot(const double& value);
    void recvToolToSurfaceOffsetSlot(const double& value);
    void recvEdgeRemoveValueSlot(const double& value);
    void recvEdgeLineRemoveValueSlot(const double& value);
    void recvRotationSpeedSlot(const double& value);
    void recvAlphaDegSlot(const double& value);
    void recvPolishPowerSlot(const double& value);
#if VERSION_2_6_2
    void recvGrindTcpSpeedSlot(const double& value);
    void recvTravelTcpSpeedSlot(const double& value);
#endif
    void recvJoint6LimitsSlot(const double& minVal, const double& maxVal);
    void recvGetAllParam();
    void recvNoetherParamsSlot(const NoetherParams& params);
    void recvDescartesParamsSlot(const DescartesParams& params);
    void recvDiskRadiusSlot(const float& value);
    void recvDiameterSlot(const float& value);
    void recvCurrentWorkpieceSlot(const WorkpieceInfo& info);  // 接收并发布工件信息

    // NoetherParams默认参数槽函数
    void recvJoinRasterStrategySlot(const int& value);
    void recvMinSegmentSizeSlot(const double& value);
    void recvSearchRadiusSlot(const double& value);

    // DescartesParams默认参数槽函数
    void recvPlanningGroupSlot(const QString& value);
    void recvPositionalToleranceSlot(const double& value);
    void recvPositionalToleranceIncSlot(const double& value);
    void recvRollOrientationToleranceSlot(const double& value);
    void recvPitchOrientationToleranceSlot(const double& value);
    void recvYawOrientationToleranceSlot(const double& value);
    void recvOrientationToleranceIncSlot(const double& value);
    void recvAvoidCollisionsSlot(const bool& value);
    void recvJumpThresholdSlot(const double& value);
    void recvEefStepSlot(const double& value);

    void recvCarMotorResetSlot(const bool& flag);  // 小车触发归0槽函数

private slots:
    void onConnected();
    void onDisconnected();
    void onTextMessageReceived(QString message);
    void onError(QAbstractSocket::SocketError error);


public:
    void select3DBoxPub(Ei3DBox box);

    void startPolishPub(bool flag);
    void robotHomingPub(bool flag);
    void robotStatusPub(bool flag);
    void carMovePub(double value);
    void carFineTuningPub(double value);
    void motorRotationPub(double value);
    void returnToZeroPub(int value);
    void calibrationModePub(bool flag);
    void discChangePub(bool flag);
    void handEyeCalibrationPub(bool flag);
#if VERSION_2_6_2
    void modbusDigitalOutputsPub(const QVector<bool>& outputs);
    void setModbusDigitalOutput(int index, bool value);
    void resetModbusDigitalOutputs();
#endif

private:
    QWebSocket *ws_;
    bool connected_;
    QString rosurl = "ws://127.0.0.1:9090";

    // ✅ 自动重连机制
    QTimer *reconnectTimer = nullptr;

    // 断开后静默等待计时（前10秒只显示等待日志，不打印重连尝试）
    QElapsedTimer disconnectElapsed;
    static constexpr int kReconnectQuietMs = 10000; // 10 秒静默期

    QHash<QString, QString> pendingRequests_;
    QHash<QString, QString> pendingGetRequests_;
#if VERSION_2_6_2
    QVector<bool> modbusDigitalOutputs_{QVector<bool>(16, false)};
#endif
};

#endif // EIWEBSOCKET_H
