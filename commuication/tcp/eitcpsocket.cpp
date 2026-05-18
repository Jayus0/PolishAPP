#include "eitcpsocket.h"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QDateTime>
#include <QAbstractSocket>

#include "helper/config/eijsonfile.h"

EiTCPSocket::EiTCPSocket(QObject *parent) : QObject(parent)
{
    reconnectTimer = new QTimer(this);
    reconnectTimer->setInterval(1000);
    reconnectTimer->setSingleShot(false);

    responseTimer = new QTimer(this);
    responseTimer->setSingleShot(true);
    connect(responseTimer, &QTimer::timeout, this, &EiTCPSocket::onResponseTimeout);

    connect(reconnectTimer, &QTimer::timeout, this, [this]() {
        if (socket->state() == QAbstractSocket::UnconnectedState && !currentHost.isEmpty()) {
            if (disconnectElapsed.elapsed() < kReconnectQuietMs) {
                // 静默期内：不打印任何日志，静默等待
                return;
            }
            qDebug() << "🔁 自动重连中..." << currentHost << currentPort;
            emit logMessage("🔁 自动重连中...", InfoLevel::INFO);
            connectToServer(currentHost, currentPort);
        }
    });
}

void EiTCPSocket::start()
{
    socket = new QTcpSocket();
    socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
//    socket->bind(QHostAddress::Any, 8899);

    connect(socket, &QTcpSocket::connected, this, &EiTCPSocket::onConnected);
    connect(socket, &QTcpSocket::readyRead, this, &EiTCPSocket::onReadyRead);
    connect(socket, &QTcpSocket::disconnected, this, &EiTCPSocket::onDisconnected);
    connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &EiTCPSocket::onError);
}

void EiTCPSocket::connectToServer(const QString &host, quint16 port)
{
    emit logMessage(QString("🔄 正在连接服务器 %1:%2...").arg(host).arg(port), InfoLevel::INFO);

    currentHost = host;
    currentPort = port;

    if (socket->state() != QAbstractSocket::UnconnectedState) {
        socket->abort();  // 🔧 清理上次状态
    }

    socket->connectToHost(host, port);
}

void EiTCPSocket::autoConnect()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    TcpConfig config = jsonfile->getTcpConfig();

    currentHost = config.ip;
    currentPort = config.port;

    disconnectElapsed.start(); // 首次启动时开始计时
    emit logMessage(QString("🟡 启动自动连接模式：%1:%2").arg(currentHost).arg(currentPort), InfoLevel::INFO);
    connectToServer(currentHost, currentPort);
    reconnectTimer->start();
}

void EiTCPSocket::tcpConnectSlot(const bool& flag)
{
    if (flag == true)
    {
        autoReconnectEnabled = true;
        autoConnect();
    }
    else if (flag == false)
    {
        autoReconnectEnabled = false;
        reconnectTimer->stop();
        // 主动断开当前连接并清理
        if (socket->state() != QAbstractSocket::UnconnectedState) {
            socket->disconnectFromHost();
            if (socket->state() != QAbstractSocket::UnconnectedState) {
                socket->abort();
            }
        }
        pendingRequest = RequestType::None;
        emit disconnected();
    }
}

void EiTCPSocket::sendTakePhoto(const TakePhotoType& type) {
    this->type = type;
    pendingRequest = RequestType::Capture;
    ConfigJsonFile* cfg = ConfigJsonFile::getInstance();
    int timeout = cfg->getCameraCaptureTimeOut();

    const QByteArray command = (type == STARTTAKE) ? QByteArray("take_photo_before")
                                                    : QByteArray("take_photo_after");

    if (sendCommand(command)) {
        QString waitMsg = (timeout > 0) ? ("waiting " + QString::number(timeout) + "s") : "waiting indefinitely";
        emit logMessage("📤 已向服务端发送命令：" + QString::fromUtf8(command) + ", " + waitMsg, InfoLevel::INFO);
        if (timeout > 0) {
            responseTimer->start(timeout * 1000); // assuming seconds
        }
    } else {
        pendingRequest = RequestType::None;
    }
}

