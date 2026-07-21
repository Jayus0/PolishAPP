#include "eiwebsocket.h"
#include <QDebug>
#include <sstream>

#include "helper/config/eijsonfile.h"

EiWebSocket::EiWebSocket(QObject *parent)
    : QObject(parent),
      connected_(false)
{
    reconnectTimer = new QTimer(this);
    reconnectTimer->setInterval(1000);
    reconnectTimer->setSingleShot(false);

    connect(reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!connected_) {
            if (disconnectElapsed.elapsed() < kReconnectQuietMs) {
                // 静默期内：不打印任何日志，静默等待
                return;
            }
            emit logMessage("🔁 websocket: 自动重连中...", InfoLevel::INFO);
            connectToRos(rosurl);
        }
    });
}

EiWebSocket::~EiWebSocket()
{
    disconnectFromRos();
    if (ws_)
        delete ws_;
}

void EiWebSocket::start()
{
    ws_ = new QWebSocket();
    connect(ws_, &QWebSocket::connected, this, &EiWebSocket::onConnected);
    connect(ws_, &QWebSocket::disconnected, this, &EiWebSocket::onDisconnected);
    connect(ws_, &QWebSocket::textMessageReceived, this, &EiWebSocket::onTextMessageReceived);
    connect(ws_, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onError(QAbstractSocket::SocketError)));
}

void EiWebSocket::connectToRos(const QString &url)
{
    qDebug() << "Connecting to rosbridge at:" << url;
    emit logMessage("开始连接机器人...", InfoLevel::INFO);
    ws_->open(QUrl(url));
}

void EiWebSocket::disconnectFromRos()
{
    if (connected_) {
        ws_->close();
        connected_ = false;
    }
}

void EiWebSocket::subscribeTopic(const QString &topic, const QString &type)
{
    if (!connected_) return;

    QJsonObject obj;
    obj["op"] = "subscribe";
    obj["topic"] = topic;
    obj["type"] = type;
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void EiWebSocket::publishTopic(const QString &topic, const QJsonObject &msg)
{
    if (!connected_) return;

    QJsonObject obj;
    obj["op"] = "publish";
    obj["topic"] = topic;
    obj["msg"] = msg;
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void EiWebSocket::robotHomingPub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/robot_homing", msg);
}

void EiWebSocket::robotStatusPub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/robot_run_status", msg);
}

void EiWebSocket::carMovePub(double value)
{
    QJsonObject msg;
    msg["data"] = value;
    publishTopic("/car_motor_node/set_target_abs_m", msg);
}

void EiWebSocket::carFineTuningPub(double value)
{
    QJsonObject msg;
    msg["data"] = value;
    publishTopic("/car_motor_node/set_target_rel_m", msg);
}

void EiWebSocket::motorRotationPub(double value)
{
    QJsonObject msg;
    msg["data"] = value;
    publishTopic("/rotating_motor_node/set_target_counts", msg);
}

void EiWebSocket::returnToZeroPub(int value)
{
    QJsonObject msg;
    msg["data"] = value;
    publishTopic("/car_motor_node/return_to_zero", msg);
}

void EiWebSocket::calibrationModePub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/calibration_mode", msg);
}

void EiWebSocket::discChangePub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/disc_change", msg);
}

void EiWebSocket::handEyeCalibrationPub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/hand_eye_calibration", msg);
}

#if VERSION_2_6_2
void EiWebSocket::modbusDigitalOutputsPub(const QVector<bool>& outputs)
{
    if (outputs.size() != 16) {
        emit logMessage(QString("⚠️ Modbus DO 输出数量错误，期望 16，实际 %1").arg(outputs.size()), InfoLevel::ERROR);
        return;
    }

    QJsonArray outputArray;
    for (bool value : outputs) {
        outputArray.append(value);
    }

    QJsonObject msg;
    msg["outputs"] = outputArray;
    publishTopic("/modbus_io_2/digital_outputs", msg);
}

void EiWebSocket::setModbusDigitalOutput(int index, bool value)
{
    if (index < 0 || index >= modbusDigitalOutputs_.size()) {
        emit logMessage(QString("⚠️ Modbus DO 索引越界：%1").arg(index), InfoLevel::ERROR);
        return;
    }

    modbusDigitalOutputs_[index] = value;
    modbusDigitalOutputsPub(modbusDigitalOutputs_);
}

