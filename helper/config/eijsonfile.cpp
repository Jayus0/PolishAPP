#include "eijsonfile.h"

#include <QDebug>
#include <QDate>

// 初始化静态成员 - 修正版本
std::atomic<EiJsonFile*> EiJsonFile::m_instance{nullptr};
std::mutex EiJsonFile::m_instanceMutex;

EiJsonFile* EiJsonFile::getInstance()
{
    EiJsonFile* tmp = m_instance.load(std::memory_order_acquire);
    if (tmp == nullptr) {
        std::lock_guard<std::mutex> lock(m_instanceMutex);
        tmp = m_instance.load(std::memory_order_relaxed);
        if (tmp == nullptr) {
            tmp = new EiJsonFile();
            m_instance.store(tmp, std::memory_order_release);
        }
    }
    return tmp;
}

bool EiJsonFile::saveData(const PolishRecord& pr)
{
    std::lock_guard<std::mutex> lock(mutex);

    try {
        //1. 读取现有的JSON数据
        QJsonArray existingData = readExistingData();

        //2. 将新数据转换为JSON并添加到数组中
        existingData.append(structToJson(pr));

        //3. 写回文件
        return writeDataToFile(existingData);

    } catch (const std::exception& e) {
        qDebug()<<"Error : "<<e.what();
        return false;
    }
}

bool EiJsonFile::writeDataToFile(const QJsonArray& dataArray) {
    // 确保目录存在
    QFileInfo fileInfo(filename);
    QDir dir = fileInfo.absoluteDir();
    if (!dir.exists()) {
        if (!dir.mkpath(".")) {
            qWarning() << "Cannot create directory:" << dir.absolutePath();
            return false;
        }
    }

    // 打开文件写入
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Cannot open file for writing:" << filename;
        return false;
    }

    // 创建JSON文档并写入文件
    QJsonDocument doc(dataArray);
    QByteArray jsonData = doc.toJson(QJsonDocument::Indented);

    qint64 bytesWritten = file.write(jsonData);
    file.close();

    if (bytesWritten == -1) {
        qWarning() << "Error writing to file:" << filename;
        return false;
    }

    qDebug() << "Data saved successfully to" << filename << ", total records:" << dataArray.size();
    return true;
}

bool EiJsonFile::compareJsonObjects(const QJsonObject& obj1, const QJsonObject& obj2) const
{
    // 比较所有字段是否完全匹配
       return (obj1["startPolishMeshFileName"] == obj2["startPolishMeshFileName"] &&
               obj1["overPolishMeshFileName"] == obj2["overPolishMeshFileName"] &&
               obj1["startPolishTime"] == obj2["startPolishTime"] &&
               obj1["overPolishTime"] == obj2["overPolishTime"]&&
               obj1["operatorID"] == obj2["operatorID"]&&
               obj1["operatorName"] == obj2["operatorName"]);
}

QJsonArray EiJsonFile::readExistingData() {
    QFile file(filename);

    // 如果文件不存在，则创建一个空文件并返回空数组
    if (!file.exists()) {
        // 确保目录存在
        QFileInfo fileInfo(filename);
        QDir dir = fileInfo.absoluteDir();
        if (!dir.exists()) {
            if (!dir.mkpath(".")) {
                qWarning() << "Cannot create directory:" << dir.absolutePath();
                return QJsonArray();
            }
        }

        // 创建空文件
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            qWarning() << "Cannot create file:" << filename;
            return QJsonArray();
        }

        // 写入空的JSON数组
        QJsonArray emptyArray;
        QJsonDocument doc(emptyArray);
        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();

        qDebug() << "Created new file:" << filename;
        return emptyArray;
    }

    // 打开文件读取
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open file for reading:" << filename;
        return QJsonArray();
    }

    QByteArray fileData = file.readAll();
    file.close();

    // 如果是空文件，返回空数组
    if (fileData.isEmpty()) {
        return QJsonArray();
    }

    // 解析JSON
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(fileData, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "JSON parse error:" << parseError.errorString();
        return QJsonArray();
    }

    // 检查是否是数组格式
    if (!doc.isArray()) {
        qWarning() << "JSON root is not an array, creating new array";
        return QJsonArray();
    }

    return doc.array();
}

QJsonObject EiJsonFile::structToJson(const PolishRecord &data) const
{
    QJsonObject obj;
    obj["startPolishMeshFileName"] = QString::fromStdString(data.startPolishMeshFileName);
    obj["overPolishMeshFileName"] = QString::fromStdString(data.overPolishMeshFileName);
    obj["startPolishRGBFileName"] = QString::fromStdString(data.startPolishRGBFileName);
    obj["overPolishRGBFileName"] = QString::fromStdString(data.overPolishRGBFileName);
    obj["startPolishTime"] = data.startPolishTime.toString(Qt::ISODate);
    obj["overPolishTime"] = data.overPolishTime.toString(Qt::ISODate);
    obj["operatorID"] = data.operatorID;
    obj["operatorName"] = data.operatorName;
    obj["polishRate"] = data.polishRate;

    QJsonObject dimObj;
    dimObj["length"] = data.workpieceDimensions.x();
    dimObj["width"]  = data.workpieceDimensions.y();
    dimObj["height"] = data.workpieceDimensions.z();
    obj["workpieceDimensions"] = dimObj;

    return obj;
}

