#include "settingspage.h"
#include "ui_settingspage.h"

#include <QMessageBox>
#include <QFileDialog>
#include <QTimer>
#include <iostream>
#include <sstream>
#include <QThread>
#include <QStandardPaths>
#include <QJsonObject>
#include <QJsonDocument>
#include <QDateTime>
#include <QProcess>

#include "helper/log/logger.h"
#include "helper/config/eijsonfile.h"
#include "personnelmanagerdialog.h"



SettingsPage::SettingsPage(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::SettingsPage)
    , paramSendTimer(nullptr)
    , currentParamIndex(0) {
    ui->setupUi(this);
    initWidget();
    loadSettings();

    // 初始化定时器
    paramSendTimer = new QTimer(this);
    paramSendTimer->setSingleShot(true);
    connect(paramSendTimer, &QTimer::timeout, this, &SettingsPage::sendParamsSequentially);
}

SettingsPage::~SettingsPage() {
    if (paramSendTimer) {
        paramSendTimer->stop();
        delete paramSendTimer;
    }
    delete ui;
}

void SettingsPage::initWidget()
{
    ui->lineSpaceDSBox->setRange(-1, 1);
    ui->lineSpaceDSBox->setDecimals(3);
    ui->lineSpaceDSBox->setSingleStep(0.001);

    ui->pointSpaceDSBox->setRange(-1, 1);
    ui->pointSpaceDSBox->setDecimals(3);
    ui->pointSpaceDSBox->setSingleStep(0.001);

    ui->minHoleSizeDSBox->setRange(-1, 1);
    ui->minHoleSizeDSBox->setDecimals(3);
    ui->minHoleSizeDSBox->setSingleStep(0.001);

    ui->gratingDirectionDSBox->setRange(0, 360);
    ui->gratingDirectionDSBox->setDecimals(3);
    ui->gratingDirectionDSBox->setSingleStep(0.001);

    ui->toolToSurfaceOffsetDSBox->setRange(-1, 1);
    ui->toolToSurfaceOffsetDSBox->setDecimals(3);
    ui->toolToSurfaceOffsetDSBox->setSingleStep(0.001);

    ui->edgeRemoveValueSBox->setRange(-10, 10);

    ui->edgeLineRemoveValueSBox->setRange(-10, 10);

    ui->rotationSpeedDSBox->setRange(-10000, 10000);
    ui->rotationSpeedDSBox->setDecimals(3);
    ui->rotationSpeedDSBox->setSingleStep(0.001);

    ui->polishPowerDSBox->setRange(0, 100);
    ui->polishPowerDSBox->setDecimals(3);
    ui->polishPowerDSBox->setSingleStep(0.001);

#if VERSION_2_6_2
    ui->grindTcpSpeedDSBox->setRange(0, 10);
    ui->grindTcpSpeedDSBox->setDecimals(3);
    ui->grindTcpSpeedDSBox->setSingleStep(0.001);

    ui->travelTcpSpeedDSBox->setRange(0, 10);
    ui->travelTcpSpeedDSBox->setDecimals(3);
    ui->travelTcpSpeedDSBox->setSingleStep(0.001);

    ui->alphaDegDSBox->setRange(0, 90);
    ui->alphaDegDSBox->setDecimals(1);
    ui->alphaDegDSBox->setSingleStep(0.1);
#else
    ui->tabWidget->removeTab(ui->tabWidget->indexOf(ui->tab_tcpSpeed));
#endif

    ui->spinBox_startPos->setRange(-100.0, 100.0);
    ui->spinBox_feedingPos1->setRange(-100.0, 100.0);
    ui->spinBox_feedingPos2->setRange(-100.0, 100.0);
    ui->spinBox_forwardDis->setRange(-100.0, 100.0);

    robotConnectStatus(false);

    ui->lineSpaceDSBox->setValue(0.003);
    ui->pointSpaceDSBox->setValue(0.003);
    ui->minHoleSizeDSBox->setValue(0.001);
    ui->gratingDirectionDSBox->setValue(180);
    ui->toolToSurfaceOffsetDSBox->setValue(-0.002);
    ui->edgeRemoveValueSBox->setValue(6);
    ui->edgeLineRemoveValueSBox->setValue(4);

    ui->rotationSpeedDSBox->setValue(3500);
    ui->polishPowerDSBox->setValue(25);
#if VERSION_2_6_2
    ui->grindTcpSpeedDSBox->setValue(0.1);
    ui->travelTcpSpeedDSBox->setValue(0.2);
    ui->alphaDegDSBox->setValue(0.0);
#endif

    ui->joint6MinPosDSBox->setRange(-360, 360);
    ui->joint6MinPosDSBox->setDecimals(2);
    ui->joint6MinPosDSBox->setSingleStep(0.1);
    ui->joint6MinPosDSBox->setValue(0.0);

    ui->joint6MaxPosDSBox->setRange(-360, 360);
    ui->joint6MaxPosDSBox->setDecimals(2);
    ui->joint6MaxPosDSBox->setSingleStep(0.1);
    ui->joint6MaxPosDSBox->setValue(0.0);


    ui->pushButton_back->setIcon(QIcon(":/icon/icons/back.png"));
    ui->pushButton_back->setIconSize(QSize(40,40));
    ui->pushButton_back->setFixedSize(60, 60);

    // 管理员设置放入滚动区域后，去掉滚动区域默认白底，保持与旁边配置项背景一致
    ui->scrollArea_admin->setFrameShape(QFrame::NoFrame);
    ui->scrollArea_admin->setStyleSheet("QScrollArea { background: transparent; border: none; } QScrollArea > QWidget > QWidget { background: transparent; }");
    ui->scrollArea_admin->viewport()->setStyleSheet("background: transparent;");

    // 设置视觉连接配置和机器人连接配置宽度一致，保持左右对齐
    ui->horizontalLayout_connection->setStretchFactor(ui->groupBox_tcp, 1);
    ui->horizontalLayout_connection->setStretchFactor(ui->groupBox_ws, 1);

    // 设置两个滚动区域宽度一致，低分辨率时内容通过滚动区域查看
    ui->horizontalLayout_4->setStretchFactor(ui->scrollArea_admin, 1);
    ui->horizontalLayout_4->setStretchFactor(ui->scrollArea_materialCart, 1);
}