void EiWebSocket::resetModbusDigitalOutputs()
{
    modbusDigitalOutputs_.fill(false);
    modbusDigitalOutputsPub(modbusDigitalOutputs_);
}
#endif


void EiWebSocket::startPolishPub(bool flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/start_burnishing", msg);
}

void EiWebSocket::select3DBoxPub(Ei3DBox box)
{
        std::stringstream info;

        info<<"[" + std::to_string(box.x_min) + " " + std::to_string(box.x_max) + " " + std::to_string(box.y_min) + " "
              + std::to_string(box.y_max) + " " + std::to_string(box.z_min) + " " + std::to_string(box.z_max)+ "]";

        QJsonObject msg;
        msg["data"] = QString::fromStdString(info.str());

        publishTopic("/region_selection", msg);
}


void EiWebSocket::recvMeshFileSlot(const QString& filename)
{
    QJsonObject msg;
    msg["data"] = filename;
    publishTopic("/uploaded_file", msg);
}


void EiWebSocket::connectToWebsocketSlot(bool flag)
{
    if (flag == true)
    {
        ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
        WebSocketConfig config = jsonfile->getWebSocketConfig();
        rosurl = "ws://" + config.ip + ":" + QString::number(config.port);

        disconnectElapsed.start(); // 首次启动时开始计时
        reconnectTimer->start();
        connectToRos(rosurl);
    }
    else if (flag == false)
    {
        reconnectTimer->stop();
        disconnectFromRos();
    }
}


void EiWebSocket::onConnected()
{
    connected_ = true;

    emit logMessage("✅ 已连接机器人", InfoLevel::INFO);
    emit connected();

    advertiseAllTopics();
    subscribeAllTopics();
}

void EiWebSocket::onDisconnected()
{
    connected_ = false;
    emit logMessage("❌ 与机器人断开连接，10秒后自动重连...", InfoLevel::ERROR);
    emit disconnected();
    disconnectElapsed.restart(); // 每次断开重新计时，重置10秒静默期
}