PolishRecord EiJsonFile::jsonToStruct(const QJsonObject& jsonObj) const
{
    PolishRecord data;

    if (jsonObj.contains("startPolishMeshFileName") && jsonObj["startPolishMeshFileName"].isString()) {
        data.startPolishMeshFileName = jsonObj["startPolishMeshFileName"].toString().toStdString();
    }

    if (jsonObj.contains("overPolishMeshFileName") && jsonObj["overPolishMeshFileName"].isString()) {
        data.overPolishMeshFileName = jsonObj["overPolishMeshFileName"].toString().toStdString();
    }

    if (jsonObj.contains("startPolishRGBFileName") && jsonObj["startPolishRGBFileName"].isString()) {
        data.startPolishRGBFileName = jsonObj["startPolishRGBFileName"].toString().toStdString();
    }

    if (jsonObj.contains("overPolishRGBFileName") && jsonObj["overPolishRGBFileName"].isString()) {
        data.overPolishRGBFileName = jsonObj["overPolishRGBFileName"].toString().toStdString();
    }

    if (jsonObj.contains("startPolishTime") && jsonObj["startPolishTime"].isString()) {
        data.startPolishTime = QDateTime::fromString(jsonObj["startPolishTime"].toString(), Qt::ISODate);
    }

    if (jsonObj.contains("overPolishTime") && jsonObj["overPolishTime"].isString()) {
        data.overPolishTime = QDateTime::fromString(jsonObj["overPolishTime"].toString(), Qt::ISODate);
    }

    if (jsonObj.contains("operatorID") && jsonObj["operatorID"].isString()) {
        data.operatorID = jsonObj["operatorID"].toString();
    }

    if (jsonObj.contains("operatorName") && jsonObj["operatorName"].isString()) {
        data.operatorName = jsonObj["operatorName"].toString();
    }

    if (jsonObj.contains("polishRate") && jsonObj["polishRate"].isDouble()) {
        data.polishRate = jsonObj["polishRate"].toDouble();
    }

    if (jsonObj.contains("workpieceDimensions") && jsonObj["workpieceDimensions"].isObject()) {
        QJsonObject dimObj = jsonObj["workpieceDimensions"].toObject();
        float length = dimObj.contains("length") ? static_cast<float>(dimObj["length"].toDouble()) : 0.0f;
        float width  = dimObj.contains("width")  ? static_cast<float>(dimObj["width"].toDouble())  : 0.0f;
        float height = dimObj.contains("height") ? static_cast<float>(dimObj["height"].toDouble()) : 0.0f;
        data.workpieceDimensions = QVector3D(length, width, height);
    }

    return data;
}

bool EiJsonFile::deleteData(const PolishRecord& data)
{
    std::lock_guard<std::mutex> lck(mutex);

    try {
        //1. 读取现有的JSON文件
        QJsonArray existingData = readExistingData();

        //2. 将要删除的数据转换为JSON对象
        QJsonObject targetObj = structToJson(data);

        // 3. 查找并删除匹配的数据
        bool found = false;
        for (int i = existingData.size() - 1; i >= 0; --i) {
            if (existingData[i].isObject()) {
                QJsonObject obj = existingData[i].toObject();

                // 比较两个JSON对象是否相等
                if (compareJsonObjects(obj, targetObj)) {
                    QString startFile = obj["startPolishMeshFileName"].toString();
                    QString overFile = obj["overPolishMeshFileName"].toString();
                    QString startRGBFile = obj["startPolishRGBFileName"].toString();
                    QString overRGBFile = obj["overPolishRGBFileName"].toString();

                    if (!QFile::remove(startFile)) {
                        qWarning() << "Failed to delete file:" << startFile;
                    }
                    if (!QFile::remove(overFile)) {
                        qWarning() << "Failed to delete file:" << overFile;
                    }
                    if (!startRGBFile.isEmpty() && !QFile::remove(startRGBFile)) {
                        qWarning() << "Failed to delete RGB file:" << startRGBFile;
                    }
                    if (!overRGBFile.isEmpty() && !QFile::remove(overRGBFile)) {
                        qWarning() << "Failed to delete RGB file:" << overRGBFile;
                    }
                    existingData.removeAt(i);
                    found = true;
                    qDebug() << "Found and removed matching data at index" << i;
                    break; // 如果只需要删除第一个匹配项，可以去掉这行注释
                }
            }
        }

        if (!found) {
            qWarning() << "No matching data found to delete";
            return false;
        }

        // 4. 写回文件
        return writeDataToFile(existingData);

    } catch (const std::exception& e) {
        qWarning() << "Error deleting data:" << e.what();
        return false;
    }
}

std::vector<PolishRecord> EiJsonFile::queryByTimeRange(const QDateTime& startTime, const QDateTime& endTime)
{
    std::lock_guard<std::mutex> lck(mutex);
    std::vector<PolishRecord> result;

    try {
        //读取所有的json文件
        QJsonArray dataArry = readExistingData();

        //遍历数组,查找符合时间范围的数据
        for (const QJsonValue& value : dataArry)
        {
            if (value.isObject())
            {
                QJsonObject obj = value.toObject();
                PolishRecord data = jsonToStruct(obj);

                //检查时间是否在指定范围
                if (data.startPolishTime >= startTime && data.startPolishTime <= endTime)
                {
                    result.push_back(data);
                }
            }
        }

    } catch (const std::exception& e) {
        qWarning() << "Error querying data:" << e.what();
    }

    return result;
}

