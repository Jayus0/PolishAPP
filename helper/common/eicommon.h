#ifndef EICOMMON_H
#define EICOMMON_H

#include <string>
#include <QDateTime>
#include <QMetaType>
#include <QVector>
#include <QVector3D>

const double PI = 3.1415926;

enum class DeviceCommStatus { UNKNOWN, OK, ERROR };

struct Ei3DBox
{
    double x_min;
    double x_max;
    double y_min;
    double y_max;
    double z_min;
    double z_max;
};
Q_DECLARE_METATYPE(Ei3DBox)

struct PolishInfo
{
    Ei3DBox box;
    std::string batching;
};
Q_DECLARE_METATYPE(PolishInfo)


struct PolishRecord
{
    std::string startPolishMeshFileName;
    std::string overPolishMeshFileName;
    std::string startPolishRGBFileName;
    std::string overPolishRGBFileName;
    QDateTime startPolishTime;
    QDateTime overPolishTime;
    QString operatorID;
    QString operatorName;
    double polishRate;
    QVector3D workpieceDimensions;
};
Q_DECLARE_METATYPE(PolishRecord)

struct RobotStatus
{
    bool isRunning;
    bool isWorking;
    int errorCode;
};
Q_DECLARE_METATYPE(RobotStatus)


enum InfoLevel
{
    INFO,
    WARNING,
    ERROR
};
Q_DECLARE_METATYPE(InfoLevel)

/*
*一次流程分为开始打磨前拍照和打磨后拍照
*/
enum TakePhotoType
{
    STARTTAKE,
    OVERTAKE
};
Q_DECLARE_METATYPE(TakePhotoType)

enum RequestType
{
    None,
    Capture,
    Warmup,
    Calibration,
    DetRadius
};
Q_DECLARE_METATYPE(RequestType)


struct TcpConfig
{
    QString ip;
    int port;
};

struct WebSocketConfig
{
    QString ip;
    int port;
};

struct MannagerConfig
{
    QString userName;
    QString passWord;
};

struct FileStorageConfig
{
    QString saveDir;
};

struct RobotScriptConfig
{
    QString launchKukaScript;
    QString stopKukaScript;
};

struct CommTimeOutConfig
{
    int cameraWarmTimeOut;
    int cameraCalibrationTimeOut;
    int cameraCaptureTimeOut;
};

//小车进入物料区位置
struct MaterialCartPos
{
    double startPos;                //相对位置
    double feedingPos1;             //相对位置
    double feedingPos2;             //相对位置
    double forwardDis;              //绝对位置(前进为正，后退为负)
    double defaultRotationAngle;    //默认旋转角度(°)
    double fineTuneRotationAngle;   //微调旋转角度(°)
};

struct PersonInfo
{
    QString personalAccount;
    QString personalPSWD;
    QString personalName;
};

//表面点生成需要的参数
struct NoetherParams
{
    double raster_spacing;      //线间距
    double point_spacing;       //点间距
    double raster_rot_offset;   //光栅方向
    double min_hole_size;       //最小孔洞大小
    double tool_offset;         //工具到表面偏移
    int crop_points;            //边缘点去除
    int crop_lines;             //边缘线去除
    int join_raster_strategy = 0;   //默认值
    double min_segment_size = 0.03;    //默认值
    double search_radius = 0.015;       //默认值
};
Q_DECLARE_METATYPE(NoetherParams)

//规划打磨所需要的参数
struct DescartesParams
{
    QString planning_group = "manipulator_grinding";             //默认参数
    double positional_tolerance = 0;        //默认参数
    double positional_tolerance_inc = 0;    //默认参数
    double roll_orientation_tolerance = 0;  //默认参数
    double pitch_orientation_tolerance = 0; //默认参数
    double yaw_orientation_tolerance = 6.28319;   //默认参数
    double orientation_tolerance_inc = 0.174533;   //默认参数
    bool avoid_collisions = true;              //默认参数
    double jump_threshold = 3;              //默认参数
    double eef_step = 0.02;                    //默认参数
    double grinding_speed;              //转速
    double grinding_power;              //打磨力
};
Q_DECLARE_METATYPE(DescartesParams)

// 工件信息结构体
struct WorkpieceInfo
{
    QString filename;
    int head;      // 头部
    int face;      // 面部
    bool is_new;   // 是否是个新工件
    float rotation_axis_point_x;
    float rotation_axis_point_y;
    float rotation_axis_point_z;

    QVector<QVector3D> points;
};
Q_DECLARE_METATYPE(WorkpieceInfo)


#endif // EICOMMON_H