void EiWebSocket::onTextMessageReceived(QString message)
{
    QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
    if (!doc.isObject()) return;

    QJsonObject obj = doc.object();
    QString op = obj.value("op").toString();

    // ---------------------------
    // 1. 处理 service_response（服务调用的返回结果）
    // ---------------------------
    if (op == "service_response") {
        QString id = obj.value("id").toString();
        bool result = obj.value("result").toBool();
        QJsonObject values = obj.value("values").toObject();

        if (id.startsWith("getparamnames_")) {
            if (result) {
                QJsonArray names = values.value("names").toArray();
                if (names.isEmpty()) {
                    emit logMessage("[GET_ALL_PARAMS] No parameters found", InfoLevel::WARNING);
                    return;
                }
                int count = 0;
                for (const QJsonValue &val : names) {
                    QString name = val.toString();
//                    if (name.startsWith("/noether_params/")) {
                       if (true){
                        getParam(name);
                        count++;
                    }
                }
                emit logMessage("[GET_ALL_PARAMS] Fetching " + QString::number(count) + " parameters", InfoLevel::INFO);
            } else {
                emit logMessage("[GET_ALL_PARAMS FAILED]", InfoLevel::ERROR);
            }
            return;
        }

        if (pendingGetRequests_.contains(id)) {
            QString paramName = pendingGetRequests_.take(id);
            if (result) {
                QString value = values.value("value").toString();
                emit sendGetParamResponseSig(paramName, value);
                emit logMessage("[GET_PARAM SUCCESS] " + paramName + ": " + value, InfoLevel::INFO);
            } else {
                emit logMessage("[GET_PARAM FAILED] " + paramName, InfoLevel::ERROR);
            }
            return;
        }

        if (pendingRequests_.contains(id)) {
            QString paramName = pendingRequests_.take(id);
            emit sendServiceResponseSig(paramName, result);
            if (result)
                emit logMessage("[SET_PARAM SUCCESS] "+paramName, InfoLevel::INFO);
            else
                emit logMessage("[SET_PARAM FAILED] "+paramName, InfoLevel::ERROR);
        }
        return;  // ⚠ 一定要 return，否则会走到 topic 解析
    }


    // ---------------------------
    // 2. 处理 topic 消息
    // ---------------------------
    if (op != "publish") {
        return;
    }

    QString topic = obj.value("topic").toString();
    QJsonObject msg = obj.value("msg").toObject();

    if (topic.isEmpty()) {
        return;
    }

    if (topic == "/burnishing_over") {
        bool flag = msg.value("data").toBool();
        emit burningOverSig(flag);
    }
     if (topic == "/robot_status") {
        RobotStatus status;
        status.isRunning = msg.value("isRunning").toBool();
        status.isWorking = msg.value("isWorking").toBool();
        status.errorCode = msg.value("errorCode").toInt();
        emit sendRobotStatusSig(status);

    }
     if (topic == "/grinder_status") {
        int code = msg.value("data").toInt();
        emit sendGrinderStatusSig(code);
    }
     if (topic == "/force_control_status") {
        int code = msg.value("data").toInt();
        emit sendForcControlStatusSig(code);
    }
     if (topic == "/camera_stand_status") {
        int code = msg.value("data").toInt();
        emit sendCameraStandStatusSig(code);
    }
     if (topic == "/kuka_robot_status") {
        bool flag = msg.value("data").toBool();
        emit sendKukaRobotStatusSig(flag);
    }
     if (topic == "/rotating_motor_node/in_position") {
        bool flag = msg.value("data").toBool();
        emit motorRotationOverSig(flag);
    }
     if (topic == "/car_motor_node/in_position"){
         bool flag = msg.value("data").toBool();
         emit carMoveOverSig(flag);
     }
     if (topic == "/robot_homing_done_no_contact") {
        bool flag = msg.value("data").toBool();
        emit robotHomingDoneNoContactSig(flag);
    }
     if (topic == "/car_motor_node/calibration_origin_status") {
        bool flag = msg.value("data").toBool();
        emit carMotorCalibrationOriginStatusSig(flag);
    }
     if (topic == "/robot_error_code") {
        int code = msg.value("data").toInt();
        emit sendRobotErrCodeSig(code);
    }
     if (topic == "/mesh_upload_flag") {
        bool flag = msg.value("data").toBool();
        emit sendMeshUploadFlagSig(flag);
    }
     if (topic == "/robot_homing_done") {
        bool flag = msg.value("data").toBool();
        emit robotHomingDoneSig(flag);
    }

     // 新增话题处理
     if (topic == "/rotate_motor_status") {
        int status = msg.value("data").toInt();
        emit rotateMotorStatusSig(status);
    }
     if (topic == "/move_motor_status") {
        int status = msg.value("data").toInt();
        emit moveMotorStatusSig(status);
    }
     if (topic == "/safe_door_status") {
        bool isOpen = msg.value("data").toBool();
        emit safeDoorStatusSig(isOpen);
    }
     if (topic == "/reset_btn_status") {
        bool isPressed = msg.value("data").toBool();
        emit resetBtnStatusSig(isPressed);
    }
     if (topic == "/polishing_rate") {
        float rate = static_cast<float>(msg.value("data").toDouble());
        emit polishingRateSig(rate);
    }
     if (topic == "/face_polishing_rate") {
        float rate = static_cast<float>(msg.value("data").toDouble());
        emit facePolishingRateSig(rate);
    }

}