std::vector<std::pair<std::string, std::string>> EiJsonFile::getPolishFilesByTimeRange(const QDateTime& startTime, const QDateTime& endTime)
{
    std::lock_guard<std::mutex> lck(mutex);
    std::vector<std::pair<std::string, std::string>> result;

    try {
        //读取所有的json文件
        QJsonArray dataArry = readExistingData();

        //遍历数组,查找符合时间范围的数据
        for (const QJsonValue& value : dataArry)
        {
            if (value.isObject())
            {
                QJsonObject obj = value.toObject();
                PolishRecord data = jsonToStruct(obj);

                //检查时间是否在指定范围
                if (data.startPolishTime >= startTime && data.startPolishTime <= endTime)
                {
                    result.emplace_back(data.startPolishMeshFileName, data.overPolishMeshFileName);
                }
            }
        }

    } catch (const std::exception& e) {
        qWarning() << "Error querying data:" << e.what();
    }

    return result;
}

std::vector<PolishRecord> EiJsonFile::queryAll()
{
    std::lock_guard<std::mutex> lck(mutex);
    std::vector<PolishRecord> result;

    try {
        // 读取现有的JSON数据
        QJsonArray dataArray = readExistingData();

        // 遍历数组，转换所有数据
        for (const QJsonValue& value : dataArray) {
            if (value.isObject()) {
                QJsonObject obj = value.toObject();
                result.push_back(jsonToStruct(obj));
            }
        }

        qDebug() << "Found" << result.size() << "total records";

    } catch (const std::exception& e) {
        qWarning() << "Error querying all data:" << e.what();
    }

    return result;
}



////////////////////////////////////////////////////////////


std::atomic<ConfigJsonFile*> ConfigJsonFile::m_instance{nullptr};
std::mutex ConfigJsonFile::m_instanceMutex;

ConfigJsonFile* ConfigJsonFile::getInstance()
{
    ConfigJsonFile* tmp = m_instance.load(std::memory_order_acquire);
    if (tmp == nullptr) {
        std::lock_guard<std::mutex> lock(m_instanceMutex);
        tmp = m_instance.load(std::memory_order_relaxed);
        if (tmp == nullptr) {
            tmp = new ConfigJsonFile();
            m_instance.store(tmp, std::memory_order_release);
        }
    }
    return tmp;
}

void ConfigJsonFile::createConfig()
{
    std::lock_guard<std::mutex> lock(mutex);

    QFile file(filename);
    if (file.exists()) {
        return;
    }

    if (!writeConfigObject(defaultConfigObject())) {
        qWarning() << "Failed to create default config file:" << filename;
    } else {
        qDebug() << "Created default config file:" << filename;
    }
}

TcpConfig ConfigJsonFile::getTcpConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    TcpConfig config = defaultTcpConfig();
    QJsonObject tcpObj = root.value("tcp").toObject();

    if (tcpObj.contains("ip") && tcpObj.value("ip").isString()) {
        config.ip = tcpObj.value("ip").toString();
    }
    if (tcpObj.contains("port") && tcpObj.value("port").isDouble()) {
        config.port = tcpObj.value("port").toInt();
    }

    return config;
}

WebSocketConfig ConfigJsonFile::getWebSocketConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    WebSocketConfig config = defaultWebSocketConfig();
    QJsonObject wsObj = root.value("websocket").toObject();

    if (wsObj.contains("ip") && wsObj.value("ip").isString()) {
        config.ip = wsObj.value("ip").toString();
    }
    if (wsObj.contains("port") && wsObj.value("port").isDouble()) {
        config.port = wsObj.value("port").toInt();
    }

    return config;
}

MannagerConfig ConfigJsonFile::getManagerConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    MannagerConfig config = defaultManagerConfig();
    QJsonObject managerObj = root.value("manager").toObject();

    if (managerObj.contains("userName") && managerObj.value("userName").isString()) {
        config.userName = managerObj.value("userName").toString();
    }
    if (managerObj.contains("password") && managerObj.value("password").isString()) {
        config.passWord = managerObj.value("password").toString();
    }

    return config;
}

bool ConfigJsonFile::setTcpConfig(const TcpConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject tcpObj;
    tcpObj["ip"] = config.ip;
    tcpObj["port"] = config.port;
    root["tcp"] = tcpObj;

    return writeConfigObject(root);
}

bool ConfigJsonFile::setWebSocketConfig(const WebSocketConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject wsObj;
    wsObj["ip"] = config.ip;
    wsObj["port"] = config.port;
    root["websocket"] = wsObj;

    return writeConfigObject(root);
}

bool ConfigJsonFile::setManagerConfig(const MannagerConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject managerObj;
    managerObj["userName"] = config.userName;
    managerObj["password"] = config.passWord;
    root["manager"] = managerObj;

    return writeConfigObject(root);
}

FileStorageConfig ConfigJsonFile::getFileStorageConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    FileStorageConfig config = defaultFileStorageConfig();
    QJsonObject fileObj = root.value("fileStorage").toObject();

    if (fileObj.contains("saveDir") && fileObj.value("saveDir").isString()) {
        const QString saveDir = fileObj.value("saveDir").toString().trimmed();
        if (!saveDir.isEmpty()) {
            config.saveDir = saveDir;
        }
    }

    return config;
}

QString ConfigJsonFile::getFileSaveDir()
{
    return getFileStorageConfig().saveDir;
}

bool ConfigJsonFile::setFileStorageConfig(const FileStorageConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject fileObj;
    fileObj["saveDir"] = config.saveDir;
    root["fileStorage"] = fileObj;

    return writeConfigObject(root);
}

bool ConfigJsonFile::setFileSaveDir(const QString& path)
{
    FileStorageConfig config = getFileStorageConfig();
    config.saveDir = path.trimmed();
    return setFileStorageConfig(config);
}