void SettingsPage::loadSettings() {

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    jsonfile->createConfig();

    TcpConfig tcpconfig = jsonfile->getTcpConfig();
    WebSocketConfig websocketconfig = jsonfile->getWebSocketConfig();

    ui->lineEdit_tcp_ip->setText(tcpconfig.ip);
    ui->lineEdit_tcp_port->setText(QString::number(tcpconfig.port));

    ui->lineEdit_ws_ip->setText(websocketconfig.ip);
    ui->lineEdit_ws_port->setText(QString::number(websocketconfig.port));

    ui->spinBox_camera_warmup->setValue(jsonfile->getCameraWarmTimeOut());
    ui->spinBox_camera_calib->setValue(jsonfile->getCameraCalibrationTimeOut());
    ui->spinBox_camera_photo->setValue(jsonfile->getCameraCaptureTimeOut());

    ui->spinBox_discChangeDuration->setValue(jsonfile->getDiscChangeDuration());

    MaterialCartPos cartPos = jsonfile->getMaterialCartPos();
    ui->spinBox_startPos->setValue(cartPos.startPos);
    ui->spinBox_feedingPos1->setValue(cartPos.feedingPos1);
    ui->spinBox_feedingPos2->setValue(cartPos.feedingPos2);
    ui->spinBox_forwardDis->setValue(cartPos.forwardDis);
    ui->spinBox_rotationCount->setValue(jsonfile->getRotationCount());
    ui->spinBox_defaultRotationAngle->setValue(cartPos.defaultRotationAngle);
    ui->spinBox_fineTuneRotationAngle->setValue(cartPos.fineTuneRotationAngle);

}


void SettingsPage::on_pushButton_back_clicked()
{
    emit backRequested();
}

void SettingsPage::on_refreshBtn_clicked()
{
    loadSettings();
    emit sendGetAllParam();

    QMessageBox::information(this, "消息", "刷新成功");
}