void EiWebSocket::subscribeAllTopics()
{
    auto sendSub = [&](const QString &topic, const QString &type) {
        QJsonObject obj;
        obj["op"] = "subscribe";
        obj["topic"] = topic;
        obj["type"] = type;
        ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        qDebug() << "📡 Subscribed:" << topic << "(" << type << ")";
        emit logMessage("📡 Subscribed: " + topic, InfoLevel::INFO);
    };

    sendSub("/burnishing_over", "std_msgs/Bool");
    sendSub("/robot_status", "common_msgs/robot_status");
    sendSub("/grinder_status", "std_msgs/Int16");
    sendSub("/force_control_status", "std_msgs/Int16");
    sendSub("/camera_stand_status", "std_msgs/Int16");
    sendSub("/kuka_robot_status", "std_msgs/Bool");
    sendSub("/car_motor_node/in_position", "std_msgs/Bool");
    sendSub("/rotating_motor_node/in_position", "std_msgs/Bool");
    sendSub("/robot_homing_done_no_contact", "std_msgs/Bool");
    sendSub("/car_motor_node/calibration_origin_status", "std_msgs/Bool");
    sendSub("/robot_error_code", "std_msgs/Int32");
    sendSub("/mesh_upload_flag", "std_msgs/Bool");
    sendSub("/robot_homing_done", "std_msgs/Bool");

    // 新增的话题订阅
    sendSub("/rotate_motor_status", "std_msgs/Int32");
    sendSub("/move_motor_status", "std_msgs/Int32");
    sendSub("/safe_door_status", "std_msgs/Bool");
    sendSub("/reset_btn_status", "std_msgs/Bool");
    sendSub("/polishing_rate", "std_msgs/Float32");
    sendSub("/face_polishing_rate", "std_msgs/Float32");
}

void EiWebSocket::advertiseAllTopics()
{
    advertiseTopic("/region_selection", "std_msgs/String");
    advertiseTopic("/points_data", "std_msgs/String");
    advertiseTopic("/start_burnishing", "std_msgs/Bool");
    advertiseTopic("/robot_homing", "std_msgs/Bool");
    advertiseTopic("/robot_run_status", "std_msgs/Bool");
    advertiseTopic("/noether_action/goal", "converging_msgs/NoetherGoal");
    advertiseTopic("/descartes_action/goal", "converging_msgs/DescartesGoal");
    advertiseTopic("/car_motor_node/set_target_abs_m", "std_msgs/Float32");
    advertiseTopic("/car_motor_node/set_target_rel_m", "std_msgs/Float32");
    advertiseTopic("/rotating_motor_node/set_target_counts", "std_msgs/Float32");
    advertiseTopic("/car_motor_node/return_to_zero", "std_msgs/Int32");
    advertiseTopic("/calibration_mode", "std_msgs/Bool");
    advertiseTopic("/disc_change", "std_msgs/Bool");
    advertiseTopic("/hand_eye_calibration", "std_msgs/Bool");
    advertiseTopic("/car_motor_node/reset", "std_msgs/Bool");  // 小车归0信号
    advertiseTopic("/current_workpiece_grind", "common_msgs/workpiece_info");  // 当前工件信息
    advertiseTopic("/joint6_limits", "std_msgs/Float64MultiArray");  // 关节6位置限制
#if VERSION_2_6_2
    advertiseTopic("/modbus_io_2/digital_outputs", "modbus_tcp_io/DigitalOutputs");
#endif
}

void EiWebSocket::onError(QAbstractSocket::SocketError error)
{
    QString err = ws_->errorString();
    emit logMessage("WebSocket error: " + err, InfoLevel::ERROR);
    emit errorOccurred(err);
}

void EiWebSocket::advertiseTopic(const QString &topic, const QString &type)
{
    if (!connected_) return;

    QJsonObject obj;
    obj["op"] = "advertise";
    obj["topic"] = topic;
    obj["type"] = type;

    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    qDebug() << "Advertised topic:" << topic << " type:" << type;
}