RobotScriptConfig ConfigJsonFile::getRobotScriptConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    RobotScriptConfig config = defaultRobotScriptConfig();
    QJsonObject scriptObj = root.value("robotScript").toObject();

    if (scriptObj.contains("launchKukaScript") && scriptObj.value("launchKukaScript").isString()) {
        const QString launchScript = scriptObj.value("launchKukaScript").toString().trimmed();
        if (!launchScript.isEmpty()) {
            config.launchKukaScript = launchScript;
        }
    }
    if (scriptObj.contains("stopKukaScript") && scriptObj.value("stopKukaScript").isString()) {
        const QString stopScript = scriptObj.value("stopKukaScript").toString().trimmed();
        if (!stopScript.isEmpty()) {
            config.stopKukaScript = stopScript;
        }
    }

    return config;
}

QString ConfigJsonFile::getLaunchKukaScript()
{
    return getRobotScriptConfig().launchKukaScript;
}

QString ConfigJsonFile::getStopKukaScript()
{
    return getRobotScriptConfig().stopKukaScript;
}

bool ConfigJsonFile::setRobotScriptConfig(const RobotScriptConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject scriptObj;
    scriptObj["launchKukaScript"] = config.launchKukaScript;
    scriptObj["stopKukaScript"] = config.stopKukaScript;
    root["robotScript"] = scriptObj;

    return writeConfigObject(root);
}

bool ConfigJsonFile::setLaunchKukaScript(const QString& path)
{
    RobotScriptConfig config = getRobotScriptConfig();
    config.launchKukaScript = path.trimmed();
    return setRobotScriptConfig(config);
}

bool ConfigJsonFile::setStopKukaScript(const QString& path)
{
    RobotScriptConfig config = getRobotScriptConfig();
    config.stopKukaScript = path.trimmed();
    return setRobotScriptConfig(config);
}

QJsonObject ConfigJsonFile::readConfigObject()
{
    QFile file(filename);

    if (!file.exists()) {
        QJsonObject defaults = defaultConfigObject();
        if (!writeConfigObject(defaults)) {
            qWarning() << "Failed to write default config when file missing:" << filename;
        }
        return defaults;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open config file for reading:" << filename;
        QJsonObject defaults = defaultConfigObject();
        if (!writeConfigObject(defaults)) {
            qWarning() << "Failed to restore default config after read error:" << filename;
        }
        return defaults;
    }

    QByteArray data = file.readAll();
    file.close();

    if (data.isEmpty()) {
        QJsonObject defaults = defaultConfigObject();
        if (!writeConfigObject(defaults)) {
            qWarning() << "Failed to restore default config for empty file:" << filename;
        }
        return defaults;
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "JSON parse error for config file:" << parseError.errorString();
        QJsonObject defaults = defaultConfigObject();
        if (!writeConfigObject(defaults)) {
            qWarning() << "Failed to restore default config after parse error:" << filename;
        }
        return defaults;
    }

    QJsonObject root = doc.object();
    bool updated = false;

    if (!root.contains("tcp") || !root.value("tcp").isObject()) {
        root["tcp"] = defaultConfigObject().value("tcp").toObject();
        updated = true;
    }
    if (!root.contains("websocket") || !root.value("websocket").isObject()) {
        root["websocket"] = defaultConfigObject().value("websocket").toObject();
        updated = true;
    }
    if (!root.contains("manager") || !root.value("manager").isObject()) {
        root["manager"] = defaultConfigObject().value("manager").toObject();
        updated = true;
    }
    if (!root.contains("fileStorage") || !root.value("fileStorage").isObject()) {
        root["fileStorage"] = defaultConfigObject().value("fileStorage").toObject();
        updated = true;
    } else {
        QJsonObject fileObj = root.value("fileStorage").toObject();
        if (!fileObj.contains("saveDir") || !fileObj.value("saveDir").isString()) {
            fileObj["saveDir"] = defaultFileStorageConfig().saveDir;
            root["fileStorage"] = fileObj;
            updated = true;
        }
    }
    if (!root.contains("robotScript") || !root.value("robotScript").isObject()) {
        root["robotScript"] = defaultConfigObject().value("robotScript").toObject();
        updated = true;
    } else {
        QJsonObject scriptObj = root.value("robotScript").toObject();
        const RobotScriptConfig defaultScriptConfig = defaultRobotScriptConfig();
        if (!scriptObj.contains("launchKukaScript") || !scriptObj.value("launchKukaScript").isString()) {
            scriptObj["launchKukaScript"] = defaultScriptConfig.launchKukaScript;
            updated = true;
        }
        if (!scriptObj.contains("stopKukaScript") || !scriptObj.value("stopKukaScript").isString()) {
            scriptObj["stopKukaScript"] = defaultScriptConfig.stopKukaScript;
            updated = true;
        }
        root["robotScript"] = scriptObj;
    }
    if (!root.contains("timeout") || !root.value("timeout").isObject()) {
        root["timeout"] = defaultConfigObject().value("timeout").toObject();
        updated = true;
    }
    if (!root.contains("materialCartPos") || !root.value("materialCartPos").isObject()) {
        root["materialCartPos"] = defaultConfigObject().value("materialCartPos").toObject();
        updated = true;
    }
    if (!root.contains("3DBox") || !root.value("3DBox").isObject()) {
        root["3DBox"] = defaultConfigObject().value("3DBox").toObject();
        updated = true;
    }
    if (!root.contains("rotationCount") || !root.value("rotationCount").isDouble()) {
        root["rotationCount"] = defaultConfigObject().value("rotationCount").toInt();
        updated = true;
    }
    if (!root.contains("discChangeDuration") || !root.value("discChangeDuration").isDouble()) {
        root["discChangeDuration"] = 0;
        updated = true;
    }
    if (!root.contains("polishDuration") || !root.value("polishDuration").isDouble()) {
        root["polishDuration"] = 0;
        updated = true;
    }
    if (!root.contains("workpiecePolishDuration") || !root.value("workpiecePolishDuration").isDouble()) {
        root["workpiecePolishDuration"] = 0;
        updated = true;
    }
    if (!root.contains("lastCalibrationDate") || !root.value("lastCalibrationDate").isString()) {
        root["lastCalibrationDate"] = defaultLastCalibrationDate().toString(Qt::ISODate);
        updated = true;
    }
    if (!root.contains("lastDiskDetectDate") || !root.value("lastDiskDetectDate").isString()) {
        root["lastDiskDetectDate"] = defaultLastDiskDetectDate().toString(Qt::ISODate);
        updated = true;
    }

    if (updated) {
        writeConfigObject(root);
    }

    return root;
}

