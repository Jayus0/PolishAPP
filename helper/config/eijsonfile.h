#ifndef EIJSONFILE_H
#define EIJSONFILE_H

#include <QString>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include <QDate>
#include <mutex>
#include <vector>
#include <atomic>
#include <memory>
#include <vector>

#include "helper/common/eicommon.h"


//历史数据文件
class EiJsonFile
{
public:
    EiJsonFile(const EiJsonFile& obj) = delete;
    EiJsonFile& operator = (const EiJsonFile& obj) = delete;

    // 获取单例实例（双重检锁实现）
    static EiJsonFile* getInstance();

private:
    EiJsonFile() = default;
    ~EiJsonFile() = default;

public:
    //保存数据
    bool saveData(const PolishRecord& pr);

    //根据时间查询数据范围
    std::vector<PolishRecord> queryByTimeRange(const QDateTime& startTime, const QDateTime& endTime);

    //查询所有数据
    std::vector<PolishRecord> queryAll();

    //删除指定数据
    bool deleteData(const PolishRecord& data);

    std::vector<std::pair<std::string, std::string>> getPolishFilesByTimeRange(const QDateTime& startTime, const QDateTime& endTime);


private:
    bool writeDataToFile(const QJsonArray& dataArray);
    QJsonObject structToJson(const PolishRecord& data) const;
    PolishRecord jsonToStruct(const QJsonObject& jsonObj) const;
    QJsonArray readExistingData();
    // 比较两个JSON对象是否相等
    bool compareJsonObjects(const QJsonObject& obj1, const QJsonObject& obj2) const;

private:
    QString filename = "polishRecord.json";
    std::mutex mutex;

    // 双重检锁所需的静态成员
    static std::atomic<EiJsonFile*> m_instance;
    static std::mutex m_instanceMutex;
};


//配置文件
class ConfigJsonFile
{
public:
    ConfigJsonFile(const ConfigJsonFile& obj) = default;
    ConfigJsonFile& operator = (const ConfigJsonFile& obj) = delete;
    static ConfigJsonFile* getInstance();
private:
    ConfigJsonFile() = default;
    ~ConfigJsonFile() = default;

public:
    void createConfig();

    TcpConfig getTcpConfig();
    WebSocketConfig getWebSocketConfig();
    MannagerConfig getManagerConfig();
    FileStorageConfig getFileStorageConfig();
    RobotScriptConfig getRobotScriptConfig();
    QString getFileSaveDir();
    QString getLaunchKukaScript();
    QString getStopKukaScript();
    // 上一次标定日期（精确到日）
    QDate getLastCalibrationDate();

    // 上一次圆盘检测日期（精确到日）
    QDate getLastDiskDetectDate();
    bool setLastDiskDetectDate(const QDate& date);

    bool setTcpConfig(const TcpConfig& config);
    bool setWebSocketConfig(const WebSocketConfig& config);
    bool setManagerConfig(const MannagerConfig& config);
    bool setFileStorageConfig(const FileStorageConfig& config);
    bool setRobotScriptConfig(const RobotScriptConfig& config);
    bool setFileSaveDir(const QString& path);
    bool setLaunchKukaScript(const QString& path);
    bool setStopKukaScript(const QString& path);
    // 设置上一次标定日期
    bool setLastCalibrationDate(const QDate& date);

    int getCameraWarmTimeOut();
    int getCameraCalibrationTimeOut();
    int getCameraCaptureTimeOut();

    bool setCameraWarmTimeOut(int value);
    bool setCameraCalibrationTimeOut(int value);
    bool setCameraCaptureTimeOut(int value);

    MaterialCartPos getMaterialCartPos();
    bool setMaterialCartPos(const MaterialCartPos& config);

    Ei3DBox get3DBox();
    bool set3DBox(const Ei3DBox& config);

    int getRotationCount();
    bool setRotationCount(int value);

    // 换盘时长（秒）
    int getDiscChangeDuration();
    bool setDiscChangeDuration(int value);

    // 当前打磨时长（秒）—— 用于换盘检测，换盘后清零
    int getPolishDuration();
    bool setPolishDuration(int value);

    // 工件累计打磨时长（秒）—— 用于显示，仅出料时清零
    int getWorkpiecePolishDuration();
    bool setWorkpiecePolishDuration(int value);

    // 单独访问旋转角度参数的便捷方法
    double getDefaultRotationAngle();
    bool setDefaultRotationAngle(double value);

    double getFineTuneRotationAngle();
    bool setFineTuneRotationAngle(double value);

private:
    QJsonObject readConfigObject();
    bool writeConfigObject(const QJsonObject& obj);
    QJsonObject defaultConfigObject() const;
    TcpConfig defaultTcpConfig() const;
    WebSocketConfig defaultWebSocketConfig() const;
    MannagerConfig defaultManagerConfig() const;
    FileStorageConfig defaultFileStorageConfig() const;
    RobotScriptConfig defaultRobotScriptConfig() const;
    CommTimeOutConfig defaultCommTimeOutConfig() const;
    MaterialCartPos defaultMaterialCartPos() const;
    Ei3DBox default3DBox() const;
    QDate defaultLastCalibrationDate() const;
    QDate defaultLastDiskDetectDate() const;
    CommTimeOutConfig getCommTimeOutConfig();
    bool setCommTimeOutConfig(const struct CommTimeOutConfig& config);

private:
    QString filename = "config.json";
    std::mutex mutex;

    static std::atomic<ConfigJsonFile*> m_instance;
    static std::mutex m_instanceMutex;
};


//人员信息文件
class PersonalInfoJsonFile
{
public:
    PersonalInfoJsonFile(const PersonalInfoJsonFile& obj) = default;
    PersonalInfoJsonFile& operator = (const PersonalInfoJsonFile& obj) = delete;
    static PersonalInfoJsonFile* getInstance();
private:
    PersonalInfoJsonFile() = default;
    ~PersonalInfoJsonFile() = default;

public:
    // 添加人员信息
    bool addPerson(const PersonInfo& info);

    // 删除人员信息 (根据账号)
    bool deletePerson(const QString& account);

    // 修改人员信息 (根据账号修改密码或名称)
    bool updatePerson(const PersonInfo& info);

    // 获取单个人员信息
    PersonInfo getPerson(const QString& account);

    // 获取所有人员信息列表
    std::vector<PersonInfo> getAllPersons();

private:
    // 辅助函数：读写文件和转换
    QJsonArray readDataFromFile();
    bool writeDataToFile(const QJsonArray& dataArray);
    QJsonObject structToJson(const PersonInfo& info) const;
    PersonInfo jsonToStruct(const QJsonObject& obj) const;

private:
    QString filename = "personalInfo.json";
    std::mutex mutex;

    static std::atomic<PersonalInfoJsonFile*> m_instance;
    static std::mutex m_instanceMutex;

};
#endif // EIJSONFILE_H
