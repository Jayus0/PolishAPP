#ifndef EITCPSOCKET_H
#define EITCPSOCKET_H

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QFile>
#include <QVector>
#include <QVector3D>
#include <QElapsedTimer>
#include "helper/common/eicommon.h"
#include <QThread>

class EiTCPSocket : public QObject
{
    Q_OBJECT
public:
    explicit EiTCPSocket(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port);
    void autoConnect();  // ✅ 新增：智能自动连接
    QTcpSocket* getSocket() const { return socket; }

signals:
    void connected();
    void disconnected();
    void logMessage(const QString &msg, InfoLevel);
    void fileProgress(const qint64& bytesReceived, const qint64 &totalBytes);
    void showMeshSig(const QString &fileName, const TakePhotoType& type, const bool& success);
    void sendCameraErrCode(const int& code);
    void sendCameraWarmValueSig(const bool& flag);
    void sendCalibrationSig(const bool& flag);

    void sendTimeOutErr(const RequestType& type);

    void sendRadiusDetectResult(bool success, float radius, bool needCalib);

    // 发送相机额外数据
    void sendMeshInfoSig(const Ei3DBox& box, const QVector<QVector3D>& points, float diameter, float x, float y, float z, float carMove, const QString& fixY);
    void sendDefaultBoxSig(const Ei3DBox& box);
    void sendPointsSig(const QVector<QVector3D>& points);
    void sendDiameterSig(float diameter, float x, float y, float z);

    // RGB图像接收完成
    void showRGBImageSig(const QString& path, const TakePhotoType& type);


private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onError(QAbstractSocket::SocketError socketError);
    void onResponseTimeout();

public slots:
    void start();
    void tcpConnectSlot(const bool& flag);
    void sendTakePhoto(const TakePhotoType& type);
    void recvCameraWarmSlot();
    void recvCalibrationSlot();
    void recvDetRadiusSlot();

private:
    bool sendCommand(const QByteArray& command, bool allowDuringTransfer = false);
    void resetFileTransferState(bool clearBuffer = true);


private:
    QTcpSocket *socket;
    QByteArray headerBuffer;
    QFile file;
    bool receivingFile = false;
    bool receivingRgb = false;
    QString currentMeshBaseName;
    qint64 fileSize = 0;
    qint64 receivedBytes = 0;

    // ✅ 自动重连机制
    QTimer *reconnectTimer = nullptr;
    QString currentHost;
    quint16 currentPort = 0;

    // 断开后静默等待计时（前10秒只显示等待日志，不打印重连尝试）
    QElapsedTimer disconnectElapsed;
    static constexpr int kReconnectQuietMs = 10000; // 10 秒静默期

    TakePhotoType type;

    // 控制是否允许自动重连（由电源键控制）
    bool autoReconnectEnabled = false;

//    QTimer *heartbeatTimer = nullptr;

    RequestType pendingRequest = RequestType::None;
    QTimer *responseTimer = nullptr;

};

#endif // EITCPSOCKET_H