bool ConfigJsonFile::writeConfigObject(const QJsonObject& obj)
{
    QFileInfo fileInfo(filename);
    QDir dir = fileInfo.absoluteDir();
    if (!dir.exists() && !dir.mkpath(".")) {
        qWarning() << "Cannot create directory for config file:" << dir.absolutePath();
        return false;
    }

    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Cannot open config file for writing:" << filename;
        return false;
    }

    QJsonDocument doc(obj);
    QByteArray data = doc.toJson(QJsonDocument::Indented);
    qint64 bytesWritten = file.write(data);
    file.close();

    if (bytesWritten == -1) {
        qWarning() << "Error writing to config file:" << filename;
        return false;
    }

    return true;
}

QJsonObject ConfigJsonFile::defaultConfigObject() const
{
    QJsonObject root;

    const TcpConfig tcpConfig = defaultTcpConfig();
    QJsonObject tcpObj;
    tcpObj["ip"] = tcpConfig.ip;
    tcpObj["port"] = tcpConfig.port;
    root["tcp"] = tcpObj;

    const WebSocketConfig wsConfig = defaultWebSocketConfig();
    QJsonObject wsObj;
    wsObj["ip"] = wsConfig.ip;
    wsObj["port"] = wsConfig.port;
    root["websocket"] = wsObj;

    const MannagerConfig managerConfig = defaultManagerConfig();
    QJsonObject managerObj;
    managerObj["userName"] = managerConfig.userName;
    managerObj["password"] = managerConfig.passWord;
    root["manager"] = managerObj;

    const FileStorageConfig fileConfig = defaultFileStorageConfig();
    QJsonObject fileObj;
    fileObj["saveDir"] = fileConfig.saveDir;
    root["fileStorage"] = fileObj;

    const RobotScriptConfig scriptConfig = defaultRobotScriptConfig();
    QJsonObject scriptObj;
    scriptObj["launchKukaScript"] = scriptConfig.launchKukaScript;
    scriptObj["stopKukaScript"] = scriptConfig.stopKukaScript;
    root["robotScript"] = scriptObj;

    const CommTimeOutConfig toConfig = defaultCommTimeOutConfig();
    QJsonObject toObj;
    toObj["cameraWarmTimeOut"] = toConfig.cameraWarmTimeOut;
    toObj["cameraCalibrationTimeOut"] = toConfig.cameraCalibrationTimeOut;
    toObj["cameraCaptureTimeOut"] = toConfig.cameraCaptureTimeOut;
    root["timeout"] = toObj;

    const MaterialCartPos posConfig = defaultMaterialCartPos();
    QJsonObject posObj;
    posObj["startPos"] = posConfig.startPos;
    posObj["feedingPos1"] = posConfig.feedingPos1;
    posObj["feedingPos2"] = posConfig.feedingPos2;
    posObj["forwardDis"] = posConfig.forwardDis;
    posObj["defaultRotationAngle"] = posConfig.defaultRotationAngle;
    posObj["fineTuneRotationAngle"] = posConfig.fineTuneRotationAngle;
    root["materialCartPos"] = posObj;

    const Ei3DBox boxConfig = default3DBox();
    QJsonObject boxObj;
    boxObj["x_min"] = boxConfig.x_min;
    boxObj["x_max"] = boxConfig.x_max;
    boxObj["y_min"] = boxConfig.y_min;
    boxObj["y_max"] = boxConfig.y_max;
    boxObj["z_min"] = boxConfig.z_min;
    boxObj["z_max"] = boxConfig.z_max;
    root["3DBox"] = boxObj;

    root["rotationCount"] = 0;

    // 换盘时长（秒），默认0
    root["discChangeDuration"] = 0;

    // 当前打磨时长（秒），默认0（换盘检测用）
    root["polishDuration"] = 0;

    // 工件累计打磨时长（秒），默认0（出料时清零）
    root["workpiecePolishDuration"] = 0;

    // 上一次标定日期，精确到日
    root["lastCalibrationDate"] = defaultLastCalibrationDate().toString(Qt::ISODate);

    // 上一次圆盘检测日期，精确到日
    root["lastDiskDetectDate"] = defaultLastDiskDetectDate().toString(Qt::ISODate);

    return root;
}

TcpConfig ConfigJsonFile::defaultTcpConfig() const
{
    return TcpConfig{QStringLiteral("127.0.0.1"), 12345};
}

WebSocketConfig ConfigJsonFile::defaultWebSocketConfig() const
{
    return WebSocketConfig{QStringLiteral("127.0.0.1"), 9090};
}