void EiTCPSocket::recvCameraWarmSlot()
{
    pendingRequest = RequestType::Warmup;
    ConfigJsonFile* cfg = ConfigJsonFile::getInstance();
    int timeout = cfg->getCameraWarmTimeOut();

    if (sendCommand("camera_warm")) {
        QString waitMsg = (timeout > 0) ? ("waiting " + QString::number(timeout) + "s") : "waiting indefinitely";
        emit logMessage("📤 已向服务端发送命令：camera_warm, " + waitMsg, InfoLevel::INFO);
        if (timeout > 0) {
            responseTimer->start(timeout * 1000);
        }
    } else {
        pendingRequest = RequestType::None;
    }
}

void EiTCPSocket::recvCalibrationSlot()
{
    pendingRequest = RequestType::Calibration;
    ConfigJsonFile* cfg = ConfigJsonFile::getInstance();
    int timeout = cfg->getCameraCalibrationTimeOut();

    if (sendCommand("calibration")) {
        QString waitMsg = (timeout > 0) ? ("waiting " + QString::number(timeout) + "s") : "waiting indefinitely";
        emit logMessage("📤 已向服务端发送命令：calibration, " + waitMsg, InfoLevel::INFO);
        if (timeout > 0) {
            responseTimer->start(timeout * 1000);
        }
    } else {
        pendingRequest = RequestType::None;
    }
}

void EiTCPSocket::recvDetRadiusSlot()
{
    pendingRequest = RequestType::DetRadius;
    ConfigJsonFile* cfg = ConfigJsonFile::getInstance();
    int timeout = cfg->getCameraCalibrationTimeOut();  // 使用标定超时作为参考

    if (sendCommand("det_radius")) {
        QString waitMsg = (timeout > 0) ? ("waiting " + QString::number(timeout) + "s") : "waiting indefinitely";
        emit logMessage("📤 已向服务端发送命令：det_radius, " + waitMsg, InfoLevel::INFO);
        if (timeout > 0) {
            responseTimer->start(timeout * 1000);
        }
    } else {
        pendingRequest = RequestType::None;
    }
}

void EiTCPSocket::onConnected()
{
    emit logMessage("✅ 已连接服务器", InfoLevel::INFO);
    emit connected();
    reconnectTimer->stop();  // 停止自动重连
}

void EiTCPSocket::onDisconnected()
{
    emit logMessage("❌ 服务器断开连接，10秒后自动重连...", InfoLevel::ERROR);
    emit disconnected();
    disconnectElapsed.restart(); // 每次断开重新计时，重置10秒静默期

    if (receivingFile || !headerBuffer.isEmpty()) {
        resetFileTransferState();
    }

    if (pendingRequest != RequestType::None) {
        responseTimer->stop();
        pendingRequest = RequestType::None;
        emit logMessage("❌ Request cancelled due to disconnection", InfoLevel::ERROR);
    }

    // 电源仍开启时才继续自动重连
    if (autoReconnectEnabled)
        reconnectTimer->start();
}

void EiTCPSocket::onError(QAbstractSocket::SocketError socketError)
{
    Q_UNUSED(socketError);
    QString errorDetail;

    switch (socket->error()) {
        case QAbstractSocket::ConnectionRefusedError:
            errorDetail = "连接被拒绝 - 服务器可能未启动";
            break;
        case QAbstractSocket::RemoteHostClosedError:
            errorDetail = "远程主机关闭连接";
            break;
        case QAbstractSocket::HostNotFoundError:
            errorDetail = "找不到服务器主机";
            break;
        case QAbstractSocket::SocketTimeoutError:
            errorDetail = "连接超时";
            break;
        case QAbstractSocket::NetworkError:
            errorDetail = "网络错误";
            break;
        default:
            errorDetail = socket->errorString();
            break;
    }

    emit logMessage("❌ 连接错误: " + errorDetail, InfoLevel::ERROR);

    // 🔁 如果当前未连接，自动启动定时重连
    if (autoReconnectEnabled && socket->state() == QAbstractSocket::UnconnectedState)
        reconnectTimer->start();
}