void EiWebSocket::getParam(const QString &name)
{
    if (!connected_) return;

    QString reqId = QString("getparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    QJsonObject args;
    args["name"] = name;

    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/get_param";
    obj["args"] = args;
    obj["id"] = reqId;

    pendingGetRequests_.insert(reqId, name);

    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[GET_PARAM] Request sent:"+name+" ,ID:"+reqId, InfoLevel::INFO);
}

void EiWebSocket::setParam(const QString &name, const QJsonValue &value)
{
    if (!connected_) return;

    // rosapi/set_param 要求 value 必须是 string
    QString valueStr;

    if (value.isString()) {
        valueStr = value.toString();
    } else if (value.isDouble()) {
        valueStr = QString::number(value.toDouble());
    } else if (value.isBool()) {
        valueStr = value.toBool() ? "true" : "false";
    } else {
        // 复杂类型（数组/对象）转 JSON 字符串
        QJsonDocument tmp(value.toObject());
        valueStr = QString(tmp.toJson(QJsonDocument::Compact));
    }

    // ---- 构造 request id ----
    QString reqId = QString("setparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    // ---- 构造 args ----
    QJsonObject args;
    args["name"] = name;
    args["value"] = valueStr;

    // ---- 构造 rosbridge 请求 ----
    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/set_param";
    obj["args"] = args;
    obj["id"] = reqId;      // 用来匹配返回消息

    // ---- 保存请求 ID，等待响应 ----
    pendingRequests_.insert(reqId, name);

    // ---- 发送 ----
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[SET_PARAM] Request send:"+name+":"+valueStr+" ,ID:"+reqId, InfoLevel::INFO);
}

void EiWebSocket::setParam(const QString &name, const QString &value)
{
    if (!connected_) return;

    QString reqId = QString("setparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    // 将字符串值转换为JSON格式的字符串（带引号）
    QJsonDocument jsonDoc(QJsonArray{value});
    QString jsonValueStr = QString(jsonDoc.toJson(QJsonDocument::Compact));
    // 去掉数组的方括号，只保留引号包裹的字符串
    jsonValueStr = jsonValueStr.mid(1, jsonValueStr.length() - 2);

    QJsonObject args;
    args["name"] = name;
    args["value"] = jsonValueStr;

    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/set_param";
    obj["args"] = args;
    obj["id"] = reqId;

    pendingRequests_.insert(reqId, name);
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[SET_PARAM] Request send:"+name+":"+jsonValueStr+" ,ID:"+reqId, InfoLevel::INFO);
}

void EiWebSocket::setParam(const QString &name, double value)
{
    if (!connected_) return;

    QString reqId = QString("setparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    // 将double值转换为JSON格式（不带引号的数字）
    QJsonDocument jsonDoc(QJsonArray{value});
    QString jsonValueStr = QString(jsonDoc.toJson(QJsonDocument::Compact));
    // 去掉数组的方括号
    jsonValueStr = jsonValueStr.mid(1, jsonValueStr.length() - 2);

    QJsonObject args;
    args["name"] = name;
    args["value"] = jsonValueStr;

    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/set_param";
    obj["args"] = args;
    obj["id"] = reqId;

    pendingRequests_.insert(reqId, name);
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[SET_PARAM] Request send:"+name+":"+jsonValueStr+" ,ID:"+reqId, InfoLevel::INFO);
}

void EiWebSocket::setParam(const QString &name, int value)
{
    if (!connected_) return;

    QString reqId = QString("setparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    // 将int值转换为JSON格式（不带引号的数字）
    QJsonDocument jsonDoc(QJsonArray{value});
    QString jsonValueStr = QString(jsonDoc.toJson(QJsonDocument::Compact));
    // 去掉数组的方括号
    jsonValueStr = jsonValueStr.mid(1, jsonValueStr.length() - 2);

    QJsonObject args;
    args["name"] = name;
    args["value"] = jsonValueStr;

    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/set_param";
    obj["args"] = args;
    obj["id"] = reqId;

    pendingRequests_.insert(reqId, name);
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[SET_PARAM] Request send:"+name+":"+jsonValueStr+" ,ID:"+reqId, InfoLevel::INFO);
}

void EiWebSocket::setParam(const QString &name, bool value)
{
    if (!connected_) return;

    QString reqId = QString("setparam_%1").arg(QDateTime::currentMSecsSinceEpoch());

    // 将bool值转换为JSON格式（true/false不带引号）
    QJsonDocument jsonDoc(QJsonArray{value});
    QString jsonValueStr = QString(jsonDoc.toJson(QJsonDocument::Compact));
    // 去掉数组的方括号
    jsonValueStr = jsonValueStr.mid(1, jsonValueStr.length() - 2);

    QJsonObject args;
    args["name"] = name;
    args["value"] = jsonValueStr;

    QJsonObject obj;
    obj["op"] = "call_service";
    obj["service"] = "/rosapi/set_param";
    obj["args"] = args;
    obj["id"] = reqId;

    pendingRequests_.insert(reqId, name);
    ws_->sendTextMessage(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    emit logMessage("[SET_PARAM] Request send:"+name+":"+jsonValueStr+" ,ID:"+reqId, InfoLevel::INFO);
}


void EiWebSocket::recvLineSpaceSlot(const double& value)
{
    setParam("/noether_params/raster_spacing", value);
}

void EiWebSocket::recvPointSpaceSlot(const double& value)
{
    setParam("/noether_params/point_spacing", value);
}

void EiWebSocket::recvMinHoleSizeSlot(const double& value)
{
    setParam("/noether_params/min_hole_size", value);
}

void EiWebSocket::recvGratingDirectionSlot(const double& value)
{
    setParam("/noether_params/raster_rot_offset", value);
}

void EiWebSocket::recvToolToSurfaceOffsetSlot(const double& value)
{
    setParam("/noether_params/tool_offset", value);
}

void EiWebSocket::recvEdgeRemoveValueSlot(const double& value)
{
    setParam("/noether_params/crop_points", value);
}

void EiWebSocket::recvEdgeLineRemoveValueSlot(const double& value)
{
    setParam("/noether_params/crop_lines", value);
}

void EiWebSocket::recvRotationSpeedSlot(const double& value)
{
    setParam("grinding_speed", value);
}

void EiWebSocket::recvAlphaDegSlot(const double& value)
{
    setParam("/alpha_deg", value);
}

void EiWebSocket::recvPolishPowerSlot(const double& value)
{
    setParam("/grinding_power", value);
}

#if VERSION_2_6_2
void EiWebSocket::recvGrindTcpSpeedSlot(const double& value)
{
    setParam("/execution_params/grind_contact_speed", value);
}

void EiWebSocket::recvTravelTcpSpeedSlot(const double& value)
{
    setParam("/execution_params/travel_contact_speed", value);
}
#endif

void EiWebSocket::recvJoint6LimitsSlot(const double& minVal, const double& maxVal)
{
    QJsonArray dataArray;
    dataArray.append(minVal);
    dataArray.append(maxVal);
    QJsonObject msg;
    msg["data"] = dataArray;
    publishTopic("/joint6_limits", msg);
}

void EiWebSocket::recvDiskRadiusSlot(const float& value)
{
    setParam("/disk_radius", value);
}

void EiWebSocket::recvDiameterSlot(const float& value)
{
    setParam("/diameter", value);
}

void EiWebSocket::recvNoetherParamsSlot(const NoetherParams& params)
{
    // 通过ROS参数服务器设置所有Noether参数
    setParam("/noether_params/raster_spacing", params.raster_spacing);
    setParam("/noether_params/point_spacing", params.point_spacing);
    setParam("/noether_params/raster_rot_offset", params.raster_rot_offset);
    setParam("/noether_params/min_hole_size", params.min_hole_size);
    setParam("/noether_params/tool_offset", params.tool_offset);
    setParam("/noether_params/crop_points", params.crop_points);
    setParam("/noether_params/crop_lines", params.crop_lines);
    setParam("/noether_params/join_raster_strategy", params.join_raster_strategy);
    setParam("/noether_params/min_segment_size", params.min_segment_size);
    setParam("/noether_params/search_radius", params.search_radius);

    emit logMessage("Noether params sent to ROS parameter server", InfoLevel::INFO);

    // 如果需要发送action goal，保留原有逻辑
    QJsonObject goal;
    goal["raster_spacing"] = params.raster_spacing;
    goal["point_spacing"] = params.point_spacing;
    goal["raster_rot_offset"] = params.raster_rot_offset;
    goal["min_hole_size"] = params.min_hole_size;
    goal["tool_offset"] = params.tool_offset;
    goal["crop_points"] = params.crop_points;
    goal["crop_lines"] = params.crop_lines;
    goal["join_raster_strategy"] = params.join_raster_strategy;
    goal["min_segment_size"] = params.min_segment_size;
    goal["search_radius"] = params.search_radius;

    QJsonObject stamp{
        {"secs", QDateTime::currentSecsSinceEpoch()},
        {"nsecs", QDateTime::currentMSecsSinceEpoch() % 1000 * 1000000}
    };
    QJsonObject goalId{
        {"stamp", stamp},
        {"id", QString("noether_goal_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces))}
    };

    QJsonObject actionGoal;
    actionGoal["header"] = QJsonObject{{"stamp", stamp}, {"frame_id", ""}};
    actionGoal["goal_id"] = goalId;
    actionGoal["goal"] = goal;

    publishTopic("/noether_action/goal", actionGoal);
    emit logMessage("Noether goal sent", InfoLevel::INFO);
}

void EiWebSocket::recvDescartesParamsSlot(const DescartesParams& params)
{
    // 通过ROS参数服务器设置所有Descartes参数
    setParam("/descartes_params/planning_group", params.planning_group);
    setParam("/descartes_params/positional_tolerance", params.positional_tolerance);
    setParam("/descartes_params/positional_tolerance_inc", params.positional_tolerance_inc);
    setParam("/descartes_params/roll_orientation_tolerance", params.roll_orientation_tolerance);
    setParam("/descartes_params/pitch_orientation_tolerance", params.pitch_orientation_tolerance);
    setParam("/descartes_params/yaw_orientation_tolerance", params.yaw_orientation_tolerance);
    setParam("/descartes_params/orientation_tolerance_inc", params.orientation_tolerance_inc);
    setParam("/descartes_params/avoid_collisions", params.avoid_collisions);
    setParam("/descartes_params/jump_threshold", params.jump_threshold);
    setParam("/descartes_params/eef_step", params.eef_step);
    setParam("/grinding_speed", params.grinding_speed);
    setParam("/grinding_power", params.grinding_power);

    emit logMessage("Descartes params sent to ROS parameter server", InfoLevel::INFO);

    // 如果需要发送action goal，保留原有逻辑
    QJsonObject goal;
    goal["planning_group"] = params.planning_group;
    goal["positional_tolerance"] = params.positional_tolerance;
    goal["positional_tolerance_inc"] = params.positional_tolerance_inc;
    goal["roll_orientation_tolerance"] = params.roll_orientation_tolerance;
    goal["pitch_orientation_tolerance"] = params.pitch_orientation_tolerance;
    goal["yaw_orientation_tolerance"] = params.yaw_orientation_tolerance;
    goal["orientation_tolerance_inc"] = params.orientation_tolerance_inc;
    goal["avoid_collisions"] = params.avoid_collisions;
    goal["jump_threshold"] = params.jump_threshold;
    goal["eef_step"] = params.eef_step;

    QJsonObject stamp{
        {"secs", QDateTime::currentSecsSinceEpoch()},
        {"nsecs", QDateTime::currentMSecsSinceEpoch() % 1000 * 1000000}
    };
    QJsonObject goalId{
        {"stamp", stamp},
        {"id", QString("descartes_goal_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces))}
    };

    QJsonObject actionGoal;
    actionGoal["header"] = QJsonObject{{"stamp", stamp}, {"frame_id", ""}};
    actionGoal["goal_id"] = goalId;
    actionGoal["goal"] = goal;

    publishTopic("/descartes_action/goal", actionGoal);
//    publishTopic("/descartes_action/goal", goal);
    emit logMessage("Descartes goal sent" , InfoLevel::INFO);
}

void EiWebSocket::recvGetAllParam()
{
    getParam("/noether_params/raster_spacing");
    QThread::msleep(100);
    getParam("/noether_params/point_spacing");
    QThread::msleep(100);
    getParam("/noether_params/min_hole_size");
    QThread::msleep(100);
    getParam("/noether_params/raster_rot_offset");
    QThread::msleep(100);
    getParam("/noether_params/tool_offset");
    QThread::msleep(100);
    getParam("/noether_params/crop_points");
    QThread::msleep(100);
    getParam("/noether_params/crop_lines");
    QThread::msleep(100);
    getParam("/grinding_speed");
    QThread::msleep(100);
    getParam("/alpha_deg");
    QThread::msleep(100);
    getParam("/grinding_power");
    QThread::msleep(100);
#if VERSION_2_6_2
    getParam("/execution_params/grind_tcp_speed");
    QThread::msleep(100);
    getParam("/execution_params/travel_tcp_speed");
    QThread::msleep(100);
#endif
}

// NoetherParams默认参数槽函数实现
void EiWebSocket::recvJoinRasterStrategySlot(const int& value)
{
    setParam("/noether_params/join_raster_strategy", value);
}

void EiWebSocket::recvMinSegmentSizeSlot(const double& value)
{
    setParam("/noether_params/min_segment_size", value);
}

void EiWebSocket::recvSearchRadiusSlot(const double& value)
{
    setParam("/noether_params/search_radius", value);
}

// DescartesParams默认参数槽函数实现
void EiWebSocket::recvPlanningGroupSlot(const QString& value)
{
    setParam("/descartes_params/planning_group", value);
}

void EiWebSocket::recvPositionalToleranceSlot(const double& value)
{
    setParam("/descartes_params/positional_tolerance", value);
}

void EiWebSocket::recvPositionalToleranceIncSlot(const double& value)
{
    setParam("/descartes_params/positional_tolerance_inc", value);
}

void EiWebSocket::recvRollOrientationToleranceSlot(const double& value)
{
    setParam("/descartes_params/roll_orientation_tolerance", value);
}

void EiWebSocket::recvPitchOrientationToleranceSlot(const double& value)
{
    setParam("/descartes_params/pitch_orientation_tolerance", value);
}

void EiWebSocket::recvYawOrientationToleranceSlot(const double& value)
{
    setParam("/descartes_params/yaw_orientation_tolerance", value);
}

void EiWebSocket::recvOrientationToleranceIncSlot(const double& value)
{
    setParam("/descartes_params/orientation_tolerance_inc", value);
}

void EiWebSocket::recvAvoidCollisionsSlot(const bool& value)
{
    setParam("/descartes_params/avoid_collisions", value);
}

void EiWebSocket::recvJumpThresholdSlot(const double& value)
{
    setParam("/descartes_params/jump_threshold", value);
}

void EiWebSocket::recvEefStepSlot(const double& value)
{
    setParam("/descartes_params/eef_step", value);
}

// 小车触发归0槽函数
void EiWebSocket::recvCarMotorResetSlot(const bool& flag)
{
    QJsonObject msg;
    msg["data"] = flag;
    publishTopic("/car_motor_node/reset", msg);

    QString statusStr = flag ? "触发" : "取消";
    emit logMessage("发布小车归0信号: " + statusStr, InfoLevel::INFO);
}

// 发布当前工件信息
void EiWebSocket::recvCurrentWorkpieceSlot(const WorkpieceInfo& info)
{
    QJsonObject msg;
    msg["filename"] = info.filename;
    msg["head"] = info.head;
    msg["face"] = info.face;
    msg["is_new"] = info.is_new;
    msg["rotation_axis_point_x"] = static_cast<double>(info.rotation_axis_point_x);
    msg["rotation_axis_point_y"] = static_cast<double>(info.rotation_axis_point_y);
    msg["rotation_axis_point_z"] = static_cast<double>(info.rotation_axis_point_z);

    // points 转为 JSON 字符串
    QJsonArray pointsArray;
    for (const QVector3D& pt : info.points) {
        QJsonObject pointObj;
        pointObj["x"] = static_cast<double>(pt.x());
        pointObj["y"] = static_cast<double>(pt.y());
        pointObj["z"] = static_cast<double>(pt.z());
        pointsArray.append(pointObj);
    }
    // obstacle_block 需要的格式:
    // {"points":[{"x":...,"y":...,"z":...}, ...]}
    QJsonObject obstacleObj;
    obstacleObj["points"] = pointsArray;
    QJsonDocument obstacleDoc(obstacleObj);
    msg["obstacle_block"] = QString(obstacleDoc.toJson(QJsonDocument::Compact));

    publishTopic("/current_workpiece_grind", msg);

    emit logMessage(QString("发布工件信息 - 头部:%1 面部:%2 新工件:%3")
        .arg(info.head).arg(info.face).arg(info.is_new ? "是" : "否"), InfoLevel::INFO);
}