MannagerConfig ConfigJsonFile::defaultManagerConfig() const
{
    return MannagerConfig{QStringLiteral("admin"), QStringLiteral("123456")};
}

FileStorageConfig ConfigJsonFile::defaultFileStorageConfig() const
{
    return FileStorageConfig{QDir::currentPath() + QStringLiteral("/ws")};
}

RobotScriptConfig ConfigJsonFile::defaultRobotScriptConfig() const
{
    return RobotScriptConfig{QStringLiteral("/home/user/ws/docker/launch_kuka.sh"),
                             QStringLiteral("/home/user/ws/docker/stop_kuka.sh")};
}

CommTimeOutConfig ConfigJsonFile::defaultCommTimeOutConfig() const
{
    return CommTimeOutConfig{0, 0, 0};
}

MaterialCartPos ConfigJsonFile::defaultMaterialCartPos() const
{
    return MaterialCartPos{0.00, 0.00, 0.00, 0.00, 0.00, 0.00};
}

Ei3DBox ConfigJsonFile::default3DBox() const
{
    return Ei3DBox{1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
}

QDate ConfigJsonFile::defaultLastCalibrationDate() const
{
    // 默认日期：2025-12-01
    return QDate(2025, 12, 1);
}

QDate ConfigJsonFile::defaultLastDiskDetectDate() const
{
    // 默认日期：过去的日期，确保首次一定会执行圆盘检测
    return QDate(2025, 1, 1);
}

QDate ConfigJsonFile::getLastCalibrationDate()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QDate date = defaultLastCalibrationDate();
    if (root.contains("lastCalibrationDate") && root.value("lastCalibrationDate").isString()) {
        const QString dateStr = root.value("lastCalibrationDate").toString();
        const QDate parsed = QDate::fromString(dateStr, Qt::ISODate);
        if (parsed.isValid()) {
            date = parsed;
        }
    }

    return date;
}

bool ConfigJsonFile::setLastCalibrationDate(const QDate& date)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["lastCalibrationDate"] = date.toString(Qt::ISODate);

    return writeConfigObject(root);
}

QDate ConfigJsonFile::getLastDiskDetectDate()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QDate date = defaultLastDiskDetectDate();
    if (root.contains("lastDiskDetectDate") && root.value("lastDiskDetectDate").isString()) {
        const QString dateStr = root.value("lastDiskDetectDate").toString();
        const QDate parsed = QDate::fromString(dateStr, Qt::ISODate);
        if (parsed.isValid()) {
            date = parsed;
        }
    }

    return date;
}

bool ConfigJsonFile::setLastDiskDetectDate(const QDate& date)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["lastDiskDetectDate"] = date.toString(Qt::ISODate);

    return writeConfigObject(root);
}

struct CommTimeOutConfig ConfigJsonFile::getCommTimeOutConfig()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    CommTimeOutConfig config = defaultCommTimeOutConfig();
    QJsonObject toObj = root.value("timeout").toObject();

    if (toObj.contains("cameraWarmTimeOut") && toObj.value("cameraWarmTimeOut").isDouble()) {
        config.cameraWarmTimeOut = toObj.value("cameraWarmTimeOut").toInt();
    }
    if (toObj.contains("cameraCalibrationTimeOut") && toObj.value("cameraCalibrationTimeOut").isDouble()) {
        config.cameraCalibrationTimeOut = toObj.value("cameraCalibrationTimeOut").toInt();
    }
    if (toObj.contains("cameraCaptureTimeOut") && toObj.value("cameraCaptureTimeOut").isDouble()) {
        config.cameraCaptureTimeOut = toObj.value("cameraCaptureTimeOut").toInt();
    }

    return config;
}

bool ConfigJsonFile::setCommTimeOutConfig(const struct CommTimeOutConfig& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject toObj;
    toObj["cameraWarmTimeOut"] = config.cameraWarmTimeOut;
    toObj["cameraCalibrationTimeOut"] = config.cameraCalibrationTimeOut;
    toObj["cameraCaptureTimeOut"] = config.cameraCaptureTimeOut;
    root["timeout"] = toObj;

    return writeConfigObject(root);
}

int ConfigJsonFile::getCameraWarmTimeOut()
{
    return getCommTimeOutConfig().cameraWarmTimeOut;
}

int ConfigJsonFile::getCameraCalibrationTimeOut()
{
    return getCommTimeOutConfig().cameraCalibrationTimeOut;
}

int ConfigJsonFile::getCameraCaptureTimeOut()
{
    return getCommTimeOutConfig().cameraCaptureTimeOut;
}

bool ConfigJsonFile::setCameraWarmTimeOut(int value)
{
    CommTimeOutConfig config = getCommTimeOutConfig();
    config.cameraWarmTimeOut = value;
    return setCommTimeOutConfig(config);
}

bool ConfigJsonFile::setCameraCalibrationTimeOut(int value)
{
    CommTimeOutConfig config = getCommTimeOutConfig();
    config.cameraCalibrationTimeOut = value;
    return setCommTimeOutConfig(config);
}

bool ConfigJsonFile::setCameraCaptureTimeOut(int value)
{
    CommTimeOutConfig config = getCommTimeOutConfig();
    config.cameraCaptureTimeOut = value;
    return setCommTimeOutConfig(config);
}