void SettingsPage::on_showDataBtn_clicked()
{
    //  执行bash指令
    QProcess::startDetached("/opt/trace_analyzer_venv/bin/python /home/ws/scripts/TraceAnalyzer_optimized.py", QStringList());
}

void SettingsPage::on_restartVisionBtn_clicked()
{
    //  执行bash指令

    QProcess::startDetached("sudo systemctl restart polish-vision.service", QStringList());
    Logger::instance().log(spdlog::level::level_enum::info, "", "Executed Linux command: sudo systemctl restart polish-vision.service");
}

void SettingsPage::on_confirmChangeTcpBtn_clicked()
{
    if (ui->lineEdit_tcp_ip->text().isEmpty() or ui->lineEdit_tcp_port->text().isEmpty()){
        QMessageBox::critical(this, "错误", "数据不能为空");
        return;
    }

    TcpConfig config;
    config.ip = ui->lineEdit_tcp_ip->text();
    config.port = ui->lineEdit_tcp_port->text().toInt();

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setTcpConfig(config);

    QMessageBox::information(this, "消息", ok ? "tcp配置修改成功,重连生效" : "tcp配置修改失败");
}

void SettingsPage::on_confirmChangeWSBtn_clicked()
{
    if (ui->lineEdit_ws_ip->text().isEmpty() or ui->lineEdit_ws_port->text().isEmpty()){
        QMessageBox::critical(this, "错误", "数据不能为空");
        return;
    }

    WebSocketConfig config;
    config.ip = ui->lineEdit_ws_ip->text();
    config.port = ui->lineEdit_ws_port->text().toInt();

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setWebSocketConfig(config);

    QMessageBox::information(this, "消息", ok ? "websocket配置修改成功，重连生效" : "websocket为配置修改失败");
}

void SettingsPage::on_confirmChangeMannageBtn_clicked()
{
    if (ui->lineEdit_admin_pw->text().isEmpty() or ui->lineEdit_admin_pw_2->text().isEmpty()){
        QMessageBox::critical(this, "错误", "数据不能为空");
        return;
    }

    if (ui->lineEdit_admin_pw->text() != ui->lineEdit_admin_pw_2->text())
    {
        QMessageBox::critical(this, "错误", "两次新密码不同，请重新输入");
        ui->lineEdit_admin_pw->clear();
        ui->lineEdit_admin_pw_2->clear();
        return;
    }

    MannagerConfig config;
    config.userName = "admin";
    config.passWord = ui->lineEdit_admin_pw->text();

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setManagerConfig(config);
    QMessageBox::information(this, "消息", ok ? "管理员密码修改成功" : "管理员密码修改失败");
    ui->lineEdit_admin_pw->clear();
    ui->lineEdit_admin_pw_2->clear();
}

void SettingsPage::on_btnManagePersonnel_clicked()
{
    PersonnelManagerDialog dlg(this);
    dlg.exec();
}

void SettingsPage::on_confirmCameraWarmupBtn_clicked()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setCameraWarmTimeOut(ui->spinBox_camera_warmup->value());

    if (ok)
        QMessageBox::information(this, "消息", "参数设置成功");
    else
        QMessageBox::critical(this, "错误", "参数设置失败");
}

void SettingsPage::on_confirmCameraCalibBtn_clicked()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setCameraCalibrationTimeOut(ui->spinBox_camera_calib->value());

    if (ok)
        QMessageBox::information(this, "消息", "参数设置成功");
    else
        QMessageBox::critical(this, "错误", "参数设置失败");
}

void SettingsPage::on_confirmCameraPhotoBtn_clicked()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setCameraCaptureTimeOut(ui->spinBox_camera_photo->value());

    if (ok)
        QMessageBox::information(this, "消息", "参数设置成功");
    else
        QMessageBox::critical(this, "错误", "参数设置失败");
}

void SettingsPage::on_confirmDiscChangeDurationBtn_clicked()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    bool ok = jsonfile->setDiscChangeDuration(ui->spinBox_discChangeDuration->value());

    if (ok)
        QMessageBox::information(this, "消息", "换盘时长设置成功");
    else
        QMessageBox::critical(this, "错误", "换盘时长设置失败");
}