void EiTCPSocket::onReadyRead()
{
    QByteArray data = socket->readAll();

    if (receivingFile) {
        // 计算还需要接收的字节数
        qint64 remainingBytes = fileSize - receivedBytes;
        qint64 bytesToWrite = qMin((qint64)data.size(), remainingBytes);

        // 只写入需要的字节数到文件
        if (bytesToWrite > 0) {
            file.write(data.left(bytesToWrite));
            receivedBytes += bytesToWrite;
            emit fileProgress(receivedBytes, fileSize);
        }

        // 如果还有剩余数据（超出fileSize的部分），加入headerBuffer等待解析
        if (bytesToWrite < data.size()) {
            headerBuffer.append(data.mid(bytesToWrite));
        }

        // 文件接收完成
        if (receivedBytes >= fileSize) {
            const QString absPath = QFileInfo(file.fileName()).absoluteFilePath();
            bool wasRgb = receivingRgb;
            resetFileTransferState(false);  // 设置receivingFile=false，保留headerBuffer
            emit logMessage(QString("✅ 文件接收完成，保存至：%1").arg(absPath), InfoLevel::INFO);
            if (wasRgb) {
                emit showRGBImageSig(absPath, this->type);
            } else {
                emit showMeshSig(absPath, this->type, true);
            }
            // 继续解析headerBuffer中的数据（DEFAULT_BOX等），但不再追加data
        } else {
            // 文件还没接收完，return等待更多数据
            return;
        }
    } else {
        // 只有在不接收文件时才追加新数据
        headerBuffer.append(data);
    }

    while (true) {
        int newlineIndex = headerBuffer.indexOf('\n');
        if (newlineIndex == -1)
            break;

        QByteArray header = headerBuffer.left(newlineIndex);
        headerBuffer.remove(0, newlineIndex + 1);

        if (header.startsWith("PLYFILE:")) {
            // 处理文件接收，即使 pendingRequest 状态可能已改变（如超时）
            if (pendingRequest == RequestType::Capture) {
                responseTimer->stop();
            }
            responseTimer->stop();
            pendingRequest = RequestType::None;

            QList<QByteArray> parts = header.split(':');


            // 正常文件接收：PLYFILE:{size}:{filename}
            if (parts.size() >= 3) {
                fileSize = parts[1].toLongLong();
                QString rawName = QString::fromUtf8(parts[2]).trimmed();
                QString fileName = QFileInfo(rawName).fileName();
                fileName.replace(QRegExp(R"([\\/:\*\?"<>|])"), "_");

                currentMeshBaseName = QDateTime::currentDateTime().toString("yyyy_MM_dd_HH_mm_ss");
                fileName = currentMeshBaseName + ".ply";
                QDir dir(ConfigJsonFile::getInstance()->getFileSaveDir());
                if (!dir.exists() && !dir.mkpath(".")) {
                    emit logMessage(QString("❌ 无法创建文件保存目录：%1").arg(dir.absolutePath()), InfoLevel::ERROR);
                    receivingFile = true;
                    receivingRgb = false;
                    receivedBytes = 0;
                    continue;
                }

                QString fullPath = dir.filePath(fileName);
                if (QFile::exists(fullPath)) {
                    emit logMessage(QString("⚠️ 文件已存在，将覆盖：%1").arg(fullPath), InfoLevel::WARNING);
                    QFile::remove(fullPath);  // 删除旧文件
                }

                file.setFileName(fullPath);
                if (!file.open(QIODevice::WriteOnly)) {
                    emit logMessage("❌ 无法创建文件：" + file.errorString(), InfoLevel::ERROR);
                    // 文件创建失败，但仍需处理后续数据，设置标志跳过文件接收
                    receivingFile = true;  // 临时设为true以便跳过文件数据
                    receivingRgb = false;
                    receivedBytes = 0;
                    // 实际不写入文件，只是消耗掉fileSize字节
                    continue;
                }

                receivingFile = true;
                receivingRgb = false;
                receivedBytes = 0;

                emit logMessage(QString("📥 开始接收文件：%1 (大小 %2 bytes)").arg(fileName).arg(fileSize), InfoLevel::INFO);

                // 处理headerBuffer中可能已有的文件数据
                if (!headerBuffer.isEmpty()) {
                    qint64 bytesToWrite = qMin((qint64)headerBuffer.size(), fileSize);
                    file.write(headerBuffer.left(bytesToWrite));
                    receivedBytes += bytesToWrite;
                    emit fileProgress(receivedBytes, fileSize);
                    // 只移除写入文件的部分，保留可能的后续协议数据
                    headerBuffer.remove(0, bytesToWrite);
                }

                if (receivedBytes >= fileSize) {
                    const QString absPath = QFileInfo(file.fileName()).absoluteFilePath();
                    bool wasRgb = receivingRgb;
                    resetFileTransferState(false);
                    emit logMessage(QString("✅ 文件接收完成，保存至：%1").arg(absPath), InfoLevel::INFO);
                    if (wasRgb) {
                        emit showRGBImageSig(absPath, this->type);
                    } else {
                        emit showMeshSig(absPath, this->type, true);
                    }
                }
            } else {
                emit logMessage("⚠️ 文件头格式错误：" + QString::fromUtf8(header), InfoLevel::ERROR);
            }
        }
        else if (header.startsWith("Reconstruction:")){
            QByteArray valuePart = header.mid(header.indexOf(':') + 1);

            QString valueStr = QString::fromUtf8(valuePart).trimmed().toLower();

            if (valueStr == "false") {
                emit logMessage("❌ 服务端通知：文件生成失败", InfoLevel::ERROR);
                // 发送信号通知UI文件接收失败，success=false
                emit showMeshSig("", this->type, false);
                continue;
            }
        }
        else if (header.startsWith("CameraErr:")){
            if (pendingRequest != RequestType::None) {
                responseTimer->stop();
                pendingRequest = RequestType::None;
            }
            // 格式：CameraErr:<int>
            QList<QByteArray> parts = header.split(':');
            if (parts.size() >= 2) {
                bool okNum = false;
                int errCode = QString::fromUtf8(parts[1]).trimmed().toInt(&okNum);
                if (okNum) {
                    emit sendCameraErrCode(errCode);
                } else {
                    emit logMessage(QString("⚠️ 相机错误码解析失败：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
                }
            } else {
                emit logMessage(QString("⚠️ 相机错误消息格式错误：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
            }
        }
        else if (header.startsWith("CameraWarm:")) {
//            if (pendingRequest != RequestType::Warmup) {
//                emit logMessage("⚠️ Ignored unexpected CameraWarm header", InfoLevel::WARNING);
//                continue;
//            }
            // 处理预热响应，即使 pendingRequest 状态可能已改变（如超时）
            if (pendingRequest == RequestType::Warmup) {
                responseTimer->stop();
            }
            responseTimer->stop();
            pendingRequest = RequestType::None;
            QByteArray valuePart = header.mid(header.indexOf(':') + 1);

            QString valueStr = QString::fromUtf8(valuePart).trimmed().toLower();
            if (valueStr.isEmpty()) {
                emit logMessage(QString("⚠️ 相机预热消息格式错误：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
                continue;
            }

            bool warmOk;
            if (valueStr == "true") {
                warmOk = true;
            } else if (valueStr == "false") {
                warmOk = false;
            } else {
                emit logMessage(QString("⚠️ 相机预热状态解析失败（需要 Bool 值）：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
                continue;
            }
            emit sendCameraWarmValueSig(warmOk);

        }
        else if (header.startsWith("Calibration:")) {
//            if (pendingRequest != RequestType::Calibration) {
//                emit logMessage("⚠️ Ignored unexpected Calibration header", InfoLevel::WARNING);
//                continue;
//            }
            // 处理标定响应，即使 pendingRequest 状态可能已改变（如超时）
            if (pendingRequest == RequestType::Calibration) {
                responseTimer->stop();
            }
            responseTimer->stop();
            pendingRequest = RequestType::None;

            QByteArray valuePart = header.mid(header.indexOf(':') + 1);

            QString valueStr = QString::fromUtf8(valuePart).trimmed().toLower();
            if (valueStr.isEmpty()) {
                emit logMessage(QString("⚠️ 相机预热消息格式错误：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
                continue;
            }
            qDebug()<<"valueStr: "<<valueStr;
            bool calibrateOk;
            if (valueStr == "true") {
                calibrateOk = true;
            } else if (valueStr == "false") {
                calibrateOk = false;
            } else {
                emit logMessage(QString("⚠️ 相机预热状态解析失败（需要 Bool 值）：%1").arg(QString::fromUtf8(header)), InfoLevel::ERROR);
                continue;
            }
            emit sendCalibrationSig(calibrateOk);

            emit logMessage(
                QString("🔥 相机标定状态：%1").arg(calibrateOk ? "已完成" : "未完成"),
                calibrateOk ? InfoLevel::INFO : InfoLevel::WARNING);
        }
        else if (header.startsWith("DetRadius:")) {
            // 如果这是一次有响应期望的请求，可在此统一清理状态
            if (pendingRequest != RequestType::None) {
                responseTimer->stop();
                pendingRequest = RequestType::None;
            }
            bool s = false;
            bool nc = false;
            float r = 0.000;
            // 解析 DetRadius
            QString valueStr = QString::fromUtf8(header.mid(header.indexOf(':') + 1)).trimmed().toLower();

            if (valueStr.isEmpty()) {
                emit logMessage("⚠️ 半径检测消息为空", InfoLevel::ERROR);
            } else if (valueStr == "false") {
                s = false;
            } else {
                s = true;
                // 成功分支：解析浮点数
                bool ok = false;
                double radius = valueStr.toDouble(&ok);
                if (ok) {
                    r = radius;
                } else {
                    emit logMessage(QString("⚠️ 半径值解析失败：%1").arg(valueStr), InfoLevel::ERROR);
                }
            }

            // 检查 headerBuffer 中是否紧跟着 NeedCalib 行
            int needCalibIndex = headerBuffer.indexOf("NeedCalib:");
            if (needCalibIndex != -1) {
                int newlineIndex = headerBuffer.indexOf('\n', needCalibIndex);
                QByteArray needCalibHeader;
                if (newlineIndex != -1) {
                    needCalibHeader = headerBuffer.mid(needCalibIndex, newlineIndex - needCalibIndex);
                    headerBuffer.remove(needCalibIndex, newlineIndex - needCalibIndex + 1);
                } else {
                    needCalibHeader = headerBuffer.mid(needCalibIndex);
                    headerBuffer.remove(needCalibIndex, headerBuffer.size() - needCalibIndex);
                }

                QString calibValueStr = QString::fromUtf8(needCalibHeader.mid(needCalibHeader.indexOf(':') + 1)).trimmed().toLower();
                if (calibValueStr == "true") {
                    nc = true;
                } else if (calibValueStr == "false") {
                    nc = false;
                } else {
                    emit logMessage(QString("⚠️ NeedCalib 值解析失败：%1").arg(calibValueStr), InfoLevel::ERROR);
                }
            } else {
                emit logMessage("未找到 NeedCalib 字段，默认为 false", InfoLevel::WARNING);
            }

            emit sendRadiusDetectResult(s, r, nc);

        }
        else if (header.startsWith("DEFAULT_BOX:")) {
            // DEFAULT_BOX 是第一个数据，解析完后主动查找 POINTS/DIAMETER/CAR_MOVE/FIX_Y，一起发送
            // 服务端发送顺序：DEFAULT_BOX → POINTS → DIAMETER → CAR_MOVE → FIX_Y

            // ========== 0. 先检查各字段数据是否完整 ==========
            // 防止 TCP 拆包导致数据不完整时强行解析
            int pointsIndex = headerBuffer.indexOf("POINTS:");
            int diameterIndex = headerBuffer.indexOf("DIAMETER:");
            int carMoveIndex = headerBuffer.indexOf("CAR_MOVE:");
            int fixYIndex = headerBuffer.indexOf("FIX_Y:");

            // 检查 POINTS 是否完整（存在且有换行符）
            if (pointsIndex != -1) {
                int pointsNewlineIndex = headerBuffer.indexOf('\n', pointsIndex);
                if (pointsNewlineIndex == -1) {
                    headerBuffer.prepend(header + '\n');
                    break;
                }
            }

            // 检查 DIAMETER 是否完整（存在且有换行符）
            if (diameterIndex != -1) {
                int diameterNewlineIndex = headerBuffer.indexOf('\n', diameterIndex);
                if (diameterNewlineIndex == -1) {
                    headerBuffer.prepend(header + '\n');
                    break;
                }
            }

            // 检查 CAR_MOVE 是否完整（存在且有换行符）
            if (carMoveIndex != -1) {
                int carMoveNewlineIndex = headerBuffer.indexOf('\n', carMoveIndex);
                if (carMoveNewlineIndex == -1) {
                    headerBuffer.prepend(header + '\n');
                    break;
                }
            }

            // 检查 FIX_Y 是否完整（存在且有换行符）
            if (fixYIndex != -1) {
                int fixYNewlineIndex = headerBuffer.indexOf('\n', fixYIndex);
                if (fixYNewlineIndex == -1) {
                    headerBuffer.prepend(header + '\n');
                    break;
                }
            }

            // ========== 1. 解析 DEFAULT_BOX（当前 header）==========
            Ei3DBox box;
            bool hasBox = false;
            QList<QByteArray> boxParts = header.split(':');
            if (boxParts.size() >= 7) {
                bool ok = true;
                box.x_min = QString::fromUtf8(boxParts[1]).trimmed().toDouble(&ok);
                if (ok) box.x_max = QString::fromUtf8(boxParts[2]).trimmed().toDouble(&ok);
                if (ok) box.y_min = QString::fromUtf8(boxParts[3]).trimmed().toDouble(&ok);
                if (ok) box.y_max = QString::fromUtf8(boxParts[4]).trimmed().toDouble(&ok);
                if (ok) box.z_min = QString::fromUtf8(boxParts[5]).trimmed().toDouble(&ok);
                if (ok) box.z_max = QString::fromUtf8(boxParts[6]).trimmed().toDouble(&ok);
                if (ok) {
                    hasBox = true;
                } else {
                    emit logMessage("⚠️ 默认边界框数据解析失败：" + QString::fromUtf8(header), InfoLevel::ERROR);
                }
            } else {
                emit logMessage("⚠️ 默认边界框格式错误：" + QString::fromUtf8(header), InfoLevel::ERROR);
            }

            // ========== 2. 主动查找并解析 POINTS ==========
            QVector<QVector3D> points;
            bool hasPoints = false;
            // 重新获取 pointsIndex（因为上面只是检查，没有修改 headerBuffer）
            pointsIndex = headerBuffer.indexOf("POINTS:");
            if (pointsIndex != -1) {
                int pointsNewlineIndex = headerBuffer.indexOf('\n', pointsIndex);
                QByteArray pointsHeader;
                // 此时数据已确认完整，可以安全解析
                pointsHeader = headerBuffer.mid(pointsIndex, pointsNewlineIndex - pointsIndex);
                headerBuffer.remove(pointsIndex, pointsNewlineIndex - pointsIndex + 1);

                // 解析点集
                QByteArray pointsData = pointsHeader.mid(pointsHeader.indexOf(':') + 1);
                QList<QByteArray> pointStrings = pointsData.split(':');
                bool parseError = false;

                for (const QByteArray& pointStr : pointStrings) {
                    QString str = QString::fromUtf8(pointStr).trimmed();
                    if (str.isEmpty()) continue;

                    if (str.startsWith('{')) str = str.mid(1);
                    if (str.endsWith('}')) str = str.left(str.length() - 1);
                    str = str.trimmed();
                    if (str.isEmpty()) continue;

                    QStringList coords = str.split(',');
                    if (coords.size() == 3) {
                        bool okX, okY, okZ;
                        float x = coords[0].trimmed().toFloat(&okX);
                        float y = coords[1].trimmed().toFloat(&okY);
                        float z = coords[2].trimmed().toFloat(&okZ);
                        if (okX && okY && okZ) {
                            points.append(QVector3D(x, y, z));
                        } else {
                            parseError = true;
                            emit logMessage("⚠️ 点坐标解析失败：" + str, InfoLevel::ERROR);
                            break;
                        }
                    } else {
                        parseError = true;
                        emit logMessage("⚠️ 点格式错误（需要3个坐标）：" + str, InfoLevel::ERROR);
                        break;
                    }
                }

                if (!parseError && !points.isEmpty()) {
                    hasPoints = true;
                }
            } else {
                emit logMessage("⚠️ 未找到 POINTS 字段", InfoLevel::WARNING);
            }

            // ========== 3. 主动查找并解析 DIAMETER ==========
            float diameter = 0, centerX = 0, centerY = 0, centerZ = 0;
            bool hasDiameter = false;
            // 重新获取 diameterIndex
            diameterIndex = headerBuffer.indexOf("DIAMETER:");
            if (diameterIndex != -1) {
                int diameterNewlineIndex = headerBuffer.indexOf('\n', diameterIndex);
                QByteArray diameterHeader;
                // 此时数据已确认完整，可以安全解析
                diameterHeader = headerBuffer.mid(diameterIndex, diameterNewlineIndex - diameterIndex);
                headerBuffer.remove(diameterIndex, diameterNewlineIndex - diameterIndex + 1);

                // 解析直径
                QByteArray valuePart = diameterHeader.mid(diameterHeader.indexOf(':') + 1);
                QString valueStr = QString::fromUtf8(valuePart).trimmed();
                if (!valueStr.isEmpty()) {
                    QStringList values = valueStr.split(',');
                    if (values.size() == 4) {
                        bool okD, okX, okY, okZ;
                        diameter = values[0].trimmed().toDouble(&okD);
                        centerX = values[1].trimmed().toDouble(&okX);
                        centerY = values[2].trimmed().toDouble(&okY);
                        centerZ = values[3].trimmed().toDouble(&okZ);
                        if (okD && okX && okY && okZ) {
                            hasDiameter = true;
                        } else {
                            emit logMessage("⚠️ 直径数据解析失败：" + QString::fromUtf8(diameterHeader), InfoLevel::ERROR);
                        }
                    } else {
                        emit logMessage("⚠️ 直径数据格式错误：" + QString::fromUtf8(diameterHeader), InfoLevel::ERROR);
                    }
                }
            } else {
                emit logMessage("⚠️ 未找到 DIAMETER 字段", InfoLevel::WARNING);
            }

            // ========== 4. 主动查找并解析 CAR_MOVE ==========
            float carMove = 0.0f;
            carMoveIndex = headerBuffer.indexOf("CAR_MOVE:");
            if (carMoveIndex != -1) {
                int carMoveNewlineIndex = headerBuffer.indexOf('\n', carMoveIndex);
                QByteArray carMoveHeader = headerBuffer.mid(carMoveIndex, carMoveNewlineIndex - carMoveIndex);
                headerBuffer.remove(carMoveIndex, carMoveNewlineIndex - carMoveIndex + 1);

                QByteArray valuePart = carMoveHeader.mid(carMoveHeader.indexOf(':') + 1);
                bool ok = false;
                carMove = QString::fromUtf8(valuePart).trimmed().toFloat(&ok);
                if (!ok) {
                    emit logMessage("⚠️ CAR_MOVE 数据解析失败：" + QString::fromUtf8(carMoveHeader), InfoLevel::ERROR);
                }
            } else {
                emit logMessage("⚠️ 未找到 CAR_MOVE 字段", InfoLevel::WARNING);
            }

            // ========== 5. 主动查找并解析 FIX_Y ==========
            QString fixY;
            fixYIndex = headerBuffer.indexOf("FIX_Y:");
            if (fixYIndex != -1) {
                int fixYNewlineIndex = headerBuffer.indexOf('\n', fixYIndex);
                QByteArray fixYHeader = headerBuffer.mid(fixYIndex, fixYNewlineIndex - fixYIndex);
                headerBuffer.remove(fixYIndex, fixYNewlineIndex - fixYIndex + 1);

                QByteArray valuePart = fixYHeader.mid(fixYHeader.indexOf(':') + 1);
                fixY = QString::fromUtf8(valuePart).trimmed();
                if (fixY.isEmpty()) {
                    emit logMessage("⚠️ FIX_Y 数据为空", InfoLevel::WARNING);
                }
            } else {
                emit logMessage("⚠️ 未找到 FIX_Y 字段", InfoLevel::WARNING);
            }

            // ========== 6. 统一发送所有数据 ==========
            emit sendMeshInfoSig(box, points, diameter, centerX, centerY, centerZ, carMove, fixY);
        }
        else if (header.startsWith("RGB_IMAGE:")) {
            QList<QByteArray> parts = header.split(':');
            if (parts.size() >= 3) {
                qint64 rgbSize = parts[1].toLongLong();
                QString rawName = QString::fromUtf8(parts[2]).trimmed();
                QString ext = QFileInfo(rawName).suffix();
                if (ext.isEmpty()) ext = "jpg";

                QString rgbFileName = currentMeshBaseName + "." + ext;
                QDir dir(ConfigJsonFile::getInstance()->getFileSaveDir());
                if (!dir.exists() && !dir.mkpath(".")) {
                    emit logMessage(QString("❌ 无法创建RGB图像保存目录：%1").arg(dir.absolutePath()), InfoLevel::ERROR);
                    receivingFile = true;
                    receivingRgb = true;
                    fileSize = rgbSize;
                    receivedBytes = 0;
                    continue;
                }

                QString fullPath = dir.filePath(rgbFileName);
                if (QFile::exists(fullPath)) {
                    QFile::remove(fullPath);
                }

                file.setFileName(fullPath);
                if (!file.open(QIODevice::WriteOnly)) {
                    emit logMessage("❌ 无法创建RGB图像文件：" + file.errorString(), InfoLevel::ERROR);
                    receivingFile = true;
                    receivingRgb = true;
                    fileSize = rgbSize;
                    receivedBytes = 0;
                    continue;
                }

                receivingFile = true;
                receivingRgb = true;
                fileSize = rgbSize;
                receivedBytes = 0;

                emit logMessage(QString("📥 开始接收RGB图像：%1 (大小 %2 bytes)").arg(rgbFileName).arg(rgbSize), InfoLevel::INFO);

                if (!headerBuffer.isEmpty()) {
                    qint64 bytesToWrite = qMin((qint64)headerBuffer.size(), fileSize);
                    file.write(headerBuffer.left(bytesToWrite));
                    receivedBytes += bytesToWrite;
                    emit fileProgress(receivedBytes, fileSize);
                    headerBuffer.remove(0, bytesToWrite);
                }

                if (receivedBytes >= fileSize) {
                    const QString absPath = QFileInfo(file.fileName()).absoluteFilePath();
                    resetFileTransferState(false);
                    emit logMessage(QString("✅ RGB图像接收完成，保存至：%1").arg(absPath), InfoLevel::INFO);
                    emit showRGBImageSig(absPath, this->type);
                }
            } else {
                emit logMessage("⚠️ RGB图像头格式错误：" + QString::fromUtf8(header), InfoLevel::ERROR);
            }
        }
    }
}

bool EiTCPSocket::sendCommand(const QByteArray& command, bool allowDuringTransfer)
{
    if (socket->state() != QAbstractSocket::ConnectedState) {
        emit logMessage("⚠️ 未连接服务器", InfoLevel::ERROR);
        return false;
    }

    if (!allowDuringTransfer && receivingFile) {
        emit logMessage("⚠️ 正在接收文件，命令暂未发送以避免中断传输", InfoLevel::WARNING);
        return false;
    }

    QByteArray payload = command;
    if (!payload.endsWith('\n')) {
        payload.append('\n');
    }

    qint64 bytesWritten = socket->write(payload);
    if (bytesWritten == -1) {
        emit logMessage(QString("❌ 命令发送失败: %1").arg(socket->errorString()), InfoLevel::ERROR);
        return false;
    }

    if (!socket->waitForBytesWritten(1000)) {
        emit logMessage("⚠️ 命令发送超时（未确认是否写入成功）", InfoLevel::WARNING);
    }

    return true;
}

void EiTCPSocket::resetFileTransferState(bool clearBuffer)
{
    if (file.isOpen()) {
        file.close();
    }
    receivingFile = false;
    receivingRgb = false;
    fileSize = 0;
    receivedBytes = 0;
    if (clearBuffer) {
        headerBuffer.clear();
    }
}

void EiTCPSocket::onResponseTimeout() {
    if (pendingRequest == RequestType::None) return;

    QString typeStr;
    switch (pendingRequest) {
    case RequestType::Capture:
        typeStr = "take_photo";
        break;
    case RequestType::Warmup:
        typeStr = "camera_warm";
        break;
    case RequestType::Calibration:
        typeStr = "calibration";
        break;
    default:
        return;
    }
    emit sendTimeOutErr(pendingRequest);
    emit logMessage("❌ Timeout waiting for response to " + typeStr, InfoLevel::ERROR);
    pendingRequest = RequestType::None;
}