MaterialCartPos ConfigJsonFile::getMaterialCartPos()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    MaterialCartPos config = defaultMaterialCartPos();
    QJsonObject posObj = root.value("materialCartPos").toObject();

    if (posObj.contains("startPos") && posObj.value("startPos").isDouble()) {
        config.startPos = posObj.value("startPos").toDouble();
    }
    if (posObj.contains("feedingPos1") && posObj.value("feedingPos1").isDouble()) {
        config.feedingPos1 = posObj.value("feedingPos1").toDouble();
    }
    if (posObj.contains("feedingPos2") && posObj.value("feedingPos2").isDouble()) {
        config.feedingPos2 = posObj.value("feedingPos2").toDouble();
    }
    if (posObj.contains("forwardDis") && posObj.value("forwardDis").isDouble()) {
        config.forwardDis = posObj.value("forwardDis").toDouble();
    }
    if (posObj.contains("defaultRotationAngle") && posObj.value("defaultRotationAngle").isDouble()) {
        config.defaultRotationAngle = posObj.value("defaultRotationAngle").toDouble();
    }
    if (posObj.contains("fineTuneRotationAngle") && posObj.value("fineTuneRotationAngle").isDouble()) {
        config.fineTuneRotationAngle = posObj.value("fineTuneRotationAngle").toDouble();
    }

    return config;
}

bool ConfigJsonFile::setMaterialCartPos(const MaterialCartPos& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject posObj;
    posObj["startPos"] = config.startPos;
    posObj["feedingPos1"] = config.feedingPos1;
    posObj["feedingPos2"] = config.feedingPos2;
    posObj["forwardDis"] = config.forwardDis;
    posObj["defaultRotationAngle"] = config.defaultRotationAngle;
    posObj["fineTuneRotationAngle"] = config.fineTuneRotationAngle;
    root["materialCartPos"] = posObj;

    return writeConfigObject(root);
}

Ei3DBox ConfigJsonFile::get3DBox()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    Ei3DBox config = default3DBox();
    QJsonObject boxObj = root.value("3DBox").toObject();

    if (boxObj.contains("x_min") && boxObj.value("x_min").isDouble()) {
        config.x_min = boxObj.value("x_min").toDouble();
    }
    if (boxObj.contains("x_max") && boxObj.value("x_max").isDouble()) {
        config.x_max = boxObj.value("x_max").toDouble();
    }
    if (boxObj.contains("y_min") && boxObj.value("y_min").isDouble()) {
        config.y_min = boxObj.value("y_min").toDouble();
    }
    if (boxObj.contains("y_max") && boxObj.value("y_max").isDouble()) {
        config.y_max = boxObj.value("y_max").toDouble();
    }
    if (boxObj.contains("z_min") && boxObj.value("z_min").isDouble()) {
        config.z_min = boxObj.value("z_min").toDouble();
    }
    if (boxObj.contains("z_max") && boxObj.value("z_max").isDouble()) {
        config.z_max = boxObj.value("z_max").toDouble();
    }

    return config;
}

bool ConfigJsonFile::set3DBox(const Ei3DBox& config)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    QJsonObject boxObj;
    boxObj["x_min"] = config.x_min;
    boxObj["x_max"] = config.x_max;
    boxObj["y_min"] = config.y_min;
    boxObj["y_max"] = config.y_max;
    boxObj["z_min"] = config.z_min;
    boxObj["z_max"] = config.z_max;
    root["3DBox"] = boxObj;

    return writeConfigObject(root);
}

int ConfigJsonFile::getRotationCount()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    int rotationCount = 0;
    if (root.contains("rotationCount") && root.value("rotationCount").isDouble()) {
        rotationCount = root.value("rotationCount").toInt();
    }

    return rotationCount;
}

bool ConfigJsonFile::setRotationCount(int value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["rotationCount"] = value;

    return writeConfigObject(root);
}

int ConfigJsonFile::getDiscChangeDuration()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    int duration = 0;
    if (root.contains("discChangeDuration") && root.value("discChangeDuration").isDouble()) {
        duration = root.value("discChangeDuration").toInt();
    }

    return duration;
}

bool ConfigJsonFile::setDiscChangeDuration(int value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["discChangeDuration"] = value;

    return writeConfigObject(root);
}

int ConfigJsonFile::getPolishDuration()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    int duration = 0;
    if (root.contains("polishDuration") && root.value("polishDuration").isDouble()) {
        duration = root.value("polishDuration").toInt();
    }

    return duration;
}

bool ConfigJsonFile::setPolishDuration(int value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["polishDuration"] = value;

    return writeConfigObject(root);
}

int ConfigJsonFile::getWorkpiecePolishDuration()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    int duration = 0;
    if (root.contains("workpiecePolishDuration") && root.value("workpiecePolishDuration").isDouble()) {
        duration = root.value("workpiecePolishDuration").toInt();
    }

    return duration;
}

bool ConfigJsonFile::setWorkpiecePolishDuration(int value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    root["workpiecePolishDuration"] = value;

    return writeConfigObject(root);
}

double ConfigJsonFile::getDefaultRotationAngle()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    double angle = 0.0;
    QJsonObject posObj = root.value("materialCartPos").toObject();

    if (posObj.contains("defaultRotationAngle") && posObj.value("defaultRotationAngle").isDouble()) {
        angle = posObj.value("defaultRotationAngle").toDouble();
    }

    return angle;
}

bool ConfigJsonFile::setDefaultRotationAngle(double value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    // 读取整个MaterialCartPos对象
    QJsonObject posObj = root.value("materialCartPos").toObject();

    // 修改默认旋转角度
    posObj["defaultRotationAngle"] = value;

    // 写回
    root["materialCartPos"] = posObj;

    return writeConfigObject(root);
}