void SettingsPage::on_confirmMaterialCartBtn_clicked()
{
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();

    MaterialCartPos cartPos;
    cartPos.startPos = ui->spinBox_startPos->value();
    cartPos.feedingPos1 = ui->spinBox_feedingPos1->value();
    cartPos.feedingPos2 = ui->spinBox_feedingPos2->value();
    cartPos.forwardDis = ui->spinBox_forwardDis->value();
    cartPos.defaultRotationAngle = ui->spinBox_defaultRotationAngle->value();
    cartPos.fineTuneRotationAngle = ui->spinBox_fineTuneRotationAngle->value();

    bool ok1 = jsonfile->setMaterialCartPos(cartPos);
    bool ok2 = jsonfile->setRotationCount(ui->spinBox_rotationCount->value());

    if (ok1 && ok2)
        QMessageBox::information(this, "消息", "牵引电机与旋转电机配置修改成功");
    else
        QMessageBox::critical(this, "错误", "配置修改失败");
}



void SettingsPage::recvServiceResponseSlot(const QString& paramName, const bool& flag)
{
    if (flag)
    {
//        QMessageBox::information(this, "消息", paramName+"参数设置成功!");
    }else {
//        QMessageBox::critical(this, "错误", paramName+"参数设置失败");
    }
}

void SettingsPage::on_selectFileBtn_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(
                this, "选择PLY文件", "", "PLY文件(*.ply)");

    if (!fileName.isEmpty()) {
        ui->meshFileLineEdit->setText(fileName);
    }
}

void SettingsPage::on_confirmFileBtn_clicked()
{
    QFile file(ui->meshFileLineEdit->text());
    if (!file.exists())
    {
        QMessageBox::critical(this, "错误", "文件不存在");
        return;
    }
    emit sendMeshFileSig(ui->meshFileLineEdit->text());
    QMessageBox::information(this, "消息", "文件选择成功");
}

void SettingsPage::on_lineSpaceOKBtn_clicked()
{
    emit sendLineSpaceSig(ui->lineSpaceDSBox->value());
}

void SettingsPage::on_pointSpaceOKBtn_clicked()
{
    emit sendPointSpaceSig(ui->pointSpaceDSBox->value());
}

void SettingsPage::on_minHoleSizeOKBtn_clicked()
{
    emit sendMinHoleSizeSig(ui->minHoleSizeDSBox->value());
}

void SettingsPage::on_gratingDirectionOKBtn_clicked()
{
    emit sendGratingDirectionSig(ui->gratingDirectionDSBox->value()*PI/180);
}

void SettingsPage::on_toolToSurfaceOffsetOKBtn_clicked()
{
    emit sendToolToSurfaceOffsetSig(ui->toolToSurfaceOffsetDSBox->value());
}

void SettingsPage::on_edgeRemoveValueOKBtn_clicked()
{
    emit sendEdgeRemoveValueSig(ui->edgeRemoveValueSBox->value());
}

void SettingsPage::on_edgeLineRemoveValueOKBtn_clicked()
{
    emit sendEdgeLineRemoveValueSig(ui->edgeLineRemoveValueSBox->value());
}

void SettingsPage::on_rotationSpeedOKBtn_clicked()
{
    emit sendRotationSpeedSig(ui->rotationSpeedDSBox->value());
}

void SettingsPage::on_alphaDegOKBtn_clicked()
{
    emit sendAlphaDegSig(90.0 - ui->alphaDegDSBox->value());
}

void SettingsPage::on_polishPowerOKBtn_clicked()
{
    emit sendPolishPowerSig(ui->polishPowerDSBox->value());
}

#if VERSION_2_6_2
void SettingsPage::on_grindTcpSpeedOKBtn_clicked()
{
    emit sendGrindTcpSpeedSig(ui->grindTcpSpeedDSBox->value());
}

void SettingsPage::on_travelTcpSpeedOKBtn_clicked()
{
    emit sendTravelTcpSpeedSig(ui->travelTcpSpeedDSBox->value());
}
#endif

void SettingsPage::on_joint6LimitsOKBtn_clicked()
{
    double minRad = ui->joint6MinPosDSBox->value() * PI / 180.0;
    double maxRad = ui->joint6MaxPosDSBox->value() * PI / 180.0;
    emit sendJoint6LimitsSig(minRad, maxRad);
}