double ConfigJsonFile::getFineTuneRotationAngle()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    double angle = 0.0;
    QJsonObject posObj = root.value("materialCartPos").toObject();

    if (posObj.contains("fineTuneRotationAngle") && posObj.value("fineTuneRotationAngle").isDouble()) {
        angle = posObj.value("fineTuneRotationAngle").toDouble();
    }

    return angle;
}

bool ConfigJsonFile::setFineTuneRotationAngle(double value)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject root = readConfigObject();

    // 读取整个MaterialCartPos对象
    QJsonObject posObj = root.value("materialCartPos").toObject();

    // 修改微调旋转角度
    posObj["fineTuneRotationAngle"] = value;

    // 写回
    root["materialCartPos"] = posObj;

    return writeConfigObject(root);
}


////////////////////////////////////////////////////////////

std::atomic<PersonalInfoJsonFile*> PersonalInfoJsonFile::m_instance{nullptr};
std::mutex PersonalInfoJsonFile::m_instanceMutex;

PersonalInfoJsonFile* PersonalInfoJsonFile::getInstance()
{
    PersonalInfoJsonFile* tmp = m_instance.load(std::memory_order_acquire);
    if (tmp == nullptr) {
        std::lock_guard<std::mutex> lock(m_instanceMutex);
        tmp = m_instance.load(std::memory_order_relaxed);
        if (tmp == nullptr) {
            tmp = new PersonalInfoJsonFile();
            m_instance.store(tmp, std::memory_order_release);
        }
    }
    return tmp;
}


bool PersonalInfoJsonFile::addPerson(const PersonInfo& info)
{
    std::lock_guard<std::mutex> lock(mutex);

    QJsonArray array = readDataFromFile();

    // 检查账号是否已存在
    for (const QJsonValue& val : array) {
        if (val.isObject()) {
            if (val.toObject()["personalAccount"].toString() == info.personalAccount) {
                qWarning() << "Person account already exists:" << info.personalAccount;
                return false;
            }
        }
    }

    array.append(structToJson(info));
    return writeDataToFile(array);
}

bool PersonalInfoJsonFile::deletePerson(const QString& account)
{
    std::lock_guard<std::mutex> lock(mutex);

    QJsonArray array = readDataFromFile();
    bool found = false;

    for (int i = 0; i < array.size(); ++i) {
        QJsonObject obj = array[i].toObject();
        if (obj["personalAccount"].toString() == account) {
            array.removeAt(i);
            found = true;
            break;
        }
    }

    if (found) {
        return writeDataToFile(array);
    } else {
        qWarning() << "Person not found to delete:" << account;
        return false;
    }
}

bool PersonalInfoJsonFile::updatePerson(const PersonInfo& info)
{
    std::lock_guard<std::mutex> lock(mutex);

    QJsonArray array = readDataFromFile();
    bool found = false;

    for (int i = 0; i < array.size(); ++i) {
        QJsonObject obj = array[i].toObject();
        if (obj["personalAccount"].toString() == info.personalAccount) {
            // 更新信息
            obj["personalPSWD"] = info.personalPSWD;
            obj["personalName"] = info.personalName;
            array[i] = obj;
            found = true;
            break;
        }
    }

    if (found) {
        return writeDataToFile(array);
    } else {
        qWarning() << "Person not found to update:" << info.personalAccount;
        return false;
    }
}

PersonInfo PersonalInfoJsonFile::getPerson(const QString& account)
{
    std::lock_guard<std::mutex> lock(mutex);

    QJsonArray array = readDataFromFile();

    for (const QJsonValue& val : array) {
        QJsonObject obj = val.toObject();
        if (obj["personalAccount"].toString() == account) {
            return jsonToStruct(obj);
        }
    }

    return PersonInfo(); // 返回空结构体
}

std::vector<PersonInfo> PersonalInfoJsonFile::getAllPersons()
{
    std::lock_guard<std::mutex> lock(mutex);

    QJsonArray array = readDataFromFile();
    std::vector<PersonInfo> result;

    for (const QJsonValue& val : array) {
        if (val.isObject()) {
            result.push_back(jsonToStruct(val.toObject()));
        }
    }

    return result;
}

QJsonArray PersonalInfoJsonFile::readDataFromFile()
{
    QFile file(filename);
    if (!file.exists()) {
        return QJsonArray();
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open person info file:" << filename;
        return QJsonArray();
    }

    QByteArray data = file.readAll();
    file.close();

    if (data.isEmpty()) return QJsonArray();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        qWarning() << "Error parsing person info JSON:" << error.errorString();
        return QJsonArray();
    }

    return doc.array();
}

bool PersonalInfoJsonFile::writeDataToFile(const QJsonArray& dataArray)
{
    QFileInfo fileInfo(filename);
    QDir dir = fileInfo.absoluteDir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Cannot write to person info file:" << filename;
        return false;
    }

    QJsonDocument doc(dataArray);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

QJsonObject PersonalInfoJsonFile::structToJson(const PersonInfo& info) const
{
    QJsonObject obj;
    obj["personalAccount"] = info.personalAccount;
    obj["personalPSWD"] = info.personalPSWD;
    obj["personalName"] = info.personalName;
    return obj;
}

PersonInfo PersonalInfoJsonFile::jsonToStruct(const QJsonObject& obj) const
{
    PersonInfo info;
    if (obj.contains("personalAccount")) info.personalAccount = obj["personalAccount"].toString();
    if (obj.contains("personalPSWD")) info.personalPSWD = obj["personalPSWD"].toString();
    if (obj.contains("personalName")) info.personalName = obj["personalName"].toString();
    return info;
}