void SettingsPage::on_startGenerateSurfacePointsBtn_clicked()
{
    NoetherParams params;
    params.raster_spacing = ui->lineSpaceDSBox->value();
    params.point_spacing = ui->pointSpaceDSBox->value();
    params.raster_rot_offset = ui->gratingDirectionDSBox->value()*PI/180;
    params.min_hole_size = ui->minHoleSizeDSBox->value();
    params.tool_offset = ui->toolToSurfaceOffsetDSBox->value();
    params.crop_points = ui->edgeRemoveValueSBox->value();
    params.crop_lines = ui->edgeLineRemoveValueSBox->value();

    std::stringstream info;
    info<<"===mesh表面点生成参数列表===\n";
//    info << std::fixed << std::setprecision(6);
    info<<"线间距:"<<params.raster_spacing<<"\n";
    info<<"点间距:"<<params.point_spacing<<"\n";
    info<<"光栅方向:"<<params.raster_rot_offset<<"\n";
    info<<"最小孔洞:"<<params.min_hole_size<<"\n";
    info<<"工具到表面偏移:"<<params.tool_offset<<"\n";
    info<<"边缘点去除:"<<params.crop_points<<"\n";
    info<<"边缘线去除:"<<params.crop_lines<<"\n\n";

    QMessageBox::StandardButton reply = QMessageBox::question(
                nullptr,
                "确定生成表面点",
                QString::fromStdString(info.str()),
                QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes)
    {
        emit sendNoetherParamsSig(params);
    }

}

void SettingsPage::on_startPlaneExecutBtn_clicked()
{
    DescartesParams params;
    params.grinding_speed = ui->rotationSpeedDSBox->value();
    params.grinding_power = ui->polishPowerDSBox->value();

    std::stringstream info;
    info<<"===规划执行参数列表===\n";
    info<<"转速:"<<params.grinding_speed<<"\n";
    info<<"打磨力:"<<params.grinding_power<<"\n";
#if VERSION_2_6_2
    info<<"打磨段TCP速度:"<<ui->grindTcpSpeedDSBox->value()<<" m/s\n";
    info<<"空行程TCP速度:"<<ui->travelTcpSpeedDSBox->value()<<" m/s\n";
#endif
    info<<"\n";

    QMessageBox::StandardButton reply = QMessageBox::question(
                nullptr,
                "确定规划执行",
                QString::fromStdString(info.str()),
                QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes)
    {
        emit sendRotationSpeedSig(ui->rotationSpeedDSBox->value());
        QThread::msleep(100);
        emit sendPolishPowerSig(ui->polishPowerDSBox->value());
        QThread::msleep(100);
#if VERSION_2_6_2
        emit sendGrindTcpSpeedSig(ui->grindTcpSpeedDSBox->value());
        QThread::msleep(100);
        emit sendTravelTcpSpeedSig(ui->travelTcpSpeedDSBox->value());
        QThread::msleep(100);
#endif
        emit sendDescartesParamsSig(params);
    }
}

void SettingsPage::sendAllParams()
{
    // 重置索引，开始异步发送参数序列
    currentParamIndex = 0;
    sendParamsSequentially();
}

void SettingsPage::sendParamsSequentially()
{
    // 根据当前索引发送对应的参数
    switch (currentParamIndex) {
        case 0:
            emit sendLineSpaceSig(ui->lineSpaceDSBox->value());
            break;
        case 1:
            emit sendPointSpaceSig(ui->pointSpaceDSBox->value());
            break;
        case 2:
            emit sendMinHoleSizeSig(ui->minHoleSizeDSBox->value());
            break;
        case 3:
            emit sendGratingDirectionSig(ui->gratingDirectionDSBox->value()*PI/180);
            break;
        case 4:
            emit sendToolToSurfaceOffsetSig(ui->toolToSurfaceOffsetDSBox->value());
            break;
        case 5:
            emit sendEdgeRemoveValueSig(ui->edgeRemoveValueSBox->value());
            break;
        case 6:
            emit sendEdgeLineRemoveValueSig(ui->edgeLineRemoveValueSBox->value());
            break;
        case 7:
            emit sendRotationSpeedSig(ui->rotationSpeedDSBox->value());
            break;
        case 8:
            emit sendPolishPowerSig(ui->polishPowerDSBox->value());
            break;
#if VERSION_2_6_2
        case 9:
            emit sendGrindTcpSpeedSig(ui->grindTcpSpeedDSBox->value());
            break;
        case 10:
            emit sendTravelTcpSpeedSig(ui->travelTcpSpeedDSBox->value());
            break;
        case 11:
            emit sendJoinRasterStrategySig(0);          // 默认值
            break;
        case 12:
            emit sendMinSegmentSizeSig(0.03);           // 默认值
            break;
        case 13:
            emit sendSearchRadiusSig(0.015);            // 默认值
            break;
        case 14:
            emit sendPlanningGroupSig("manipulator_grinding");      // 默认参数
            break;
        case 15:
            emit sendPositionalToleranceSig(0);                     // 默认参数
            break;
        case 16:
            emit sendPositionalToleranceIncSig(0);                  // 默认参数
            break;
        case 17:
            emit sendRollOrientationToleranceSig(0);                // 默认参数
            break;
        case 18:
            emit sendPitchOrientationToleranceSig(0);               // 默认参数
            break;
        case 19:
            emit sendYawOrientationToleranceSig(6.28319);           // 默认参数
            break;
        case 20:
            emit sendOrientationToleranceIncSig(0.174533);          // 默认参数
            break;
        case 21:
            emit sendAvoidCollisionsSig(true);                      // 默认参数
            break;
        case 22:
            emit sendJumpThresholdSig(3);                           // 默认参数
            break;
        case 23:
            emit sendEefStepSig(0.02);                              // 默认参数
            break;
#else
        case 9:
            emit sendJoinRasterStrategySig(0);          // 默认值
            break;
        case 10:
            emit sendMinSegmentSizeSig(0.03);           // 默认值
            break;
        case 11:
            emit sendSearchRadiusSig(0.015);            // 默认值
            break;
        case 12:
            emit sendPlanningGroupSig("manipulator_grinding");      // 默认参数
            break;
        case 13:
            emit sendPositionalToleranceSig(0);                     // 默认参数
            break;
        case 14:
            emit sendPositionalToleranceIncSig(0);                  // 默认参数
            break;
        case 15:
            emit sendRollOrientationToleranceSig(0);                // 默认参数
            break;
        case 16:
            emit sendPitchOrientationToleranceSig(0);               // 默认参数
            break;
        case 17:
            emit sendYawOrientationToleranceSig(6.28319);           // 默认参数
            break;
        case 18:
            emit sendOrientationToleranceIncSig(0.174533);          // 默认参数
            break;
        case 19:
            emit sendAvoidCollisionsSig(true);                      // 默认参数
            break;
        case 20:
            emit sendJumpThresholdSig(3);                           // 默认参数
            break;
        case 21:
            emit sendEefStepSig(0.02);                              // 默认参数
            break;
#endif
        default:
            // 所有参数发送完成
            return;
    }

    // 递增索引
    currentParamIndex++;

    // 如果还有更多参数要发送，100ms 后继续
#if VERSION_2_6_2
    if (currentParamIndex <= 23) {
#else
    if (currentParamIndex <= 21) {
#endif
        paramSendTimer->start(100);
    }
}

void SettingsPage::recvGetParamResponseSlot(const QString& paramName, const QString& value)
{
    if (paramName == "/noether_params/raster_spacing")
        ui->lineSpaceDSBox->setValue(value.toDouble());
    else if (paramName == "/noether_params/point_spacing")
        ui->pointSpaceDSBox->setValue(value.toDouble());
    else if (paramName == "/noether_params/min_hole_size")
        ui->minHoleSizeDSBox->setValue(value.toDouble());
    else if (paramName == "/noether_params/raster_rot_offset")
        ui->gratingDirectionDSBox->setValue(value.toDouble()*180/PI);
    else if (paramName == "/noether_params/tool_offset")
        ui->toolToSurfaceOffsetDSBox->setValue(value.toDouble());
    else if (paramName == "/noether_params/crop_points")
        ui->edgeRemoveValueSBox->setValue(value.toInt());
    else if (paramName == "/noether_params/crop_lines")
        ui->edgeLineRemoveValueSBox->setValue(value.toInt());
    else if (paramName == "/grinding_speed")
        ui->rotationSpeedDSBox->setValue(value.toDouble());
    else if (paramName == "/alpha_deg")
        ui->alphaDegDSBox->setValue(90.0 - value.toDouble());
    else if (paramName == "/grinding_power")
        ui->polishPowerDSBox->setValue(value.toDouble());
#if VERSION_2_6_2
    else if (paramName == "/execution_params/grind_tcp_speed")
        ui->grindTcpSpeedDSBox->setValue(value.toDouble());
    else if (paramName == "/execution_params/travel_tcp_speed")
        ui->travelTcpSpeedDSBox->setValue(value.toDouble());
#endif
}

void SettingsPage::robotConnectStatus(const bool& flag)
{
    ui->selectFileBtn->setEnabled(flag);
    ui->confirmFileBtn->setEnabled(flag);
    ui->lineSpaceOKBtn->setEnabled(flag);
    ui->pointSpaceOKBtn->setEnabled(flag);
    ui->minHoleSizeOKBtn->setEnabled(flag);
    ui->gratingDirectionOKBtn->setEnabled(flag);
    ui->toolToSurfaceOffsetOKBtn->setEnabled(flag);
    ui->edgeRemoveValueOKBtn->setEnabled(flag);
    ui->edgeLineRemoveValueOKBtn->setEnabled(flag);
    ui->rotationSpeedOKBtn->setEnabled(flag);
    ui->polishPowerOKBtn->setEnabled(flag);
#if VERSION_2_6_2
    ui->grindTcpSpeedOKBtn->setEnabled(flag);
    ui->travelTcpSpeedOKBtn->setEnabled(flag);
    ui->alphaDegOKBtn->setEnabled(flag);
#endif
    ui->joint6LimitsOKBtn->setEnabled(flag);
    ui->startGenerateSurfacePointsBtn->setEnabled(flag);
    ui->startPlaneExecutBtn->setEnabled(flag);
}

void SettingsPage::on_fileExportBtn_clicked()
{
    // 获取桌面路径（跨平台）
    QString desktopPath = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (desktopPath.isEmpty()) {
        QMessageBox::critical(this, "错误", "无法获取桌面路径");
        return;
    }

    // 生成文件名（带时间戳）
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    QString fileName = desktopPath + "/mesh_surface_params_" + timestamp + ".json";

    // 收集mesh表面点生成参数
    QJsonObject paramsObj;
    paramsObj["raster_spacing"] = ui->lineSpaceDSBox->value();
    paramsObj["point_spacing"] = ui->pointSpaceDSBox->value();
    paramsObj["min_hole_size"] = ui->minHoleSizeDSBox->value();
    paramsObj["raster_rot_offset"] = ui->gratingDirectionDSBox->value();
    paramsObj["tool_offset"] = ui->toolToSurfaceOffsetDSBox->value();
    paramsObj["crop_points"] = ui->edgeRemoveValueSBox->value();
    paramsObj["crop_lines"] = ui->edgeLineRemoveValueSBox->value();

    // 添加描述信息
    QJsonObject descObj;
    descObj["raster_spacing"] = "线间距(m)";
    descObj["point_spacing"] = "点间距(m)";
    descObj["min_hole_size"] = "最小孔洞大小(m)";
    descObj["raster_rot_offset"] = "光栅方向(°)";
    descObj["tool_offset"] = "工具到表面偏移(m)";
    descObj["crop_points"] = "边缘点去除";
    descObj["crop_lines"] = "边缘线去除";

    // 创建根对象
    QJsonObject rootObj;
    rootObj["export_time"] = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    rootObj["description"] = "Mesh表面点生成配置参数";
    rootObj["parameters"] = paramsObj;
    rootObj["parameter_descriptions"] = descObj;

    // 转换为JSON文档
    QJsonDocument doc(rootObj);

    // 写入文件
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "错误", "无法创建文件：" + fileName);
        return;
    }

    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    QMessageBox::information(this, "成功", "配置参数已导出到：\n" + fileName);
}

