#include "dashboardpage.h"
#include "ui_dashboardpage.h"
#include <QPushButton>
#include <QDebug>
#include <QMessageBox>
#include <QDir>
#include <QMouseEvent>
#include <QDateTime>
#include <QColor>
#include <QTimer>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QVBoxLayout>
#include <QDialog>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QApplication>
#include <QScreen>
#include <QtGlobal>
#include <QSplitter>
#include <sstream>
#include <iostream>
#include "helper/log/logger.h"
#include "helper/config/eijsonfile.h"

DashboardPage::DashboardPage(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::DashboardPage)
    , currentCalibTipNumber(1) {
    ui->setupUi(this);

    eiVtkPtr = new EiVTKShow();
    initVtk();
    // 启动鼠标交互器
    ui->glView->setMouseTracking(true);
    ui->glView->installEventFilter(this);

    initWidget();
    processManage();

    // 恢复 splitter 状态
    restoreSplitterState();

    // 连接 splitter 的大小变化信号，用于更新 VTK 渲染窗口
    connect(ui->topRowSplitter, &QSplitter::splitterMoved,
            this, &DashboardPage::onSplitterMoved);

    // 监听应用程序状态变化（锁屏解锁、远程桌面重连后恢复VTK渲染）
    connect(qApp, &QApplication::applicationStateChanged,
            this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            if (eiVtkPtr && eiVtkPtr->getRenderWindow()) {
                eiVtkPtr->getRenderWindow()->Render();
                ui->glView->update();
            }
        }
    });

    rstatus.isRunning = false;
    rstatus.isWorking = false;
    rstatus.errorCode = 0;

    // 初始化打磨时长实时监测定时器
    polishDurationTimer = new QTimer(this);
    polishDurationTimer->setInterval(1000);  // 每秒检查一次
    connect(polishDurationTimer, &QTimer::timeout, this, &DashboardPage::onPolishDurationTimerTick);

    box.x_min = box.x_max = box.y_min = box.y_max = box.z_min = box.z_max = 0;



    ui->autoBtn->hide();
    on_autoBtn_clicked();

}

DashboardPage::~DashboardPage() {
    // 保存 splitter 状态
    saveSplitterState();

    if (eiVtkPtr)
        delete eiVtkPtr;
    delete ui;

    delete waitingMovie;
    delete waitingLabel;
    delete waitingTextLabel;

    // 清理标定提示相关控件
    delete calibTipCloseBtn;
    delete calibTipLabel;

    // 清理倒计时对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        delete countdownTimer;
    }
    if (countdownDialog) {
        countdownDialog->close();
        delete countdownDialog;
    }
}

void DashboardPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);

    if (waitingLabel && waitingLabel->isVisible()) {
        waitingLabel->setGeometry(rect());
    }

    if (waitingTextLabel && waitingTextLabel->isVisible()) {
        // 将文字标签放置在动画下方
        QRect windowRect = rect();
        int textHeight = 60;
        int textWidth = windowRect.width() * 0.8;  // 占窗口宽度的80%
        int xPos = (windowRect.width() - textWidth) / 2;
        int yPos = windowRect.height() / 2 + 100;  // 在窗口中心下方100像素处
        waitingTextLabel->setGeometry(xPos, yPos, textWidth, textHeight);
    }

    // RGB预览小窗口跟随 glView 尺寸变化重新定位
    if (rgbPreviewLabel && rgbPreviewLabel->isVisible()) {
        updateRGBPreviewGeometry();
    }

    // 如果标定提示图片正在显示，需要重新调整布局
    if (calibTipLabel && calibTipLabel->isVisible()) {
        calibTipLabel->setGeometry(rect());

        // 重新计算图片和按钮位置
        QLabel* imageLabel = calibTipLabel->findChild<QLabel*>("calibTipImageLabel");
        if (imageLabel && imageLabel->pixmap()) {
            QSize windowSize = size();
            // 根据当前显示的图片编号加载对应的图片
            QString imagePath = (currentCalibTipNumber == 2) ? ":/icon/icons/calib_tip2.png" : ":/icon/icons/calib_tip1.png";
            QPixmap originalPixmap(imagePath);
            if (!originalPixmap.isNull()) {
                QSize imageSize = originalPixmap.size();

                // 计算缩放比例
                double scaleW = (windowSize.width() * 0.8) / imageSize.width();
                double scaleH = (windowSize.height() * 0.8) / imageSize.height();
                double scale = qMin(scaleW, scaleH);

                // 缩放图片
                QSize scaledSize = imageSize * scale;
                QPixmap scaledPixmap = originalPixmap.scaled(scaledSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                imageLabel->setPixmap(scaledPixmap);

                // 重新定位图片标签
                int x = (calibTipLabel->width() - scaledSize.width()) / 2;
                int y = (calibTipLabel->height() - scaledSize.height()) / 2;
                imageLabel->setGeometry(x, y, scaledSize.width(), scaledSize.height());

                // 重新定位关闭按钮
                int btnX = x + scaledSize.width() - calibTipCloseBtn->width() - 10;
                int btnY = y + 10;
                calibTipCloseBtn->move(btnX, btnY);
            }
        }
    }
}

bool DashboardPage::eventFilter(QObject *obj, QEvent *event)
{
    // 双击 RGB 预览小窗口：切换放大/缩小
    if (obj == rgbPreviewLabel && event->type() == QEvent::MouseButtonDblClick) {
        rgbPreviewExpanded = !rgbPreviewExpanded;
        updateRGBPreviewGeometry();
        rgbPreviewLabel->raise();
        return true;
    }

    // glView 尺寸变化（含分割条拖动）时同步更新所有叠加层位置
    if (obj == ui->glView && event->type() == QEvent::Resize) {
        if (rgbPreviewLabel && rgbPreviewLabel->isVisible()) {
            updateRGBPreviewGeometry();
        }
        if (statusOverlayLabel && statusOverlayLabel->isVisible()) {
            updateStatusOverlay();
        }
        // 不 return true，让事件继续传递给 VTK
    }

    if (obj == ui->glView && selectionMode) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                // 获取设备像素比，用于高DPI显示器的坐标转换
                qreal dpr = ui->glView->devicePixelRatioF();
                int physicalX = static_cast<int>(mouseEvent->pos().x() * dpr);
                int physicalY = static_cast<int>(mouseEvent->pos().y() * dpr);
                handleMousePress(physicalX, physicalY);
                return true;
            }
        }
        else if (event->type() == QEvent::MouseMove) {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            if (isSelecting) {
                // 获取设备像素比，用于高DPI显示器的坐标转换
                qreal dpr = ui->glView->devicePixelRatioF();
                int physicalX = static_cast<int>(mouseEvent->pos().x() * dpr);
                int physicalY = static_cast<int>(mouseEvent->pos().y() * dpr);
                handleMouseMove(physicalX, physicalY);
                return true;
            }
        }
        else if (event->type() == QEvent::MouseButtonRelease) {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton && isSelecting) {
                // 获取设备像素比，用于高DPI显示器的坐标转换
                qreal dpr = ui->glView->devicePixelRatioF();
                int physicalX = static_cast<int>(mouseEvent->pos().x() * dpr);
                int physicalY = static_cast<int>(mouseEvent->pos().y() * dpr);
                handleMouseRelease(physicalX, physicalY);
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void DashboardPage::handleMousePress(int x, int y)
{
    if (!selectionMode) return;

    isSelecting = true;

    // 获取VTK渲染窗口的实际大小（考虑高DPI缩放）
    int* renderWindowSize = eiVtkPtr->getRenderWindow()->GetSize();
    QPoint vtkPoint = eiVtkPtr->convertToVTKCoordinates(x, y, renderWindowSize[0], renderWindowSize[1]);

    selectionStart = vtkPoint;
    selectionEnd = selectionStart;

    // 开始2D矩形框选择
    eiVtkPtr->start2DRectSelection(vtkPoint.x(), vtkPoint.y());

    qDebug() << "开始2D矩形框选择，起点:" << x << y << "VTK坐标:" << vtkPoint.x() << vtkPoint.y();
}

void DashboardPage::handleMouseMove(int x, int y)
{
    if (!isSelecting) return;

    // 获取VTK渲染窗口的实际大小（考虑高DPI缩放）
    int* renderWindowSize = eiVtkPtr->getRenderWindow()->GetSize();
    QPoint vtkPoint = eiVtkPtr->convertToVTKCoordinates(x, y, renderWindowSize[0], renderWindowSize[1]);

    selectionEnd = vtkPoint;

    // 更新2D矩形框选择
    eiVtkPtr->update2DRectSelection(vtkPoint.x(), vtkPoint.y());
}

void DashboardPage::handleMouseRelease(int x, int y)
{
    if (!isSelecting) return;

    isSelecting = false;

    // 获取VTK渲染窗口的实际大小（考虑高DPI缩放）
    int* renderWindowSize = eiVtkPtr->getRenderWindow()->GetSize();
    QPoint vtkPoint = eiVtkPtr->convertToVTKCoordinates(x, y, renderWindowSize[0], renderWindowSize[1]);
    selectionEnd = vtkPoint;

    // 计算选择区域大小
    int deltaX = abs(selectionEnd.x() - selectionStart.x());
    int deltaY = abs(selectionEnd.y() - selectionStart.y());

    if (deltaX > 5 && deltaY > 5) {
        qDebug() << "2D矩形框选择完成，起点:" << selectionStart.x() << selectionStart.y()
                 << "终点:" << selectionEnd.x() << selectionEnd.y();
        if (!eiVtkPtr->getCurrentPolyData()){
            QMessageBox::warning(this, "警告", "没有加载网格数据");
            eiVtkPtr->clear2DSelectionRect();
            return;
        }

        // 完成2D矩形框选择
        box = eiVtkPtr->finish2DRectSelection();

        // 检查是否选中了面片
        if (box.x_min == box.x_max && box.y_min == box.y_max && box.z_min == box.z_max) {
            QMessageBox::information(this, "信息", "在选择区域内没有找到任何面片");
            eiVtkPtr->clear2DSelectionRect();
            return;
        }

        // 计算并显示选区物料的长宽高（单位：mm）
        double dx = (box.x_max - box.x_min) * 1000.0;
        double dy = (box.y_max - box.y_min) * 1000.0;
        double dz = (box.z_max - box.z_min) * 1000.0;
        showInfo(QString("选区尺寸 — X: %1 mm  Y: %2 mm  Z: %3 mm")
                     .arg(dx, 0, 'f', 2)
                     .arg(dy, 0, 'f', 2)
                     .arg(dz, 0, 'f', 2),
                 InfoLevel::INFO);

        // 选择完成后禁用所有交互（禁止旋转、平移、缩放）
        eiVtkPtr->disableInteraction();

    } else {
        eiVtkPtr->clear2DSelectionRect();
    }
}

void DashboardPage::initVtk()
{
    showInfo("正在添加渲染器...", InfoLevel::INFO);

    try {
        //1.VTK渲染器添加到QVTKOpenGLWidget
        //设置渲染窗口到QVTKOpenGLWidget
        ui->glView->SetRenderWindow(eiVtkPtr->getRenderWindow());

        //设置交互样式为轨迹球相机(支持旋转，缩放，平移)
        ui->glView->GetInteractor()->SetInteractorStyle(eiVtkPtr->getStyleCamera());

        //初始化更新
        ui->glView->update();

        //VTK渲染器初始化成功

        showInfo("渲染器初始化成功!",InfoLevel::INFO);

        //2.设置交互器
        if (!ui->glView->GetRenderWindow()) return;
        ui->glView->GetRenderWindow()->GetInteractor()->SetInteractorStyle(eiVtkPtr->getStyleCamera());

    } catch (const std::exception& e) {
        qDebug() << "初始化渲染器失败:" << e.what();
        QMessageBox::critical(this, "错误", QString("初始化渲染器失败: %1").arg(e.what()));

        showInfo("初始化渲染器失败!!! " + QString(e.what()) , InfoLevel::ERROR);

    }
}

void DashboardPage::initWidget()
{
    // ui->autoBtn->hide();
    // ui->testBtn->hide();
    // on_autoBtn_clicked();

#if !VERSION_2_6_2
    ui->separatorChangeControl->hide();
    ui->labelChangeControl->hide();
    ui->btnReleaseDiskClamp->hide();
    ui->btnClampDiskClamp->hide();
    ui->btnReleaseGrinderClamp->hide();
    ui->btnClampGrinderClamp->hide();
#endif

    // Initialize waiting animation
    waitingLabel = new QLabel(this);  // Parent to this (whole page)
    waitingLabel->setAlignment(Qt::AlignCenter);
    waitingLabel->setStyleSheet("background-color: rgba(0,0,0,150);");
    waitingLabel->hide();

    // Initialize waiting text label
    waitingTextLabel = new QLabel(this);
    waitingTextLabel->setAlignment(Qt::AlignCenter);
    waitingTextLabel->setText("<font color='white' size='5'><b>第一次相机预热需要等待10分钟左右</b></font>");
    waitingTextLabel->setStyleSheet("background-color: transparent; border: none;");
    waitingTextLabel->setFrameStyle(QFrame::NoFrame);
    waitingTextLabel->hide();

    waitingMovie = new QMovie(":/icon/icons/waiting_loader.gif");
    if (!waitingMovie->isValid()) {
        qDebug() << "Waiting GIF is invalid!";
    }
    waitingLabel->setMovie(waitingMovie);

    // Initialize calibration tip image overlay
    calibTipLabel = new QLabel(this);
    calibTipLabel->setAlignment(Qt::AlignCenter);
    calibTipLabel->setStyleSheet("background-color: rgba(0,0,0,180);");  // 半透明黑色背景
    calibTipLabel->setScaledContents(false);  // 保持图片原始比例
    calibTipLabel->hide();

    // Initialize calibration tip close button
    calibTipCloseBtn = new QPushButton(calibTipLabel);
    calibTipCloseBtn->setText("×");
    calibTipCloseBtn->setStyleSheet(
        "QPushButton {"
        "    background-color: rgba(255, 0, 0, 200);"
        "    color: white;"
        "    font-size: 24px;"
        "    font-weight: bold;"
        "    border: none;"
        "    border-radius: 15px;"
        "}"
        "QPushButton:hover {"
        "    background-color: rgba(255, 50, 50, 255);"
        "}"
        "QPushButton:pressed {"
        "    background-color: rgba(200, 0, 0, 255);"
        "}"
    );
    calibTipCloseBtn->setFixedSize(30, 30);
    calibTipCloseBtn->setCursor(Qt::PointingHandCursor);
    calibTipCloseBtn->hide();

    // Connect close button signal
    connect(calibTipCloseBtn, &QPushButton::clicked, this, &DashboardPage::hideCalibTipImage);

    // 流程状态 Overlay，父控件为 glView，显示在右上角
    statusOverlayLabel = new QLabel(ui->glView);
    statusOverlayLabel->setTextFormat(Qt::RichText);
    statusOverlayLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    statusOverlayLabel->setStyleSheet(
        "background-color: rgba(0,0,0,160);"
        "border: 1px solid rgba(255,255,255,80);"
        "border-radius: 4px;"
        "padding: 2px 8px;");
    statusOverlayLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    statusOverlayLabel->hide();

    // 圆点闪烁定时器（打磨中时使用）
    statusBlinkTimer = new QTimer(this);
    statusBlinkTimer->setInterval(500);
    connect(statusBlinkTimer, &QTimer::timeout, this, [this]() {
        statusBlinkVisible = !statusBlinkVisible;
        applyStatusOverlayText("打磨中", statusBlinkVisible ? "#4CAF50" : "transparent");
    });

    // RGB 图片预览小窗口，父控件为 glView，坐标系相对于 glView
    rgbPreviewLabel = new QLabel(ui->glView);
    rgbPreviewLabel->setAlignment(Qt::AlignCenter);
    rgbPreviewLabel->setStyleSheet(
        "background-color: rgba(0,0,0,180);"
        "border: 2px solid rgba(255,255,255,120);"
        "border-radius: 4px;");
    rgbPreviewLabel->setCursor(Qt::PointingHandCursor);
    rgbPreviewLabel->installEventFilter(this);
    rgbPreviewLabel->hide();

    ui->textEdit->setReadOnly(true);

    // Responsive sizing:
    // The UI was originally tuned on a 2560x1600 dev machine. On 1920x1080 devices,
    // fixed-size controls can exceed the available height (especially with the top bar),
    // causing the bottom area to be clipped. Scale key fixed-size widgets based on screen size.
    QRect screenGeo;
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        screenGeo = screen->availableGeometry();
    }

    const double designW = 2560.0;
    const double designH = 1600.0;
    double scaleW = (screenGeo.isValid() ? screenGeo.width() : 1920) / designW;
    double scaleH = (screenGeo.isValid() ? screenGeo.height() : 1080) / designH;
    double scale = qMin(scaleW, scaleH);
    scale = qBound(0.65, scale, 1.0);

    auto s = [scale](int v) { return qMax(1, qRound(v * scale)); };

    const int AUTO_ICON = s(80);
    ui->autoBtn->setIcon(QIcon(":/icon/icons/auto.png"));
    ui->autoBtn->setIconSize(QSize(AUTO_ICON, AUTO_ICON));
//    ui->autoBtn->setFixedSize(AUTO_ICON, AUTO_ICON);

    // 初始化暂停/恢复按钮
    ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_stop.png"));
    ui->pauseResumeBtn->setIconSize(QSize(AUTO_ICON, AUTO_ICON));
//    ui->pauseResumeBtn->setFixedSize(AUTO_ICON, AUTO_ICON);
//    ui->pauseResumeBtn->setEnabled(false);  // 默认禁用，只有在运行时才启用

    // 旋转控制角度已改为从配置文件读取，不再需要手动输入
    // ui->spinBoxAngle->setValue(0.0);

    const int LABEL_W = s(100);
    const int LABEL_H = s(100);
    ui->label->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label->setScaledContents(true);
    ui->label->setAlignment(Qt::AlignCenter);
//    ui->label->setFixedSize(LABEL_W, LABEL_H);
    ui->label->setFrameStyle(QFrame::NoFrame);
    ui->label->setStyleSheet("border: none;");

    ui->label_2->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_2->setScaledContents(true);
//    ui->label_2->setFixedSize(LABEL_W, LABEL_H);
    ui->label_2->setFrameStyle(QFrame::NoFrame);
    ui->label_2->setStyleSheet("border: none;");

    ui->label_3->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_3->setScaledContents(true);
//    ui->label_3->setFixedSize(LABEL_W, LABEL_H);
    ui->label_3->setFrameStyle(QFrame::NoFrame);
    ui->label_3->setStyleSheet("border: none;");

    // 设置流程按钮为圆形，文字分为上下两层
    const int BUTTON_SIZE = s(120);  // 圆形按钮的直径
    const int BUTTON_FONT_PT = qMax(10, qRound(14 * scale));
    QString circularButtonStyle = QString(
        "QPushButton {"
        "  border-radius: %1px;"
        "  min-width: %2px;"
        "  max-width: %2px;"
        "  min-height: %2px;"
        "  max-height: %2px;"
        "  font-size: %3pt;"
        "  font-weight: bold;"
        "  padding: %4px;"
        "  text-align: center;"
        "}"
    ).arg(BUTTON_SIZE / 2).arg(BUTTON_SIZE).arg(BUTTON_FONT_PT).arg(s(5));

    // 相机预热按钮
//    ui->btnWarmup->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
    ui->btnWarmup->setStyleSheet(circularButtonStyle);
    ui->btnWarmup->setText("相机\n预热");

    // 开始拍照按钮
//    ui->btnCapture->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
    ui->btnCapture->setStyleSheet(circularButtonStyle);
    ui->btnCapture->setText("开始\n拍照");

    // 选择区域按钮
//    ui->btnSelectRegion->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
    ui->btnSelectRegion->setStyleSheet(circularButtonStyle);
    ui->btnSelectRegion->setText("选择\n区域");

    // 开始打磨按钮
//    ui->btnStartGrind->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
    ui->btnStartGrind->setStyleSheet(circularButtonStyle);
    ui->btnStartGrind->setText("开始\n打磨");

//    ui->autoBtn->hide();
//    ui->testBtn->hide();

    ui->btnEndGrinding->hide();

}

void DashboardPage::updateButtonStates(bool allOk)
{
    // 如果电源关闭，所有按钮置灰
    if (!allOk) {
#if VERSION_2_6_3
        // 解锁状态下，设备异常不影响流程按钮，维持解锁并直接返回
        if (m_forceFlowUnlocked) {
            allBtnEnable(true);
            return;
        }
#endif
        ui->btnWarmup->setEnabled(false);
        ui->btnCapture->setEnabled(false);
        ui->btnSelectRegion->setEnabled(false);
        ui->btnClearSelection->setEnabled(false);
        ui->btnConfirmSelection->setEnabled(false);
        ui->btnStartGrind->setEnabled(false);

        ui->label->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
        ui->label_2->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
        ui->label_3->setPixmap(QPixmap(":/icon/icons/down_grey.png"));

    } else {
        processManage();
    }
}

void DashboardPage::burningOverSlot(const bool& flag)
{
    showInfo(flag ? "打磨完成" : "打磨失败", flag ? InfoLevel::INFO : InfoLevel::ERROR);

    // 停止打磨按钮的呼吸效果
    stopBreathing(ui->btnStartGrind);

    hideWaitingAnimation();

    // 恢复文字提示为相机预热的默认文本
    waitingTextLabel->setText("<font color='white' size='5'><b>第一次相机预热需要等待10分钟左右</b></font>");

    // 打磨成功时，累计打磨时长并检查是否需要换盘
    if (true) {
        checkPolishDuration();
    }

    if (autoEnabled){
        if (flag){
            ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
            int rotationCount = jsonfile->getRotationCount();

            int totalGrindCount = rotationCount + 1;
            showInfo(QString("打磨完成 (第 %1 次，共需 %2 次)").arg(currentGrindCount+1).arg(totalGrindCount), InfoLevel::INFO);

/*            if (rotationCount == 0) {
                // rotationCount为0，第一次打磨完成就结束流程（不旋转）
                showInfo("rotationCount=0，打磨完成，结束流程", InfoLevel::INFO);
                QMessageBox::information(this, "打磨完成", "打磨已完成");
                // 流程结束，重置状态
                resetAutoFlowState();
                currentGrindCount = 0;
            } else*/ if (currentGrindCount < rotationCount) {
                // 还需要继续循环，发送旋转指令
                showInfo(QString("准备旋转，继续第 %1 次打磨流程（当前: %2，rotationCount: %3，还需旋转 %4 次）")
                        .arg(currentGrindCount + 2)
                        .arg(currentGrindCount )
                        .arg(rotationCount)
                        .arg(rotationCount - currentGrindCount ), InfoLevel::INFO);

                handleRotationAndContinue();
                stopAllBreathing();
//                startBreathing(ui->btnWarmup);
//                ui->label->setPixmap(QPixmap(":/icon/icons/down_green.png"));
                clearDisplayedFile();
                currentAutoFlowStage = FlowStage::GRIND_DONE;
            } else {
                // 所有打磨完成，结束流程
                // currentGrindCount > rotationCount 说明已经完成了所有 (rotationCount + 1) 次打磨
                showInfo(QString("所有打磨完成（当前: %1，rotationCount: %2），结束流程").arg(currentGrindCount+1).arg(rotationCount+1), InfoLevel::INFO);
                QMessageBox::information(this, "打磨完成", QString("所有打磨已完成（共 %1 次）").arg(currentGrindCount));
                // 流程结束，重置状态
                resetAutoFlowState();
                currentGrindCount = 0;
                currentAutoFlowStage = FlowStage::IDLE;
            }
        } else {
            // 打磨失败，停止流程
            resetAutoFlowState();

            QMessageBox::critical(this, "打磨失败", "打磨失败，自动流程已停止");
        }
    } else {
        // 手动模式下的原有逻辑
#if VERSION_2_6_3
        if (!m_forceFlowUnlocked) {
#endif
            clearDisplayedFile();
            if (flag) {
                emit captureSig(TakePhotoType::OVERTAKE);
                takeType = TakePhotoType::OVERTAKE;
                clearDisplayedFile();
            } else {
                currentMaunalFlowStage = FlowStage::SELECT_REGION_DONE;
                QMessageBox::critical(this, "错误","打磨失败，请重试");
                currentMaunalFlowStage = FlowStage::IDLE;
            }
#if VERSION_2_6_3
        } else {
            // 解锁状态：保留 mesh 和图片，但仍触发重拍
            if (flag) {
                emit captureSig(TakePhotoType::OVERTAKE);
                takeType = TakePhotoType::OVERTAKE;
            } else {
                currentMaunalFlowStage = FlowStage::SELECT_REGION_DONE;
                QMessageBox::critical(this, "错误","打磨失败，请重试");
                currentMaunalFlowStage = FlowStage::IDLE;
            }
        }
#endif
    }

    processManage();
}

void DashboardPage::on_btnWarmup_clicked()
{
    if (autoEnabled){

    } else {
        emit cameraWarmupSig();
        currentMaunalFlowStage = FlowStage::WARMUP;

        showWaitingAnimation("第一次相机预热需要等待10分钟左右，请稍后...");
    }

    processManage();

}


void DashboardPage::on_btnCapture_clicked()
{
    if (!currentMeshFileName.isEmpty())
    {
        QMessageBox::StandardButton reply = QMessageBox::question(nullptr,
                                              "确认操作",
                                              "当前已有文件展示，是否继续拍照？",
                                              QMessageBox::Yes | QMessageBox::No);
                if (reply == QMessageBox::No)
                {
                    return;
                }
                clearDisplayedFile();
                hideRGBPreview();
    }

    // 显示接收数据提示
    showWaitingAnimation("接收拍照数据中...");

    if (autoEnabled){
        //todo
    } else {
        emit captureSig(TakePhotoType::STARTTAKE);
        currentMaunalFlowStage = FlowStage::CAPTURE;

        takeType = TakePhotoType::STARTTAKE;
    }

    processManage();
}

void DashboardPage::on_btnSelectRegion_clicked()
{
    if (autoEnabled){
        currentAutoFlowStage = FlowStage::SELECT_REGION;

        this->selectionMode = true;
        this->isSelecting = false;
    }else {
        currentMaunalFlowStage = FlowStage::SELECT_REGION;

        this->selectionMode = true;
        this->isSelecting = false;
    }

    processManage();
}

void DashboardPage::on_btnClearSelection_clicked()
{
    clearBox();

    selectionMode = false;
    isSelecting = false;

    eiVtkPtr->clearSelectionRectangle();
    eiVtkPtr->clear2DSelectionRect();  // 清除2D矩形框
    selectionConfirmed = false;
    ui->btnStartGrind->setEnabled(false);

    // 恢复交互功能（旋转、缩放、平移）
    eiVtkPtr->enableInteraction();

    snapshotCurrentButtonStates();
}

#if VERSION_2_6_3
void DashboardPage::on_btnUnlockFlow_toggled(bool checked)
{
    m_forceFlowUnlocked = checked;

    // 更新按钮样式，给用户明确的视觉反馈
    ui->btnUnlockFlow->setStyleSheet(
        checked
        ? "QPushButton { background-color: #e67e22; color: white; border-radius: 4px; font-weight: bold; }"
        : ""
    );

    // 统一走 processManage → getStageConfig，解锁时返回全开配置，否则恢复正常状态机
    processManage();
    showInfo(checked ? "流程已解锁：所有步骤均可操作" : "流程锁定恢复：按正常流程操作", InfoLevel::INFO);
}
#endif

void DashboardPage::on_btnConfirmSelection_clicked()
{
    selectionMode = false;
    isSelecting = false;

    // 检查是否选择了区域
    if (box.x_min == 0.00 && box.x_max == 0.00 &&
        box.y_min == 0.00 && box.y_max == 0.00 &&
        box.z_min == 0.00 && box.z_max == 0.00) {
        QMessageBox::warning(this, "警告", "没有选择区域！");
        return;
    }

    emit send3DBoxSig(box);
    showInfo("已发送选择区域请求:" + QString::number(box.x_min)+","+QString::number(box.x_max) + "," +
                                      QString::number(box.y_min)+","+QString::number(box.y_max) + "," +
                                      QString::number(box.z_min)+","+QString::number(box.z_max) + ",", InfoLevel::INFO);
    selectionConfirmed = true;
//    snapshotCurrentButtonStates();

    // 如果是自动模式下的手动选择，确认后自动进入下一步打磨流程
    if (autoEnabled && isRunning && autoModeManualSelection && currentAutoFlowStage == FlowStage::SELECT_REGION) {
        // 自动模式下手动选择确认后，自动进入打磨流程
        currentAutoFlowStage = FlowStage::GRIND;
        ui->label_3->setPixmap(QPixmap(":/icon/icons/down_green.png"));
        // 显示确认信息
        std::stringstream info;
        info <<"===手动选择区域坐标边界信息===\n";
        info << std::fixed << std::setprecision(6);
        info << "X轴范围: [" << box.x_min << ", " << box.x_max << "]\n";
        info << "Y轴范围: [" << box.y_min << ", " << box.y_max << "]\n";
        info << "Z轴范围: [" << box.z_min << ", " << box.z_max << "]\n";
        info << std::fixed << std::setprecision(2);
        info << "===选区物料尺寸===\n";
        info << "X方向(长): " << (box.x_max - box.x_min) * 1000.0 << " mm\n";
        info << "Y方向(宽): " << (box.y_max - box.y_min) * 1000.0 << " mm\n";
        info << "Z方向(高): " << (box.z_max - box.z_min) * 1000.0 << " mm\n\n";
        info << "准备开始打磨";

        showInfo(QString::fromStdString(info.str()), InfoLevel::INFO);

        // 检查机器人是否已加载mesh文件，未加载则进入等待
        if (!meshLoadedByRobot) {
            showInfo("机器人尚未加载Mesh文件，进入等待状态", InfoLevel::INFO);
            showWaitingAnimation("等待机器人加载Mesh文件...");
            currentAutoFlowStage = FlowStage::WAITING_MESH_LOAD;
            waitMeshBeforeGrinding = true;
            return;
        }

        // 发送开始打磨信号
        emit sendStartPolishInfoSig(true);
        startBreathing(ui->btnSelectRegion);
        startBreathing(ui->btnStartGrind);


        // 记录开始打磨的时间
        plrcd.startPolishTime = QDateTime::currentDateTime();
        polishStartTime = QDateTime::currentDateTime();
        if (polishDurationTimer) polishDurationTimer->start();

        showInfo("已发送打磨请求，等待打磨", InfoLevel::INFO);

        // 禁用选择相关按钮
        ui->btnSelectRegion->setEnabled(false);
        ui->btnClearSelection->setEnabled(false);
        ui->btnConfirmSelection->setEnabled(false);

        return;
    }
    if (!autoEnabled){
        currentMaunalFlowStage = FlowStage::SELECT_REGION_DONE;
    }

    processManage();
}

void DashboardPage::on_btnStartGrind_clicked()
{
    if (box.x_min == 0.00 &&
            box.x_max == 0.00 &&
            box.y_min == 0.00 &&
            box.y_max == 0.00 &&
            box.z_min == 0.00 &&
            box.z_max == 0.00)
    {
        QMessageBox::warning(this, "警告", "没有选择区域！");
        return;
    }

    std::stringstream info;
    info <<"===坐标边界信息===\n";
    info << std::fixed << std::setprecision(6);
    info << "X轴范围: [" << box.x_min << ", " << box.x_max << "]\n";
    info << "Y轴范围: [" << box.y_min << ", " << box.y_max << "]\n";
    info << "Z轴范围: [" << box.z_min << ", " << box.z_max << "]\n";
    info << std::fixed << std::setprecision(2);
    info << "===选区物料尺寸===\n";
    info << "X方向(长): " << (box.x_max - box.x_min) * 1000.0 << " mm\n";
    info << "Y方向(宽): " << (box.y_max - box.y_min) * 1000.0 << " mm\n";
    info << "Z方向(高): " << (box.z_max - box.z_min) * 1000.0 << " mm\n\n";
    QMessageBox::StandardButton reply = QMessageBox::question(
                nullptr,
                "确定打磨",
                QString::fromStdString(info.str()),
                QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes)
    {
        // 检查机器人是否已加载mesh文件
        if (!meshLoadedByRobot) {
            showInfo("错误：机器人尚未加载Mesh文件，无法开始打磨", InfoLevel::ERROR);
            QMessageBox::warning(this, "警告", "机器人尚未加载Mesh文件，请等待文件加载完成后再开始打磨");
            return;
        }

        // 如果翻转过，则面号+1
        if (hasRotatedSinceLastGrind) {
            m_face++;
            m_isNew = false;
            hasRotatedSinceLastGrind = false;
            showInfo(QString("检测到翻转操作，当前打磨第 %1 面").arg(m_face), InfoLevel::INFO);
        } else {
            showInfo(QString("当前打磨第 %1 面").arg(m_face), InfoLevel::INFO);
        }

        emit sendStartPolishInfoSig(true);
        currentMaunalFlowStage = FlowStage::GRIND;

        showInfo("已发送打磨请求,等待打磨.",InfoLevel::INFO);
        showInfo(QString::fromStdString(info.str()), InfoLevel::INFO);

        plrcd.workpieceDimensions.setX((box.x_max - box.x_min) * 1000.0) ;
        plrcd.workpieceDimensions.setY((box.y_max - box.y_min) * 1000.0) ;
        plrcd.workpieceDimensions.setZ((box.z_max - box.z_min) * 1000.0) ;
        //记录开始打磨的时间
        plrcd.startPolishTime = QDateTime::currentDateTime();
        polishStartTime = QDateTime::currentDateTime();
        if (polishDurationTimer) polishDurationTimer->start();

    }
    processManage();
}


void DashboardPage::recvCarMoveOverSlot(const bool& flag)
{

}

void DashboardPage::recvMotorRotationOverSlot(const bool& flag)
{
    if (autoEnabled){
        if (currentAutoFlowStage == FlowStage::GRIND_DONE){
            //showInfo(flag? "电机旋转成功!" : "电机旋转失败!", flag ? InfoLevel::INFO : InfoLevel::ERROR);
            if (flag){
                showInfo("电机旋转成功", InfoLevel::INFO);
                currentGrindCount++;
                emit cameraWarmupSig();
                currentAutoFlowStage = FlowStage::WARMUP;
                startBreathing(ui->btnWarmup);
            } else {
                //resetAutoFlowState();
            }
        }
    } else {
        //showInfo(flag? "电机旋转成功!" : "电机旋转失败!", flag ? InfoLevel::INFO : InfoLevel::ERROR);
        if (flag){
            //todo
            showInfo("电机旋转成功!", InfoLevel::INFO);

        } else {
            //todo

        }
    }

    updateStatusOverlay();
}

void DashboardPage::recvRobotHomingDoneNoContactSlot(const bool& flag)
{
    showInfo(flag ? "机器人归位完成" : "机器人归位失败", flag ? InfoLevel::INFO : InfoLevel::ERROR);
}

void DashboardPage::recvRadiusDetectResultSlot(bool success, float radius, bool needCali)
{
    hideWaitingAnimation();

    if (autoEnabled){
        if (needCali){
            showInfo("检测到相机需要手眼标定", InfoLevel::WARNING);
            emit requestCalibrationSig();
            currentAutoFlowStage = FlowStage::IDLE;
        } else {
            if (success){
                showInfo(QString("打磨盘半径检测成功: %1 m").arg(radius, 0, 'f', 2), InfoLevel::INFO);
                emit sendDiskRadiusSig(radius);
                currentAutoFlowStage = FlowStage::DISK_DETECT_DONE;

                // 记录今天的圆盘检测日期
                ConfigJsonFile::getInstance()->setLastDiskDetectDate(QDate::currentDate());

                // 显示倒计时对话框，5秒后自动进入拍照流程
                showCountdownDialog("圆盘检测完成", "圆盘检测成功");
            } else {
                QMessageBox::critical(this, "错误", "打磨盘半径检测失败");
                showInfo("打磨盘半径检测失败", InfoLevel::ERROR);
                currentAutoFlowStage = FlowStage::IDLE;
            }
        }

    } else {
        if (needCali){
            showInfo("检测到相机需要手眼标定", InfoLevel::WARNING);
            emit requestCalibrationSig();

            currentMaunalFlowStage = FlowStage::IDLE;
        } else {
            if (success){
                showInfo(QString("打磨盘半径检测成功: %1 mm").arg(radius, 0, 'f', 2), InfoLevel::INFO);
                emit sendDiskRadiusSig(radius);

                // 记录今天的圆盘检测日期
                ConfigJsonFile::getInstance()->setLastDiskDetectDate(QDate::currentDate());

                currentMaunalFlowStage = FlowStage::DISK_DETECT_DONE;
            } else {
                QMessageBox::critical(this, "错误", "打磨盘半径检测失败");
                showInfo("打磨盘半径检测失败", InfoLevel::ERROR);

                currentMaunalFlowStage = FlowStage::IDLE;
            }
        }
    }
    processManage();
}


void DashboardPage::recvRobotErrCodeSlot(const int& code)
{
    showInfo(QString("机器人错误码: %1").arg(code), InfoLevel::ERROR);

    if (code == 1){
        //打磨圆盘接触不到工件
        emit sendChectRadiusDetecSig();
    } else if (code == 2){
        //mesh加载失败
        showInfo("Mesh加载失败", InfoLevel::ERROR);
    } else if (code == 3) {
        //表面点生成失败，返回选择区域阶段
        showInfo("表面点生成失败，请重新选择区域", InfoLevel::ERROR);

        // 如果是自动模式且正在运行
        if (autoEnabled && isRunning) {
            // 停止当前打磨流程的呼吸效果
            stopBreathing(ui->btnStartGrind);

            // 设置流程状态为选择区域
            currentAutoFlowStage = FlowStage::SELECT_REGION;

            // 清除之前的选择
            clearBox();
            selectionConfirmed = false;

            showInfo("返回选择区域阶段，选择完成后将继续流程", InfoLevel::INFO);

            // 显示选择区域对话框
            showSelectionChoiceDialog();
        } else {
            // 手动模式下，启用选择区域相关按钮
            ui->btnSelectRegion->setEnabled(true);
            ui->btnClearSelection->setEnabled(true);
            ui->btnConfirmSelection->setEnabled(true);
            ui->btnStartGrind->setEnabled(false);

            // 清除之前的选择
            clearBox();
            selectionConfirmed = false;

            showInfo("请重新选择区域后点击确认选择，然后继续打磨流程", InfoLevel::INFO);
            QMessageBox::warning(this, "提示", "表面点生成失败，请重新选择区域");
        }
    } else if (code == 4){
        //规划失败
        showInfo("规划失败", InfoLevel::ERROR);
    } else {
        if (code == 0) return;
        //未知异常
        showInfo("未知异常", InfoLevel::ERROR);
    }
}

void DashboardPage::recvMeshUploadFlagSlot(const bool& flag)
{
    meshLoadedByRobot = flag;

    if (autoEnabled){
        if (flag) {
            showInfo("Mesh文件加载成功，机器人已准备就绪", InfoLevel::INFO);

            // 如果选择已完成但仍在等待mesh加载，则加载完成后进入打磨
            if (autoEnabled && isRunning && waitMeshBeforeGrinding) {
                waitMeshBeforeGrinding = false;
                hideWaitingAnimation();

                showInfo("Mesh文件加载完成，准备开始打磨", InfoLevel::INFO);
                currentAutoFlowStage = FlowStage::GRIND;

                // 发送开始打磨信号
                emit sendStartPolishInfoSig(true);
                startBreathing(ui->btnStartGrind);

                // 记录开始打磨的时间
                plrcd.startPolishTime = QDateTime::currentDateTime();
                polishStartTime = QDateTime::currentDateTime();
                if (polishDurationTimer) polishDurationTimer->start();

                showInfo("已发送打磨请求，等待打磨", InfoLevel::INFO);
            }
        } else {
            showInfo("Mesh文件加载失败，请重新发送文件", InfoLevel::ERROR);

            resetAutoFlowState();
            QMessageBox::critical(this, "错误", "Mesh文件加载失败，自动流程已停止");
        }
    } else {
        if (flag) {
            showInfo("机器人加载mesh文件成功!", InfoLevel::INFO);
        } else {
            QMessageBox::critical(this, "错误", "机器人加载文件失败");
            showInfo("机器人加载mesh文件失败!", InfoLevel::ERROR);
            currentMaunalFlowStage = FlowStage::IDLE;
            processManage();
        }
    }

}

void DashboardPage::recvRobotHomingDoneSlot(const bool& flag)
{
    showInfo(flag ? "机器人归位完成" : "机器人归位失败", flag ? InfoLevel::INFO : InfoLevel::ERROR);
}

void DashboardPage::showDiscChangeTipAndRestart()
{
    // 弹出换盘操作提示图片
    QDialog tipDialog(this);
    tipDialog.setWindowTitle("换盘操作提示");
    tipDialog.setWindowFlags(tipDialog.windowFlags() & ~Qt::WindowContextHelpButtonHint);

    // 获取屏幕尺寸，弹窗设为屏幕的80%大小
    QRect screenGeo;
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        screenGeo = screen->availableGeometry();
    }
    int dlgWidth = screenGeo.width() * 0.8;
    int dlgHeight = screenGeo.height() * 0.8;
    tipDialog.resize(dlgWidth, dlgHeight);

    QVBoxLayout* layout = new QVBoxLayout(&tipDialog);

    QLabel* imageLabel = new QLabel(&tipDialog);
    QPixmap tipPixmap(":/icon/icons/tip3.png");
    if (!tipPixmap.isNull()) {
        // 图片自适应弹窗大小，留出按钮空间
        imageLabel->setPixmap(tipPixmap.scaled(dlgWidth - 40, dlgHeight - 100, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        imageLabel->setText("换盘提示图片加载失败");
    }
    imageLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(imageLabel);

    // 按钮放在右下角
    QHBoxLayout* btnLayout = new QHBoxLayout();
    QPushButton* finishBtn = new QPushButton("换盘结束", &tipDialog);
    finishBtn->setMinimumHeight(45);
    finishBtn->setMinimumWidth(120);
    finishBtn->setStyleSheet("QPushButton { font-size: 16px; font-weight: bold; }");
    connect(finishBtn, &QPushButton::clicked, &tipDialog, &QDialog::accept);
    btnLayout->addStretch();  // 弹性空间把按钮推到右边
    btnLayout->addWidget(finishBtn);
    layout->addLayout(btnLayout);

    tipDialog.setLayout(layout);
    tipDialog.exec();

    // === 换盘结束：重置所有状态，回到初始状态等待用户手动操作 ===

    // 先让 polishStartTime 失效，防止 resetAutoFlowState 内的 checkPolishDuration
    // 把等待用户操作的时间误算为打磨时长
    polishStartTime = QDateTime();

    // 重置累计打磨时长和换盘计数
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    jsonfile->setPolishDuration(0);
    discChangeContinueCount = 0;
    nextDiscChangeCheckTime = 0;

    // 通知机器人换盘结束
    emit sendDiscChangeSig(false);

    // 重置整个自动流程状态
    resetAutoFlowState();
    currentGrindCount = 0;
    currentAutoFlowStage = FlowStage::IDLE;
    currentMaunalFlowStage = FlowStage::IDLE;

    showInfo("换盘完成，流程已重置，请手动点击开始", InfoLevel::INFO);

    processManage();
}


void DashboardPage::recvMeshInfoSlot(const Ei3DBox& box, const QVector<QVector3D>& points, const float diameter, const float x, const float y, const float z, const float carMove, const QString& fixY)
{
    if (takeType == TakePhotoType::OVERTAKE) return;

    showInfo(QString("接收到默认边界框数据：X[%1,%2] Y[%3,%4] Z[%5,%6]")
        .arg(box.x_min).arg(box.x_max)
        .arg(box.y_min).arg(box.y_max)
        .arg(box.z_min).arg(box.z_max), InfoLevel::INFO);

    m_carMove = carMove;
    m_fixY = fixY;
    showInfo(QString("小车参考移动距离：%1 m，Y轴限制：%2").arg(carMove).arg(fixY), InfoLevel::INFO);

    // 保存Box数据
    this->box = box;

    // 检查是否有mesh文件加载
    if (!eiVtkPtr->getCurrentPolyData()) {
        showInfo("警告：没有加载mesh文件，无法显示3D Box", InfoLevel::WARNING);
        return;
    }

    // 将3D Box投影到2D屏幕并绘制矩形框
    showInfo("正在将3D Box投影到屏幕上...", InfoLevel::INFO);
    eiVtkPtr->draw2DRectFromBox(box);
    eiVtkPtr->disableInteraction();

    // 更新显示
    ui->glView->update();

    showInfo("3D Box已成功投影到屏幕（绿色矩形框）", InfoLevel::INFO);
    showInfo(QString("旋转轴中心坐标为 [%1, %2, %3]").arg(x).arg(y).arg(z), InfoLevel::INFO);

    emit sendDiameterSig(diameter);

    showInfo("已发送mesh直径到参数服务器", InfoLevel::INFO);


    wpinfo.points = points;

    wpinfo.rotation_axis_point_x = x;
    wpinfo.rotation_axis_point_y = y;
    wpinfo.rotation_axis_point_z = z;

    wpinfo.face = m_face;
    wpinfo.head = m_head;
    wpinfo.is_new = m_isNew;

    QFileInfo fileInfo(currentMeshFileName);
    QString modifiedPath = "/root/ws/" + fileInfo.fileName();
//    QString modifiedPath = "/leo/host_ws/20260113/wp1_1/mesh_f32.ply"; //test

    wpinfo.filename = modifiedPath;

    emit sendCurrentWorkpieceSig(wpinfo);
}


void DashboardPage::recvRGBImageSlot(const QString& path, const TakePhotoType& type)
{
    if (type == TakePhotoType::STARTTAKE) {
        plrcd.startPolishRGBFileName = path.toStdString();
        showInfo("RGB图像已保存（打磨前）：" + path, InfoLevel::INFO);
        showRGBPreview(path);  // 打磨前图片显示在相机视图右下角
    } else {
        plrcd.overPolishRGBFileName = path.toStdString();
        showInfo("RGB图像已保存（打磨后）：" + path, InfoLevel::INFO);
        hideRGBPreview();  // 打磨结束后清除预览

        // OVERTAKE 的 PLY 已在 handle_show_mesh_file 中设置，RGB 到位后统一保存记录
        plrcd.polishRate = static_cast<double>(m_facePolishingRate);
        emit sendPolishRecordSig(plrcd);

        EiJsonFile* jsonfile = EiJsonFile::getInstance();
        bool saved = jsonfile->saveData(plrcd);
        if (saved) showInfo("打磨记录保存成功", InfoLevel::INFO);
        else        showInfo("打磨记录保存失败", InfoLevel::ERROR);

        plrcd.startPolishMeshFileName.clear();
        plrcd.overPolishMeshFileName.clear();
        plrcd.startPolishRGBFileName.clear();
        plrcd.overPolishRGBFileName.clear();
        plrcd.startPolishTime = QDateTime();
        plrcd.overPolishTime = QDateTime();
    }
}

void DashboardPage::handle_show_mesh_file(const QString& filename, const TakePhotoType& type, const bool& success)
{
    if (autoEnabled) {
        if (success){
            if (type == TakePhotoType::STARTTAKE)
            {
                plrcd.startPolishMeshFileName = filename.toStdString();

                // 发送mesh文件前，重置加载标志
                meshLoadedByRobot = false;
                showInfo("正在发送Mesh文件到机器人，请等待加载完成...", InfoLevel::INFO);

                // 将文件路径的目录部分替换为 /dev/ws/
                QFileInfo fileInfo(filename);
                QString modifiedPath = "/dev/ws/" + fileInfo.fileName();
//                emit sendMeshFile(modifiedPath);
            }
            else if (type == TakePhotoType::OVERTAKE)
            {
                plrcd.overPolishMeshFileName = filename.toStdString();
                plrcd.overPolishTime = QDateTime::currentDateTime();
                // 保存记录推迟到 RGB 图像也收到之后（recvRGBImageSlot OVERTAKE 分支）
                return;
            }

            showInfo("自动模式下已接收到拍照文件: " + filename, InfoLevel::INFO);
            if (!QFile::exists(filename)) {
                QMessageBox::warning(this, "警告", "文件不存在: " + filename);
                showInfo("文件不存在: " + filename, InfoLevel::ERROR);
                return;
            }

            if (!eiVtkPtr->getRenderer() || !eiVtkPtr->getRenderWindow()) {
                QMessageBox::warning(this, "警告", "渲染器未正确初始化");
                return;
            }

                QFileInfo fileInfo(filename);
                QString fileExtension = fileInfo.suffix().toLower();

                if (fileExtension != "ply" &&
                    fileExtension != "obj" &&
                    fileExtension != "stl"){
                    QMessageBox::warning(this, "警告", "不支持该文件：." + fileExtension);
                    showInfo("不支持该文件：." + fileExtension,  InfoLevel::ERROR);
                    return;
                }

                currentMeshFileName = filename;

                try {
                    eiVtkPtr->loadAndDisplayMesh(filename.toStdString(), fileExtension.toStdString());

                    ui->glView->update();

                    fileLoaded = true;
                    startBreathing(ui->btnCapture);

                    // 自动模式下，拍照完成后立即进入倒计时选择区域
                    if (currentAutoFlowStage == FlowStage::CAPTURE) {
                        currentAutoFlowStage = FlowStage::CAPTURE_DONE;
                        ui->label_2->setPixmap(QPixmap(":/icon/icons/down_green.png"));
                        showInfo("拍照完成，准备选择区域", InfoLevel::INFO);
                        updateStatusOverlay();
                        showSelectionChoiceDialog();
                    }

                    showInfo("当前显示文件: "+ filename, InfoLevel::INFO);


                } catch (const std::exception& e) {
                    qDebug() << "加载网格时发生错误:" << e.what();
                    QMessageBox::critical(this, "错误",
                    QString("加载网格失败: %1").arg(e.what()));

                    showInfo("加载网格时发生错误:" + QString(e.what()) , InfoLevel::ERROR);

                    // 自动模式下，加载失败则停止流程
                    resetAutoFlowState();
                }

        }
        else {
            // 停止当前流程的呼吸效果
            stopBreathing(ui->btnCapture);

            // 显示错误提示
            QMessageBox::critical(this, "拍照失败", "拍照失败：文件生成失败，自动流程已停止");

            // 重置流程状态
            resetAutoFlowState();
        }
    } else {
        if (waitingMovie && waitingMovie->state() == QMovie::Running) {
            waitingMovie->stop();
        }
        if (waitingLabel && waitingLabel->isVisible()) {
            waitingLabel->hide();
        }

        if (success) {

            //记录开始打磨前后的照片
            if (type == TakePhotoType::STARTTAKE)
            {
                currentMaunalFlowStage = FlowStage::CAPTURE_DONE;
                plrcd.startPolishMeshFileName =filename.toStdString();

                // 发送mesh文件前，重置加载标志
                meshLoadedByRobot = false;
                showInfo("正在发送Mesh文件到机器人，请等待加载完成...", InfoLevel::INFO);

                // 将文件路径的目录部分替换为 /home/dev/ws/
                QFileInfo fileInfo(filename);
                QString modifiedPath = "/home/dev/ws/" + fileInfo.fileName();
                emit sendMeshFile(modifiedPath);
            }
            else if (type == TakePhotoType::OVERTAKE){
                plrcd.overPolishMeshFileName = filename.toStdString();
                plrcd.overPolishTime = QDateTime::currentDateTime();
                // 保存记录推迟到 RGB 图像到位后（recvRGBImageSlot OVERTAKE 分支）

                currentMaunalFlowStage = FlowStage::GRIND_DONE;
                showInfo("整体打磨结束", InfoLevel::INFO);
                QMessageBox::information(this, "提示", "打磨完成");

                processManage();
                return;
            }

            showInfo("手动模式下已接收到拍照文件: " + filename, InfoLevel::INFO);
            if (!QFile::exists(filename)) {
                QMessageBox::warning(this, "警告", "文件不存在: " + filename);
                showInfo("文件不存在: " + filename, InfoLevel::ERROR);
                return;
            }

            if (!eiVtkPtr->getRenderer() || !eiVtkPtr->getRenderWindow()) {
                QMessageBox::warning(this, "警告", "渲染器未正确初始化");
                return;
            }

            QFileInfo fileInfo(filename);
            QString fileExtension = fileInfo.suffix().toLower();

            if (fileExtension != "ply" && fileExtension != "obj" && fileExtension != "stl"){
                QMessageBox::warning(this, "警告", "不支持该文件：." + fileExtension);
                showInfo("不支持该文件：." + fileExtension,  InfoLevel::ERROR);
                return;
            }

            currentMeshFileName = filename;

            try {
                eiVtkPtr->loadAndDisplayMesh(filename.toStdString(), fileExtension.toStdString());

                ui->glView->update();
                showInfo("当前显示文件: "+ filename, InfoLevel::INFO);
            } catch (const std::exception& e) {
                QMessageBox::critical(this, "错误",
                QString("加载网格失败: %1").arg(e.what()));

                showInfo("加载网格时发生错误:" + QString(e.what()) , InfoLevel::ERROR);
            }
        }
        else {
            currentMaunalFlowStage = FlowStage::WARMUP_DONE;

            // 立即隐藏接收数据提示
            hideWaitingAnimation();
        }
    }

    // 隐藏接收数据提示
    hideWaitingAnimation();

    processManage();
}

void DashboardPage::recvRobotStatusSlot(const RobotStatus& status)
{
    this->rstatus = status;
    if (status.isRunning) {
        ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_run.png"));
    } else {
        ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_stop.png"));
    }
}

void DashboardPage::recvCameraWarmupSlot(const bool& flag)
{
    if (autoEnabled){
        hideWaitingAnimation();

        if (flag){
            currentAutoFlowStage = FlowStage::WARMUP_DONE;
            showInfo("相机预热成功", InfoLevel::INFO);

            // 判断今天是否已完成圆盘检测
            ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
            if (jsonfile->getLastDiskDetectDate() == QDate::currentDate()) {
                // 今天已检测过，跳过圆盘检测，直接进入拍照
                showInfo("今天已完成圆盘检测，跳过，直接进入拍照流程", InfoLevel::INFO);
                currentAutoFlowStage = FlowStage::CAPTURE;

                emit captureSig(TakePhotoType::STARTTAKE);
                takeType = TakePhotoType::STARTTAKE;
                startBreathing(ui->btnCapture);

                showWaitingAnimation("接收数据中...");
            } else {
                showWaitingAnimation("相机开始圆盘检测,请稍后...");
                emit sendChectRadiusDetecSig();
                currentAutoFlowStage = FlowStage::DISK_DETECT;
            }
        } else {
            // 预热失败，停止流程
            resetAutoFlowState();
            QMessageBox::critical(this, "错误", "相机预热失败，自动流程已停止");
            currentAutoFlowStage = FlowStage::IDLE;
        }
    } else {
        hideWaitingAnimation();

        if (flag){
            currentMaunalFlowStage = FlowStage::WARMUP_DONE;
            showInfo("相机预热成功", InfoLevel::INFO);

            // 判断今天是否已完成圆盘检测
            ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
            if (jsonfile->getLastDiskDetectDate() == QDate::currentDate()) {
                // 今天已检测过，跳过圆盘检测
                showInfo("今天已完成圆盘检测，跳过", InfoLevel::INFO);
                currentMaunalFlowStage = FlowStage::DISK_DETECT_DONE;
            } else {
                showInfo("开始进行圆盘检测", InfoLevel::INFO);
                emit sendChectRadiusDetecSig();
                showWaitingAnimation("相机开始圆盘检测,请稍后...");
                currentMaunalFlowStage = FlowStage::DISK_DETECT;
            }
        } else {
           QMessageBox::critical(this, "错误","相机预热失败!!!");
           showInfo("相机预热失败", InfoLevel::ERROR);
            currentMaunalFlowStage = FlowStage::IDLE;
        }
    }

    processManage();
}

void DashboardPage::updateFileProgress(const qint64& bytesReceived, const qint64& totalBytes)
{
    Q_UNUSED(bytesReceived);
    Q_UNUSED(totalBytes);
    // 进度由 "接收数据中..." 提示覆盖层显示，无需更新进度条
}

void DashboardPage::showInfo(const QString& msg, const InfoLevel& level)
{
    QDateTime currentTime = QDateTime::currentDateTime();
    QString timeText = currentTime.toString("yyyy-MM-dd hh:mm:ss");

    QString str = timeText + " : " + msg;

    switch (level) {
    case InfoLevel::INFO:
        ui->textEdit->setTextColor(QColor("#e8f1ff"));
        Logger::instance().log(spdlog::level::level_enum::info, "",msg);
        break;
    case InfoLevel::WARNING :
        ui->textEdit->setTextColor(QColor("#ffd761"));
        Logger::instance().log(spdlog::level::level_enum::warn, "",msg);
        break;
    case InfoLevel::ERROR :
        Logger::instance().log(spdlog::level::level_enum::err, "",msg);
        ui->textEdit->setTextColor(QColor("#ff6b6b"));
        break;
    }

    ui->textEdit->append(str);
}

void DashboardPage::clearBox()
{
    box.x_min = 0;
    box.x_max = 0;
    box.y_min = 0;
    box.y_max = 0;
    box.z_min = 0;
    box.z_max = 0;
}

void DashboardPage::resetFlowProgress()
{
    cameraWarmedUp = false;
    calibrationDone = false;
    fileLoaded = false;
    selectionConfirmed = false;
    persistedInitialized = false;
    persistedButtonStates = ButtonStates{};


}

void DashboardPage::snapshotCurrentButtonStates()
{
    persistedButtonStates.warmupEnabled = ui->btnWarmup->isEnabled();
    persistedButtonStates.captureEnabled = ui->btnCapture->isEnabled();
    persistedButtonStates.selectRegionEnabled = ui->btnSelectRegion->isEnabled();
    persistedButtonStates.clearSelectionEnabled = ui->btnClearSelection->isEnabled();
    persistedButtonStates.confirmSelectionEnabled = ui->btnConfirmSelection->isEnabled();
    persistedButtonStates.startGrindEnabled = ui->btnStartGrind->isEnabled();
    persistedInitialized = true;
}

void DashboardPage::clearDisplayedFile()
{
    if (!eiVtkPtr) return;

    // 清空渲染器中的所有显示内容
    vtkSmartPointer<vtkRenderer> renderer = eiVtkPtr->getRenderer();
    if (renderer) {
        renderer->RemoveAllViewProps();

        // 更新渲染窗口
        vtkSmartPointer<vtkGenericOpenGLRenderWindow> renderWindow = eiVtkPtr->getRenderWindow();
        if (renderWindow) {
            renderWindow->Render();
        }
    }

    // 清空选择区域
    eiVtkPtr->clearSelectionRectangle();

    // 清空相关状态
    currentMeshFileName.clear();
    clearBox();
    selectionMode = false;
    isSelecting = false;
    fileLoaded = false;
    selectionConfirmed = false;

    // 更新界面
    ui->glView->update();
}

void DashboardPage::restoreButtonStates()
{
    if (!persistedInitialized) return;

    // 恢复之前保存的按钮状态
    ui->btnWarmup->setEnabled(persistedButtonStates.warmupEnabled);
    ui->btnCapture->setEnabled(persistedButtonStates.captureEnabled);
    ui->btnSelectRegion->setEnabled(persistedButtonStates.selectRegionEnabled);
    ui->btnClearSelection->setEnabled(persistedButtonStates.clearSelectionEnabled);
    ui->btnConfirmSelection->setEnabled(persistedButtonStates.confirmSelectionEnabled);
    ui->btnStartGrind->setEnabled(persistedButtonStates.startGrindEnabled);
    // 更新缓存状态
    lastButtonStates = persistedButtonStates;
}

void DashboardPage::allButtonsDisableForRobotStatusTimeout()
{

    // 因机器人运动状态超时或设备通信异常，所有按钮置灰
//    ui->btnWarmup->setEnabled(false);
//    ui->btnCapture->setEnabled(false);
//    ui->btnSelectRegion->setEnabled(false);
//    ui->btnClearSelection->setEnabled(false);
//    ui->btnConfirmSelection->setEnabled(false);
//    ui->btnStartGrind->setEnabled(false);
}

bool DashboardPage::hasPersistedButtonStates() const
{
    return persistedInitialized;
}

void DashboardPage::recvTimeOutSlot(const RequestType& type)
{
    // Hide waiting animation
    waitingMovie->stop();
    waitingLabel->hide();


}

void DashboardPage::toggleLogVisibility() {
    // 切换日志模块的显示状态
    if (ui->textEdit) {
        bool isVisible = ui->textEdit->isVisible();
        ui->textEdit->setVisible(!isVisible);

        // 如果日志模块有父容器（如 groupBox），也可以切换父容器的显示状态
        QWidget* logContainer = ui->textEdit->parentWidget();
        if (logContainer && logContainer != this) {
            logContainer->setVisible(!isVisible);
        }

        showInfo(isVisible ? "日志模块已隐藏" : "日志模块已显示", InfoLevel::INFO);
    }
}

void DashboardPage::keyPressEvent(QKeyEvent* event) {
    // 检测 Ctrl+L 组合键
    if (event->modifiers() == Qt::ControlModifier && event->key() == Qt::Key_L) {
        toggleLogVisibility();
        event->accept();
        return;
    }

    // 调用基类的事件处理
    QWidget::keyPressEvent(event);
}

void DashboardPage::recvCurrentAccountSlot(const QString& account)
{
    this->currentAccount = account;
    plrcd.operatorID = account;
    if (account == "admin") plrcd.operatorName = "admin";
    else plrcd.operatorName = PersonalInfoJsonFile::getInstance()->getPerson(account).personalName;
}

void DashboardPage::SetCameraStatus(const DeviceCommStatus& status)
{
//    static DeviceCommStatus lastStatus = DeviceCommStatus::UNKNOWN;
//    if (lastStatus == status) return;

    if (status == DeviceCommStatus::ERROR or status == DeviceCommStatus::UNKNOWN){
        showInfo("相机通信异常", InfoLevel::ERROR);
    }else {
        showInfo("相机通信正常", InfoLevel::INFO);
    }

//    lastStatus = status;
}
void DashboardPage::SetGrinderStatus(const DeviceCommStatus& status)
{
//    static DeviceCommStatus lastStatus = DeviceCommStatus::UNKNOWN;
//    if (lastStatus == status) return;

    if (status == DeviceCommStatus::ERROR or status == DeviceCommStatus::UNKNOWN){
        showInfo("研磨机通信异常", InfoLevel::ERROR);
    } else {
        showInfo("研磨机通信正常", InfoLevel::INFO);
    }
//    lastStatus = status;
}
void DashboardPage::SetForceControlStatus(const DeviceCommStatus& status)
{
//    static DeviceCommStatus lastStatus = DeviceCommStatus::UNKNOWN;
//    if (lastStatus == status) return;

    if (status == DeviceCommStatus::ERROR or status == DeviceCommStatus::UNKNOWN){
        showInfo("力控通信异常", InfoLevel::ERROR);
    }else {
        showInfo("力控通信正常", InfoLevel::INFO);
    }

//    lastStatus = status;
}
void DashboardPage::SetCameraStandStatus(const DeviceCommStatus& status)
{
//    static DeviceCommStatus lastStatus = DeviceCommStatus::UNKNOWN;
//    if (lastStatus == status) return;

    if (status == DeviceCommStatus::ERROR or status == DeviceCommStatus::UNKNOWN){
        showInfo("相机支架通信异常", InfoLevel::ERROR);
    }else {
        showInfo("相机支架通信正常", InfoLevel::INFO);
    }

//    lastStatus = status;
}

void DashboardPage::SetKukaRobotStatus(const DeviceCommStatus& status)
{
//    static DeviceCommStatus lastStatus = DeviceCommStatus::UNKNOWN;
//    if (lastStatus == status) return;

    if (status == DeviceCommStatus::ERROR or status == DeviceCommStatus::UNKNOWN){
        showInfo("库卡机器人通信异常", InfoLevel::ERROR);
    }else {
        showInfo("库卡机器人通信正常", InfoLevel::INFO);
    }

//    lastStatus = status;
}


void DashboardPage::on_autoBtn_clicked()
{
    // 检查是否在打磨过程中
    if (currentAutoFlowStage == FlowStage::GRIND || currentMaunalFlowStage == FlowStage::GRIND) {
        showInfo("打磨过程中不允许切换模式", InfoLevel::WARNING);
        return;
    }

    // 弹出确认对话框
//    QString confirmMessage;
//    if (autoEnabled) {
//        // 当前是自动模式，要切换到手动模式
//        confirmMessage = "是否要从自动模式切换到手动模式？";
//    } else {
//        // 当前是手动模式，要切换到自动模式
//        confirmMessage = "是否要从手动模式切换到自动模式？";
//    }

//    QMessageBox::StandardButton reply;
//    reply = QMessageBox::question(this, "模式切换确认", confirmMessage,
//                                   QMessageBox::Yes | QMessageBox::No);

//    if (reply != QMessageBox::Yes) {
//        // 用户取消切换
//        return;
//    }

    // 用户确认切换，执行模式切换
    autoEnabled = !autoEnabled;
    if (autoEnabled) {
        ui->autoBtn->setIcon(QIcon(":/icon/icons/auto.png"));
        // 切换到自动模式时，停止手动模式状态机
        ui->testBtn->setEnabled(true);
        allBtnEnable(false);
        currentAutoFlowStage = FlowStage::IDLE;
        showInfo("已切换到自动模式", InfoLevel::INFO);
    } else {
        QPixmap grey(":/icon/icons/auto_grey.png");
        QPainter painter(&grey);
        QPen pen(Qt::red, 10);
        painter.setPen(pen);
        painter.drawLine(0, 0, grey.width(), grey.height());
        ui->autoBtn->setIcon(QIcon(grey));

        ui->testBtn->setEnabled(false);
        showInfo("已切换到手动模式", InfoLevel::INFO);
        currentMaunalFlowStage = FlowStage::IDLE;
        processManage();
    }

    // 更新按钮状态
    // 这里需要重新调用updateButtonStates，但需要知道当前的设备状态
    // 由于updateButtonStates需要设备状态参数，我们暂时不在这里调用
    // 按钮状态会在下次updateButtonStates调用时自动更新
    processManage();
}

//    test  /////////////////
void DashboardPage::on_testBtn_clicked()
{
    if (!autoEnabled or currentAutoFlowStage != FlowStage::IDLE) {
        return;  // 非自动模式或者正在运行中，不处理
    }

    isRunning = true;
    isPaused = false;
    currentGrindCount = 0;

    // 启用暂停按钮
//    ui->pauseResumeBtn->setEnabled(true);
    ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_stop.png"));

    showInfo("自动模式启动：开始相机预热", InfoLevel::INFO);
    emit cameraWarmupSig();
    currentAutoFlowStage = FlowStage::WARMUP;
    startBreathing(ui->btnWarmup);

    showWaitingAnimation("第一次相机预热需要等待10分钟左右,请稍后...");
    processManage();
}

void DashboardPage::on_pauseResumeBtn_clicked()
{
    // 判断机器人当前状态（默认为暂停状态，即 !rstatus.isRunning）
    if (!rstatus.isRunning) {
        // 机器人处于暂停状态，点击按钮尝试继续

        // 判断机器人是否在工作
        if (!rstatus.isWorking) {
            showInfo("机器人未在工作，无法继续", InfoLevel::WARNING);
            return;
        }

        // 机器人在工作，给出提示
        QMessageBox msgBox(this);
        msgBox.setWindowTitle("确认操作");
        msgBox.setText("机器人已暂停工作，是否继续？");
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.button(QMessageBox::Yes)->setText("是");
        msgBox.button(QMessageBox::No)->setText("否");
        msgBox.setDefaultButton(QMessageBox::Yes);

        int reply = msgBox.exec();

        if (reply == QMessageBox::Yes) {
            // 点击 yes，发送继续信号（机器人将变为运动状态true，按钮显示start图标）
            emit sendRobotStatusSig(true);
//            ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_run.png"));
            showInfo("已发送机器人继续工作信号", InfoLevel::INFO);

            // 恢复打磨时长监测定时器
            polishStartTime = QDateTime::currentDateTime();
            if (polishDurationTimer) polishDurationTimer->start();
        } else {
            // 点击 no，发送机器人归位信号
            emit sendRobotHomingSig(true);
            showInfo("已发送机器人归位信号", InfoLevel::INFO);

            // 流程结束，重置状态（resetAutoFlowState内会停止定时器并保存累计时长）
            resetAutoFlowState();
            if (!autoEnabled)
            {
                ui->btnWarmup->setEnabled(true);
            }
        }

    } else {
        // 机器人处于运动状态，点击按钮暂停（机器人将变为暂停状态false，按钮显示stop图标）
        emit sendRobotStatusSig(false);
//        ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_stop.png"));
        showInfo("已发送机器人暂停信号", InfoLevel::INFO);

        // 暂停时停止打磨时长定时器，先保存已累计的时长
        checkPolishDuration();
    }
}


void DashboardPage::startBreathing(QPushButton *btn) {
    // 保留圆形按钮样式，只添加绿色背景
    // 使用与initWidget相同的响应式缩放逻辑
    QRect screenGeo;
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        screenGeo = screen->availableGeometry();
    }

    const double designW = 2560.0;
    const double designH = 1600.0;
    double scaleW = (screenGeo.isValid() ? screenGeo.width() : 1920) / designW;
    double scaleH = (screenGeo.isValid() ? screenGeo.height() : 1080) / designH;
    double scale = qMin(scaleW, scaleH);
    scale = qBound(0.65, scale, 1.0);

    auto s = [scale](int v) { return qMax(1, qRound(v * scale)); };

    const int BUTTON_SIZE = s(120);
    const int BUTTON_FONT_PT = qMax(10, qRound(14 * scale));

    QString breathingStyle = QString(
        "QPushButton {"
        "  background-color: rgb(0, 255, 0);"
        "  border-radius: %1px;"
        "  min-width: %2px;"
        "  max-width: %2px;"
        "  min-height: %2px;"
        "  max-height: %2px;"
        "  font-size: %3pt;"
        "  font-weight: bold;"
        "  padding: %4px;"
        "  text-align: center;"
        "}"
        "QPushButton:disabled {"
        "  background-color: rgb(0, 255, 0);"
        "}"
    ).arg(BUTTON_SIZE / 2).arg(BUTTON_SIZE).arg(BUTTON_FONT_PT).arg(s(5));
    btn->setStyleSheet(breathingStyle);
}

void DashboardPage::stopBreathing(QPushButton *btn) {
    // 恢复圆形按钮样式，移除绿色背景
    // 使用与initWidget相同的响应式缩放逻辑
    QRect screenGeo;
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        screenGeo = screen->availableGeometry();
    }

    const double designW = 2560.0;
    const double designH = 1600.0;
    double scaleW = (screenGeo.isValid() ? screenGeo.width() : 1920) / designW;
    double scaleH = (screenGeo.isValid() ? screenGeo.height() : 1080) / designH;
    double scale = qMin(scaleW, scaleH);
    scale = qBound(0.65, scale, 1.0);

    auto s = [scale](int v) { return qMax(1, qRound(v * scale)); };

    const int BUTTON_SIZE = s(120);
    const int BUTTON_FONT_PT = qMax(10, qRound(14 * scale));

    QString circularButtonStyle = QString(
        "QPushButton {"
        "  border-radius: %1px;"
        "  min-width: %2px;"
        "  max-width: %2px;"
        "  min-height: %2px;"
        "  max-height: %2px;"
        "  font-size: %3pt;"
        "  font-weight: bold;"
        "  padding: %4px;"
        "  text-align: center;"
        "}"
    ).arg(BUTTON_SIZE / 2).arg(BUTTON_SIZE).arg(BUTTON_FONT_PT).arg(s(5));
    btn->setStyleSheet(circularButtonStyle);
}

void DashboardPage::stopAllBreathing() {
    // 停止所有按钮的呼吸效果
    stopBreathing(ui->btnWarmup);
    stopBreathing(ui->btnCapture);
    stopBreathing(ui->btnSelectRegion);
    stopBreathing(ui->btnStartGrind);

    // 还原所有变绿的标签为灰色
    ui->label->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_2->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_3->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
}

void DashboardPage::allBtnEnable(bool flag)
{
    ui->btnWarmup->setEnabled(flag);
    ui->btnCapture->setEnabled(flag);
    ui->btnSelectRegion->setEnabled(flag);
    ui->btnClearSelection->setEnabled(flag);
    ui->btnConfirmSelection->setEnabled(flag);
    ui->btnStartGrind->setEnabled(flag);
}

void DashboardPage::showCountdownDialog(const QString& title, const QString& message)
{
    // 如果对话框已存在，先清理
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }

    // 初始化倒计时
    countdownSeconds = 5;

    // 创建对话框
    countdownDialog = new QMessageBox(this);
    countdownDialog->setWindowTitle(title);
    countdownDialog->setText(QString("%1，%2秒后自动进入下一阶段").arg(message).arg(countdownSeconds));
    countdownDialog->setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
    countdownDialog->button(QMessageBox::Ok)->setText("确定");
    countdownDialog->button(QMessageBox::Cancel)->setText("取消");
    countdownDialog->setDefaultButton(QMessageBox::Ok);
    countdownDialog->setModal(true); // 设置为模态对话框

    // 连接按钮信号
    connect(countdownDialog, &QMessageBox::accepted, this, &DashboardPage::proceedToNextStep);
    connect(countdownDialog, &QMessageBox::rejected, this, &DashboardPage::cancelAutoFlow);

    // 创建定时器
    countdownTimer = new QTimer(this);
    countdownTimer->setInterval(1000); // 每秒更新一次
    connect(countdownTimer, &QTimer::timeout, this, &DashboardPage::updateCountdownDialog);

    // 保存消息用于更新
    currentCountdownMessage = message;

    // 显示对话框并启动定时器
    countdownDialog->show();
    countdownTimer->start();
}

void DashboardPage::updateCountdownDialog()
{
    if (!countdownDialog || !countdownTimer) {
        return;
    }

    // 如果已暂停，不更新倒计时
    if (isPaused) {
        return;
    }

    countdownSeconds--;

    if (countdownSeconds > 0) {
        // 更新对话框文本，使用保存的消息
        countdownDialog->setText(QString("%1，%2秒后自动进入下一阶段").arg(currentCountdownMessage).arg(countdownSeconds));
    } else {
        // 倒计时结束，自动进入下一步
        countdownTimer->stop();
        // 断开信号连接，避免重复调用
        if (countdownDialog) {
            countdownDialog->disconnect();
            countdownDialog->close();
        }
        proceedToNextStep();
    }
}

void DashboardPage::proceedToNextStep()
{
    // 清理对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }

    // 根据当前阶段执行相应操作
    if (!autoEnabled || !isRunning || isPaused) {
        return;  // 非自动模式、流程未运行或已暂停，不处理
    }

    if (currentAutoFlowStage == FlowStage::WARMUP_DONE) {
        // 判断今天是否已完成圆盘检测
        ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
        if (jsonfile->getLastDiskDetectDate() == QDate::currentDate()) {
            // 今天已检测过，跳过圆盘检测，直接进入拍照
            showInfo("今天已完成圆盘检测，跳过，直接进入拍照流程", InfoLevel::INFO);
            currentAutoFlowStage = FlowStage::CAPTURE;

            emit captureSig(TakePhotoType::STARTTAKE);
            takeType = TakePhotoType::STARTTAKE;
            startBreathing(ui->btnCapture);

            showWaitingAnimation("接收数据中...");
        } else {
            // 预热完成倒计时结束，进入圆盘检测流程
            currentAutoFlowStage = FlowStage::DISK_DETECT;
            showInfo("开始圆盘检测流程", InfoLevel::INFO);

            // 发送圆盘检测信号
            emit sendChectRadiusDetecSig();
        }

    } else if (currentAutoFlowStage == FlowStage::DISK_DETECT_DONE) {
        // 圆盘检测完成倒计时结束，进入拍照流程
        currentAutoFlowStage = FlowStage::CAPTURE;
        showInfo("开始拍照流程", InfoLevel::INFO);

        // 发送拍照信号
        emit captureSig(TakePhotoType::STARTTAKE);
        takeType = TakePhotoType::STARTTAKE;
        startBreathing(ui->btnCapture);

        // 显示接收数据提示
        showWaitingAnimation("接收数据中...");

    } else if (currentAutoFlowStage == FlowStage::CAPTURE_DONE) {
        // 拍照完成倒计时结束，显示选择区域对话框
        showSelectionChoiceDialog();
    }

    updateStatusOverlay();
}

void DashboardPage::cancelAutoFlow()
{
    // 清理对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }

    // 重置流程状态
    if (autoEnabled) {
        resetAutoFlowState();
        showInfo("自动流程已取消", InfoLevel::INFO);
    }
}

void DashboardPage::showSelectionChoiceDialog(const QString& errorMessage)
{
    // 如果对话框已存在，先清理
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }

    // 初始化倒计时
    countdownSeconds = 5;
    autoModeManualSelection = false;  // 重置手动选择标志

    // 创建对话框
    countdownDialog = new QMessageBox(this);

    // 根据是否有错误信息设置标题和内容
    if (!errorMessage.isEmpty()) {
        countdownDialog->setWindowTitle("表面点生成失败，请重新选择区域");
        countdownDialog->setText(QString("%1\n\n%2秒后自动选择区域\n\n请选择操作方式：").arg(errorMessage).arg(countdownSeconds));
    } else {
        countdownDialog->setWindowTitle("选择区域");
        countdownDialog->setText(QString("拍照完成，%1秒后自动选择区域\n\n请选择操作方式：").arg(countdownSeconds));
    }

//    countdownDialog->setStandardButtons(QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    countdownDialog->setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
    countdownDialog->button(QMessageBox::Yes)->setText("手动选择");
//    countdownDialog->button(QMessageBox::No)->setText("自动选择");
    countdownDialog->button(QMessageBox::Cancel)->setText("取消");
    countdownDialog->setDefaultButton(QMessageBox::No);  // 默认自动选择
    countdownDialog->setModal(true);

    // 连接按钮信号
    connect(countdownDialog->button(QMessageBox::Yes), &QPushButton::clicked, this, &DashboardPage::proceedToManualSelection);
    connect(countdownDialog->button(QMessageBox::No), &QPushButton::clicked, this, &DashboardPage::proceedToAutoSelection);
    connect(countdownDialog, &QMessageBox::rejected, this, &DashboardPage::cancelAutoFlow);

    // 创建定时器
    countdownTimer = new QTimer(this);
    countdownTimer->setInterval(1000); // 每秒更新一次
    connect(countdownTimer, &QTimer::timeout, this, [this]() {
        if (!countdownDialog || !countdownTimer) {
            return;
        }
        countdownSeconds--;
        if (countdownSeconds > 0) {
            countdownDialog->setText(QString("拍照完成，%1秒后自动选择区域\n\n请选择操作方式：").arg(countdownSeconds));
        } else {
            // 倒计时结束，自动进入自动选择
            countdownTimer->stop();
            if (countdownDialog) {
                countdownDialog->disconnect();
                countdownDialog->close();
                countdownDialog->deleteLater();
                countdownDialog = nullptr;
            }
            proceedToAutoSelection();
        }
    });

    // 显示对话框并启动定时器
    countdownDialog->show();
    countdownTimer->start();
}

void DashboardPage::proceedToAutoSelection()
{
    // 清理对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }

    // 进入选择区域状态（自动选择）
    autoModeManualSelection = false;

    // 设置流程状态为选择区域
    if (autoEnabled && isRunning) {
        currentAutoFlowStage = FlowStage::SELECT_REGION;
        ui->label_3->setPixmap(QPixmap(":/icon/icons/down_green.png"));
        showInfo("进入自动选择区域流程", InfoLevel::INFO);
        startBreathing(ui->btnSelectRegion);
    }

    // 自动选择区域：使用相机传回来的默认区域框（已保存在 this->box 中）
    // 注意：不需要重新获取边界框，直接使用 recvMeshInfoSlot() 中保存的 box

    // 检查相机传回的默认区域框是否有效
    if (box.x_min == 0.00 && box.x_max == 0.00 &&
        box.y_min == 0.00 && box.y_max == 0.00 &&
        box.z_min == 0.00 && box.z_max == 0.00) {
        showInfo("错误：相机默认区域框无效", InfoLevel::ERROR);
        if (autoEnabled && isRunning) {
            resetAutoFlowState();
        }
        return;
    }

    selectionConfirmed = true;
    showInfo("自动选择区域完成（使用相机默认区域框）", InfoLevel::INFO);
    showInfo("已发送选择区域请求:" + QString::number(box.x_min)+","+QString::number(box.x_max) + "," +
             QString::number(box.y_min)+","+QString::number(box.y_max) + "," +
             QString::number(box.z_min)+","+QString::number(box.z_max), InfoLevel::INFO);

    // 发送选择区域信号
    emit send3DBoxSig(box);

    // 自动模式下，选择完成后直接进入打磨流程
    if (autoEnabled && isRunning && currentAutoFlowStage == FlowStage::SELECT_REGION) {
        currentAutoFlowStage = FlowStage::GRIND;

        // 显示确认对话框
        std::stringstream info;
        info <<"===自动选择区域坐标边界信息===\n";
        info << std::fixed << std::setprecision(6);
        info << "X轴范围: [" << box.x_min << ", " << box.x_max << "]\n";
        info << "Y轴范围: [" << box.y_min << ", " << box.y_max << "]\n";
        info << "Z轴范围: [" << box.z_min << ", " << box.z_max << "]\n\n";
        info << "准备开始打磨";

        showInfo(QString::fromStdString(info.str()), InfoLevel::INFO);

        // 检查机器人是否已加载mesh文件，未加载则进入等待
        if (!meshLoadedByRobot) {
            showInfo("机器人尚未加载Mesh文件，进入等待状态", InfoLevel::INFO);
            showWaitingAnimation("等待机器人加载Mesh文件...");
            currentAutoFlowStage = FlowStage::WAITING_MESH_LOAD;
            waitMeshBeforeGrinding = true;
            return;
        }

        // 发送开始打磨信号
        emit sendStartPolishInfoSig(true);

        startBreathing(ui->btnStartGrind);

        // 记录开始打磨的时间
        plrcd.startPolishTime = QDateTime::currentDateTime();
        polishStartTime = QDateTime::currentDateTime();
        if (polishDurationTimer) polishDurationTimer->start();

        showInfo("已发送打磨请求，等待打磨", InfoLevel::INFO);
    }


}

void DashboardPage::proceedToManualSelection()
{
    ui->btnSelectRegion->setEnabled(true);
    ui->btnClearSelection->setEnabled(true);
    ui->btnConfirmSelection->setEnabled(true);

    // 清理对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }

    // 进入手动选择模式
    autoModeManualSelection = true;

    // 设置流程状态为选择区域
    if (autoEnabled && isRunning) {
        currentAutoFlowStage = FlowStage::SELECT_REGION;
    }

    // 启用相关按钮（选择区域、清除选择、确认选择）
    ui->btnSelectRegion->setEnabled(true);
    ui->btnClearSelection->setEnabled(true);
    ui->btnConfirmSelection->setEnabled(true);

    // 停止按钮的绿色呼吸效果
    stopBreathing(ui->btnSelectRegion);

    showInfo("已进入手动选择模式，请选择区域后点击确认", InfoLevel::INFO);
}


void DashboardPage::on_btnRotateForward_clicked()
{
    // 从配置文件读取默认旋转角度
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    double angle = jsonfile->getDefaultRotationAngle();

    if (angle == 0.0) {
        QMessageBox::warning(this, "警告", "默认旋转角度未设置，请在设置页面配置！");
        return;
    }
    emit sendRotateSig(angle);
    hasRotatedSinceLastGrind = true;  // 标记已翻转
    showInfo(QString("发送正转指令，角度: %1°").arg(angle), InfoLevel::INFO);
}

void DashboardPage::on_btnRotateReverse_clicked()
{
    // 从配置文件读取默认旋转角度
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    double angle = jsonfile->getDefaultRotationAngle();

    if (angle == 0.0) {
        QMessageBox::warning(this, "警告", "默认旋转角度未设置，请在设置页面配置！");
        return;
    }
    emit sendRotateSig(angle * -1);
    hasRotatedSinceLastGrind = true;  // 标记已翻转
    showInfo(QString("发送反转指令，角度: %1°").arg(angle), InfoLevel::INFO);
}

void DashboardPage::on_btnRotateForwardFineTune_clicked()
{
    // 从配置文件读取微调旋转角度
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    double angle = jsonfile->getFineTuneRotationAngle();

    if (angle == 0.0) {
        QMessageBox::warning(this, "警告", "微调旋转角度未设置，请在设置页面配置！");
        return;
    }
    emit sendRotateSig(angle);
    hasRotatedSinceLastGrind = true;  // 标记已翻转
    showInfo(QString("发送正转微调指令，角度: %1°").arg(angle), InfoLevel::INFO);
}

void DashboardPage::on_btnRotateReverseFineTune_clicked()
{
    // 从配置文件读取微调旋转角度
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    double angle = jsonfile->getFineTuneRotationAngle();

    if (angle == 0.0) {
        QMessageBox::warning(this, "警告", "微调旋转角度未设置，请在设置页面配置！");
        return;
    }
    emit sendRotateSig(angle * -1);
    hasRotatedSinceLastGrind = true;  // 标记已翻转
    showInfo(QString("发送反转微调指令，角度: %1°").arg(angle), InfoLevel::INFO);
}

// 停止旋转按钮已移除
// void DashboardPage::on_btnStopRotation_clicked()
// {
//     emit sendStopRotationSig();
//     showInfo("发送停止旋转指令", InfoLevel::INFO);
// }

void DashboardPage::on_btnEndGrinding_clicked()
{
    emit sendChectRadiusDetecSig();
//    QMessageBox::StandardButton reply = QMessageBox::question(
//        this,
//        "确认操作",
//        "确定要结束打磨吗？",
//        QMessageBox::Yes | QMessageBox::No);

//    if (reply == QMessageBox::Yes) {
//        emit sendEndGrindingSig();
//        showInfo("发送结束打磨指令", InfoLevel::INFO);
//    }
}

void DashboardPage::on_btnInlet_clicked()
{
    // 从配置文件读取物料小车位置配置
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    MaterialCartPos cartPos = jsonfile->getMaterialCartPos();

    // 发送物料小车位置信号，接收端使用 feedingPos1 字段
    emit sendMaterialCartPosSig(cartPos.feedingPos1);
    showInfo(QString("发送入料1指令，位置: %1").arg(cartPos.feedingPos1), InfoLevel::INFO);

    m_head = 1;
    m_face = 1;
}

void DashboardPage::on_btnInlet_2_clicked()
{
    // 从配置文件读取物料小车位置配置
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    MaterialCartPos cartPos = jsonfile->getMaterialCartPos();

    // 发送物料小车位置信号，接收端使用 feedingPos2 字段
    emit sendMaterialCartPosSig(cartPos.feedingPos2);
    showInfo(QString("发送入料2指令，位置: %1").arg(cartPos.feedingPos2), InfoLevel::INFO);

    m_head = 2;
    m_face = 1;
}

void DashboardPage::on_btnOutlet_clicked()
{
    QMessageBox::StandardButton reply = QMessageBox::question(
        this,
        "确认操作",
        "确定要执行出料操作吗？",
        QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        // 从配置文件读取物料小车位置配置
        ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
        MaterialCartPos cartPos = jsonfile->getMaterialCartPos();

        // 发送物料小车位置信号，接收端使用 startPos 字段
        emit sendReturnToZeroSig(cartPos.startPos);

        showInfo("发送归零指令", InfoLevel::INFO);
        emit sendCarMotorResetSig(true);

        // 出料：清零本工件累计打磨时长
        jsonfile->setWorkpiecePolishDuration(0);
        polishStartTime = QDateTime();
        showInfo("出料完成，工件累计打磨时长已清零", InfoLevel::INFO);
    }

    m_head = 1;
    m_face = 1;
    m_isNew = true;
}

#if VERSION_2_6_2
void DashboardPage::on_btnReleaseDiskClamp_clicked()
{
    emit sendModbusDigitalOutputSig(1, true);
    showInfo("发送圆盘夹具释放指令（DO1=true）", InfoLevel::INFO);
}

void DashboardPage::on_btnClampDiskClamp_clicked()
{
    emit sendModbusDigitalOutputSig(1, false);
    showInfo("发送圆盘夹具夹紧指令（DO1=false）", InfoLevel::INFO);
}

void DashboardPage::on_btnReleaseGrinderClamp_clicked()
{
    emit sendModbusDigitalOutputSig(3, true);
    showInfo("发送砂轮夹具释放指令（DO3=true）", InfoLevel::INFO);
}

void DashboardPage::on_btnClampGrinderClamp_clicked()
{
    emit sendModbusDigitalOutputSig(3, false);
    showInfo("发送砂轮夹具夹紧指令（DO3=false）", InfoLevel::INFO);
}
#endif

void DashboardPage::on_btnForward_clicked()
{
    // 从配置文件读取物料小车位置配置
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    MaterialCartPos cartPos = jsonfile->getMaterialCartPos();

    // 设置前进距离为正数（直接使用配置中的 forwardDis 值）
    MaterialCartPos pos = cartPos;
    pos.forwardDis = cartPos.forwardDis;  // 使用配置中的值（正数表示前进）

    // 发送物料小车位置信号，接收端使用 forwardDis 字段
    emit sendMaterialCarForwardSig(pos.forwardDis);
    showInfo(QString("发送物料前进指令，距离: %1").arg(pos.forwardDis), InfoLevel::INFO);
}

void DashboardPage::on_btnBackward_clicked()
{
    // 从配置文件读取物料小车位置配置
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    MaterialCartPos cartPos = jsonfile->getMaterialCartPos();

    emit sendMaterialCarForwardSig(cartPos.forwardDis*-1);
    showInfo(QString("发送物料后退指令，距离: %1").arg(cartPos.forwardDis), InfoLevel::INFO);
}


void DashboardPage::handleRotationAndContinue()
{
    // 从配置文件读取旋转次数
    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    int rotationCount = jsonfile->getRotationCount();

    double rotationAngle = 360.0 / (rotationCount + 1);

    showInfo(QString("发送旋转指令，角度: %1° (360° / %2)，准备继续第 %3 次打磨流程（拍照->选择区域->打磨）")
             .arg(rotationAngle, 0, 'f', 2)
             .arg(rotationCount + 1)
             .arg(currentGrindCount + 1), InfoLevel::INFO);

    // 发送正转信号
    emit sendRotateSig(rotationAngle);

    selectionConfirmed = false;
    fileLoaded = false;

}

void DashboardPage::resetAutoFlowState()
{
    // 重置自动流程阶段
    currentAutoFlowStage = FlowStage::IDLE;

    // 重置运行状态
    isRunning = false;
    isPaused = false;

    // 重置打磨计数
//    currentGrindCount = 0;

    // 重置流程进度标志
    cameraWarmedUp = false;
    calibrationDone = false;
    fileLoaded = false;
    selectionConfirmed = false;
    meshLoadedByRobot = false;

    // 重置标定相关标志
    needCalibrationRestart = false;


    // 重置选择模式
    selectionMode = false;
    isSelecting = false;
    autoModeManualSelection = false;
    waitMeshBeforeGrinding = false;

    // 停止所有按钮的呼吸效果
//    stopAllBreathing();

    // 清理倒计时对话框和定时器
    if (countdownTimer) {
        countdownTimer->stop();
        countdownTimer->deleteLater();
        countdownTimer = nullptr;
    }
    if (countdownDialog) {
        countdownDialog->close();
        countdownDialog->deleteLater();
        countdownDialog = nullptr;
    }

    // 停止打磨时长监测定时器，并保存已累计的打磨时长
    if (polishDurationTimer && polishDurationTimer->isActive()) {
        polishDurationTimer->stop();
    }
    checkPolishDuration();

    // 清空显示的文件
    clearDisplayedFile();

    // 隐藏等待动画和文字标签（如果正在显示）
    if (waitingMovie && waitingMovie->state() == QMovie::Running) {
        waitingMovie->stop();
    }
    if (waitingLabel && waitingLabel->isVisible()) {
        waitingLabel->hide();
    }
    if (waitingTextLabel && waitingTextLabel->isVisible()) {
        waitingTextLabel->hide();
    }

    // 重置暂停按钮图标
    ui->pauseResumeBtn->setIcon(QIcon(":/icon/icons/robot_stop.png"));

    showInfo("自动流程已重置", InfoLevel::INFO);

    stopBreathing(ui->btnWarmup);
    stopBreathing(ui->btnCapture);
    stopBreathing(ui->btnSelectRegion);
    stopBreathing(ui->btnStartGrind);

    ui->label->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_2->setPixmap(QPixmap(":/icon/icons/down_grey.png"));
    ui->label_3->setPixmap(QPixmap(":/icon/icons/down_grey.png"));

    updateStatusOverlay();
}

// 获取流程阶段对应的UI配置
StageConfig DashboardPage::getStageConfig(FlowStage stage)
{
#if VERSION_2_6_3
    // 解锁模式：所有流程按钮全部可用，无呼吸效果，标签全绿
    if (m_forceFlowUnlocked) {
        return {1,1,1,1,1,1,  0,0,0,0,  1,1,1};
    }
#endif

    // 配置表：集中管理所有流程阶段的UI状态
    // 格式：{预热, 拍照, 选区, 清除, 确认, 打磨} | {呼吸:预热, 拍照, 选区, 打磨} | {标签1, 2, 3}
    static const QMap<FlowStage, StageConfig> configs = {
        // 阶段               按钮启用状态(6个)              呼吸效果(4个)        标签状态(3个)
        {FlowStage::IDLE,              {1,0,0,0,0,0,  1,0,0,0,  0,0,0}},
        {FlowStage::WARMUP,            {1,0,0,0,0,0,  1,0,0,0,  1,0,0}},
        {FlowStage::WARMUP_DONE,       {1,0,0,0,0,0,  1,0,0,0,  1,0,0}},
        {FlowStage::DISK_DETECT,       {1,0,0,0,0,0,  1,0,0,0,  1,0,0}},
        {FlowStage::DISK_DETECT_DONE,  {1,1,0,0,0,0,  1,1,0,0,  1,0,0}},
        {FlowStage::NEED_CALIBRATION,  {1,1,0,0,0,0,  1,1,0,0,  1,0,0}},
        {FlowStage::CAPTURE,           {1,1,0,0,0,0,  1,1,0,0,  1,1,0}},
        {FlowStage::CAPTURE_DONE,      {1,1,1,1,1,0,  1,1,1,0,  1,1,0}},
        {FlowStage::WAITING_MESH_LOAD, {1,1,1,1,1,0,  1,1,1,0,  1,1,0}},
        {FlowStage::SELECT_REGION,     {1,1,1,1,1,0,  1,1,1,0,  1,1,0}},
        {FlowStage::SELECT_REGION_DONE,{1,1,1,1,1,1,  1,1,1,0,  1,1,1}},
        {FlowStage::GRIND,             {0,0,0,0,0,0,  0,0,0,0,  0,0,0}},
        {FlowStage::GRIND_DONE,        {1,0,0,0,0,0,  1,0,0,0,  0,0,0}},
    };

    return configs.value(stage, {0,0,0,0,0,0, 0,0,0,0, 0,0,0}); // 默认全部禁用
}

// 设置标签图标（流程指示箭头）
void DashboardPage::setLabelIcon(QLabel* label, int state)
{
    const QString iconPath = (state == 1) ? ":/icon/icons/down_green.png" : ":/icon/icons/down_grey.png";
    label->setPixmap(QPixmap(iconPath));
}

// 应用流程阶段配置到UI
void DashboardPage::applyStageConfig(const StageConfig& config)
{
    // 批量设置按钮启用状态
    ui->btnWarmup->setEnabled(config.enableWarmup);
    ui->btnCapture->setEnabled(config.enableCapture);
    ui->btnSelectRegion->setEnabled(config.enableSelectRegion);
    ui->btnClearSelection->setEnabled(config.enableClearSelection);
    ui->btnConfirmSelection->setEnabled(config.enableConfirmSelection);
    ui->btnStartGrind->setEnabled(config.enableStartGrind);

    // 批量设置呼吸效果
    config.breathWarmup ? startBreathing(ui->btnWarmup) : stopBreathing(ui->btnWarmup);
    config.breathCapture ? startBreathing(ui->btnCapture) : stopBreathing(ui->btnCapture);
    config.breathSelectRegion ? startBreathing(ui->btnSelectRegion) : stopBreathing(ui->btnSelectRegion);
    config.breathStartGrind ? startBreathing(ui->btnStartGrind) : stopBreathing(ui->btnStartGrind);

    // 批量设置流程指示标签
    setLabelIcon(ui->label, config.label1);
    setLabelIcon(ui->label_2, config.label2);
    setLabelIcon(ui->label_3, config.label3);
}

// 流程管理：根据当前阶段更新UI状态
void DashboardPage::processManage()
{
    updateStatusOverlay();

    if (autoEnabled) {
        // 自动模式：待实现
        return;
    } else {
        // 手动模式：查找并应用对应阶段的配置
        StageConfig config = getStageConfig(currentMaunalFlowStage);
        applyStageConfig(config);
    }
}


// 保存 Splitter 状态
void DashboardPage::saveSplitterState()
{
    QSettings settings("PolishingAPP", "DashboardPage");
    settings.setValue("topRowSplitter", ui->topRowSplitter->saveState());
}

// 恢复 Splitter 状态
void DashboardPage::restoreSplitterState()
{
    QSettings settings("PolishingAPP", "DashboardPage");
    if (settings.contains("topRowSplitter")) {
        ui->topRowSplitter->restoreState(settings.value("topRowSplitter").toByteArray());
    } else {
        // 如果没有保存的状态，设置默认比例
        // 左侧物料控制：300，中间相机视图：按比例拉伸，右侧日志：700
        QList<int> sizes;
        sizes << 300 << 600 << 700;  // 默认比例
        ui->topRowSplitter->setSizes(sizes);
    }
}

// 处理 Splitter 拖拽，更新 VTK 渲染窗口
void DashboardPage::onSplitterMoved(int pos, int index)
{
    Q_UNUSED(pos);
    Q_UNUSED(index);

    // 当 splitter 被拖拽时，强制更新 VTK 渲染窗口
    if (eiVtkPtr && eiVtkPtr->getRenderWindow()) {
        // 获取新的窗口大小并通知 VTK 渲染窗口
        vtkSmartPointer<vtkGenericOpenGLRenderWindow> renderWindow = eiVtkPtr->getRenderWindow();
        if (renderWindow) {
            // 强制渲染窗口重新调整大小并渲染
            renderWindow->Render();
        }

        // 更新 QVTKOpenGLNativeWidget
        ui->glView->update();
    }
}

// ========== ROS话题槽函数实现 ==========

void DashboardPage::recvRotateMotorStatusSlot(const int& status)
{

}

void DashboardPage::recvMoveMotorStatusSlot(const int& status)
{

}

void DashboardPage::recvSafeDoorStatusSlot(const bool& isOpen)
{

    static bool last_flag = false;
    if (last_flag == isOpen) return;

    if (isOpen) {
        // 安全门打开时的处理逻辑
        showInfo("⚠️ 安全门或急停已打开", InfoLevel::WARNING);
    } else {
        // 安全门关闭时的处理逻辑
        showInfo("✅ 安全门或急停已关闭", InfoLevel::INFO);
    }

    last_flag = isOpen;
}

void DashboardPage::recvResetBtnStatusSlot(const bool& isPressed)
{
    static bool last_flag = false;
    if (last_flag == isPressed) return;

    // TODO: 根据复位按钮状态处理逻辑
    if (isPressed) {
        // 复位按钮按下时的处理逻辑
        showInfo("复位按钮已按下", InfoLevel::INFO);
    } else {
        showInfo("复位按钮松开状态", InfoLevel::INFO);
    }

    last_flag = isPaused;
}

void DashboardPage::recvFacePolishingRateSlot(const float& rate)
{
    m_facePolishingRate = rate;
}

void DashboardPage::recvPolishingRateSlot(const float& rate)
{
//    if (rate == 0.00) return;

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();
    int workpieceDuration = jsonfile->getWorkpiecePolishDuration();
    int totalMinutes = workpieceDuration / 60;
    int totalSecs = workpieceDuration % 60;

    QString progressMsg = QString("打磨率: %1%\n本工件累计打磨时长: %2分%3秒")
                          .arg(rate, 0, 'f', 1)
                          .arg(totalMinutes)
                          .arg(totalSecs);
    showInfo(progressMsg, InfoLevel::INFO);
    QMessageBox::information(this, "消息", progressMsg);
}

void DashboardPage::recvCalibrationDoneSlot(const bool& success)
{
    if (takeType == TakePhotoType::OVERTAKE) return;

    if (autoEnabled){

    } else {
        hideWaitingAnimation();

        if (success){
            QMessageBox::information(this, "消息", "手眼标定成功");
            showInfo("✅ 手眼标定成功", InfoLevel::INFO);
        } else {
            QMessageBox::critical(this, "错误", "手眼标定失败，请查看标定板是否安装正确");

        }
    }
}

void DashboardPage::showWaitingAnimation(const QString& message)
{
    // 设置等待动画覆盖整个窗口
    waitingLabel->setGeometry(rect());

    // 启动动画
    waitingMovie->start();
    waitingLabel->show();
    waitingLabel->raise();

    // 设置并显示文字提示
    waitingTextLabel->setText(QString("<font color='white' size='5'><b>%1</b></font>").arg(message));
    QRect windowRect = rect();
    int textHeight = 60;
    int textWidth = windowRect.width() * 0.8;
    int xPos = (windowRect.width() - textWidth) / 2;
    int yPos = windowRect.height() / 2 + 100;
    waitingTextLabel->setGeometry(xPos, yPos, textWidth, textHeight);
    waitingTextLabel->show();
    waitingTextLabel->raise();
}

void DashboardPage::hideWaitingAnimation()
{
    // 停止动画
    if (waitingMovie && waitingMovie->state() == QMovie::Running) {
        waitingMovie->stop();
    }

    // 隐藏动画标签
    if (waitingLabel && waitingLabel->isVisible()) {
        waitingLabel->hide();
    }

    // 隐藏文字标签
    if (waitingTextLabel && waitingTextLabel->isVisible()) {
        waitingTextLabel->hide();
    }

    // 恢复文字提示为默认文本
    waitingTextLabel->setText("<font color='white' size='5'><b>第一次相机预热需要等待10分钟左右</b></font>");
}

void DashboardPage::showRGBPreview(const QString& path)
{
    if (!rgbPreviewLabel) return;
    rgbPreviewPath    = path;
    rgbPreviewExpanded = false;
    updateRGBPreviewGeometry();
    rgbPreviewLabel->show();
    rgbPreviewLabel->raise();
}

void DashboardPage::hideRGBPreview()
{
    if (!rgbPreviewLabel) return;
    rgbPreviewLabel->hide();
    rgbPreviewExpanded = false;
    rgbPreviewPath.clear();
}

void DashboardPage::updateRGBPreviewGeometry()
{
    if (!rgbPreviewLabel || rgbPreviewPath.isEmpty()) return;

    QSize viewSize = ui->glView->size();

    QRect geom;
    if (rgbPreviewExpanded) {
        // 放大模式：占 glView 60%，居中
        int w = static_cast<int>(viewSize.width()  * 0.6);
        int h = static_cast<int>(viewSize.height() * 0.6);
        int x = (viewSize.width()  - w) / 2;
        int y = (viewSize.height() - h) / 2;
        geom = QRect(x, y, w, h);
    } else {
        // 正常模式：右下角，固定 240×180，边距 12px
        const int pw = 240, ph = 180, margin = 12;
        int x = viewSize.width()  - pw - margin;
        int y = viewSize.height() - ph - margin;
        geom = QRect(x, y, pw, ph);
    }

    rgbPreviewLabel->setGeometry(geom);

    QPixmap pix(rgbPreviewPath);
    if (!pix.isNull()) {
        rgbPreviewLabel->setPixmap(
            pix.scaled(geom.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
}

void DashboardPage::applyStatusOverlayText(const QString& text, const QString& dotColor)
{
    if (!statusOverlayLabel) return;
    statusOverlayLabel->setText(
        QString("<span style='color:%1; font-size:16px;'>●</span>"
                "<span style='color:white; font-size:13px;'>&nbsp;%2</span>")
        .arg(dotColor).arg(text));
}

void DashboardPage::updateStatusOverlay()
{
    if (!statusOverlayLabel) return;

    FlowStage stage = autoEnabled ? currentAutoFlowStage : currentMaunalFlowStage;

    struct StageInfo { QString text; QString color; };
    static const QMap<FlowStage, StageInfo> stageMap = {
        {FlowStage::IDLE,               {"空闲",       "#888888"}},
        {FlowStage::WARMUP,             {"预热中",      "#FFC107"}},
        {FlowStage::WARMUP_DONE,        {"预热完成",    "#FFC107"}},
        {FlowStage::DISK_DETECT,        {"圆盘检测中",  "#2196F3"}},
        {FlowStage::DISK_DETECT_DONE,   {"圆盘检测完成","#2196F3"}},
        {FlowStage::NEED_CALIBRATION,   {"需要标定",    "#FF5722"}},
        {FlowStage::CAPTURE,            {"拍照中",      "#00BCD4"}},
        {FlowStage::CAPTURE_DONE,       {"拍照完成",    "#00BCD4"}},
        {FlowStage::WAITING_MESH_LOAD,  {"等待加载中",  "#FFC107"}},
        {FlowStage::SELECT_REGION,      {"选择区域中",  "#9C27B0"}},
        {FlowStage::SELECT_REGION_DONE, {"区域已选定",  "#9C27B0"}},
        {FlowStage::GRIND,              {"打磨中",      "#4CAF50"}},
        {FlowStage::GRIND_DONE,         {"打磨完成",    "#4CAF50"}},
    };

    StageInfo si = stageMap.value(stage, {"未知", "#888888"});

    if (stage == FlowStage::GRIND) {
        // 打磨中：启动闪烁，立即显示实色圆点
        if (statusBlinkTimer && !statusBlinkTimer->isActive()) {
            statusBlinkVisible = true;
            statusBlinkTimer->start();
        }
        applyStatusOverlayText(si.text, si.color);
    } else {
        // 其他阶段：停止闪烁，正常显示
        if (statusBlinkTimer && statusBlinkTimer->isActive()) {
            statusBlinkTimer->stop();
            statusBlinkVisible = true;
        }
        applyStatusOverlayText(si.text, si.color);
    }

    // 定位到 glView 右上角
    const int margin = 12;
    const int w = 150, h = 34;
    int x = ui->glView->width() - w - margin;
    int y = margin;
    statusOverlayLabel->setGeometry(x, y, w, h);
    statusOverlayLabel->show();
    statusOverlayLabel->raise();
}

void DashboardPage::showCalibTipImage(int tipNumber)
{
    // 保存当前显示的图片编号
    currentCalibTipNumber = tipNumber;

    // 根据参数选择要显示的图片
    QString imagePath;
    if (tipNumber == 2) {
        imagePath = ":/icon/icons/calib_tip2.png";
    } else {
        imagePath = ":/icon/icons/calib_tip1.png";
    }

    // 加载标定提示图片
    QPixmap calibTipPixmap(imagePath);

    if (calibTipPixmap.isNull()) {
        qDebug() << "Failed to load" << imagePath;
        // 如果图片加载失败，仍然显示原来的 QMessageBox
        QMessageBox::warning(this, "警告",
                             tipNumber == 2 ? "标定已完成" : "检测到需要手眼标定，请安装好标定板之后进行手眼标定");
        return;
    }

    // 设置标定提示覆盖整个窗口
    calibTipLabel->setGeometry(rect());

    // 计算图片显示大小（保持宽高比，最大不超过窗口的80%）
    QSize windowSize = size();
    QSize imageSize = calibTipPixmap.size();

    // 计算缩放比例
    double scaleW = (windowSize.width() * 0.8) / imageSize.width();
    double scaleH = (windowSize.height() * 0.8) / imageSize.height();
    double scale = qMin(scaleW, scaleH);

    // 缩放图片
    QSize scaledSize = imageSize * scale;
    QPixmap scaledPixmap = calibTipPixmap.scaled(scaledSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    // 创建一个临时标签来居中显示图片
    QLabel* imageLabel = new QLabel(calibTipLabel);
    imageLabel->setObjectName("calibTipImageLabel");  // 设置对象名称，方便后续查找
    imageLabel->setPixmap(scaledPixmap);
    imageLabel->setAlignment(Qt::AlignCenter);

    // 将图片标签居中
    int x = (calibTipLabel->width() - scaledSize.width()) / 2;
    int y = (calibTipLabel->height() - scaledSize.height()) / 2;
    imageLabel->setGeometry(x, y, scaledSize.width(), scaledSize.height());
    imageLabel->show();

    // 定位关闭按钮在图片的右上角
    int btnX = x + scaledSize.width() - calibTipCloseBtn->width() - 10;
    int btnY = y + 10;
    calibTipCloseBtn->move(btnX, btnY);
    calibTipCloseBtn->show();
    calibTipCloseBtn->raise();  // 确保按钮在最上层

    // 显示标定提示
    calibTipLabel->show();
    calibTipLabel->raise();  // 确保在最上层
}

void DashboardPage::hideCalibTipImage()
{
    // 隐藏标定提示图片
    if (calibTipLabel && calibTipLabel->isVisible()) {
        // 清理所有子控件（除了关闭按钮）
        QList<QLabel*> childLabels = calibTipLabel->findChildren<QLabel*>();
        for (QLabel* label : childLabels) {
            if (label != calibTipLabel) {
                delete label;
            }
        }

        calibTipLabel->hide();
    }

    // 隐藏关闭按钮
    if (calibTipCloseBtn && calibTipCloseBtn->isVisible()) {
        calibTipCloseBtn->hide();
    }
}

void DashboardPage::checkPolishDuration()
{
    // 停止实时监测定时器
    if (polishDurationTimer && polishDurationTimer->isActive()) {
        polishDurationTimer->stop();
    }

    // 如果没有记录开始时间，跳过
    if (!polishStartTime.isValid()) {
        return;
    }

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();

    // 计算本次打磨耗时（秒）
    int elapsedSeconds = polishStartTime.secsTo(QDateTime::currentDateTime());
    if (elapsedSeconds < 0) elapsedSeconds = 0;

    // 读取已累计的打磨时长，加上本次耗时（换盘检测用）
    int totalPolishDuration = jsonfile->getPolishDuration() + elapsedSeconds;
    jsonfile->setPolishDuration(totalPolishDuration);

    // 工件累计打磨时长（仅出料时清零）
    int workpieceDuration = jsonfile->getWorkpiecePolishDuration() + elapsedSeconds;
    jsonfile->setWorkpiecePolishDuration(workpieceDuration);

    showInfo(QString("本次打磨耗时: %1 秒，换盘累计: %2 秒，工件累计: %3 秒")
             .arg(elapsedSeconds).arg(totalPolishDuration).arg(workpieceDuration), InfoLevel::INFO);

    // 重置本次开始时间
    polishStartTime = QDateTime();
}

void DashboardPage::onPolishDurationTimerTick()
{
    if (!polishStartTime.isValid()) {
        return;
    }

    ConfigJsonFile* jsonfile = ConfigJsonFile::getInstance();

    // 读取换盘时长设定值，为0表示关闭功能
    int discChangeDuration = jsonfile->getDiscChangeDuration();
    if (discChangeDuration <= 0) {
        return;
    }

    // 计算当前已经过的时间
    int elapsedSeconds = polishStartTime.secsTo(QDateTime::currentDateTime());
    if (elapsedSeconds < 0) elapsedSeconds = 0;

    // 总时长 = 已保存的累计时长 + 本次已经过时间
    int totalSoFar = jsonfile->getPolishDuration() + elapsedSeconds;

    // 判断是否超过阈值（首次为换盘时长，后续为上次提醒时长 + 30分钟）
    int threshold = (nextDiscChangeCheckTime > 0) ? nextDiscChangeCheckTime : discChangeDuration;

    if (totalSoFar >= threshold) {
        // 停止定时器
        polishDurationTimer->stop();

        // 先保存当前累计时长
        jsonfile->setPolishDuration(totalSoFar);
        // 重置开始时间为当前（后续burningOverSlot只累计剩余部分）
        polishStartTime = QDateTime::currentDateTime();

        // 发送暂停指令
        emit sendRobotStatusSig(false);
        showInfo("累计打磨时长已超过换盘时长，已暂停机器人", InfoLevel::WARNING);

        // 弹窗提醒
        int totalMinutes = totalSoFar / 60;
        int totalSecs = totalSoFar % 60;
        int limitMinutes = discChangeDuration / 60;
        int limitSecs = discChangeDuration % 60;

        QMessageBox msgBox(this);
        msgBox.setWindowTitle("换盘提醒");
        msgBox.setIcon(QMessageBox::Warning);

        QPushButton* startChangeBtn = msgBox.addButton("开始换盘", QMessageBox::AcceptRole);
        QPushButton* continueBtn = nullptr;

        if (discChangeContinueCount < MAX_CONTINUE_COUNT) {
            // 还可以继续打磨
            int remainTimes = MAX_CONTINUE_COUNT - discChangeContinueCount;
            msgBox.setText(QString("打磨盘累计使用时长: %1分%2秒\n已超过设定的换盘时长: %3分%4秒\n\n机器人已暂停，请更换打磨盘！\n（还可继续打磨 %5 次，每次30分钟后再次提醒）")
                           .arg(totalMinutes).arg(totalSecs)
                           .arg(limitMinutes).arg(limitSecs)
                           .arg(remainTimes));
            continueBtn = msgBox.addButton("继续打磨", QMessageBox::RejectRole);
        } else {
            // 已达到最大继续次数，强制换盘
            msgBox.setText(QString("打磨盘累计使用时长: %1分%2秒\n已超过设定的换盘时长: %3分%4秒\n\n已连续 %5 次选择继续打磨，必须更换打磨盘！")
                           .arg(totalMinutes).arg(totalSecs)
                           .arg(limitMinutes).arg(limitSecs)
                           .arg(MAX_CONTINUE_COUNT));
        }

        msgBox.exec();

        if (msgBox.clickedButton() == startChangeBtn) {
            // 用户点击"开始换盘"，发送机器人归位信号，同时弹出换盘操作提示
            emit sendRobotHomingSig(true);
            emit sendDiscChangeSig(true);
            showInfo("已发送机器人归位信号，通知换盘开始", InfoLevel::INFO);

            // 直接弹出换盘操作提示
            showDiscChangeTipAndRestart();
            return;  // 换盘流程已重置，不再恢复机器人运行
        } else if (continueBtn && msgBox.clickedButton() == continueBtn) {
            // 用户选择继续打磨
            discChangeContinueCount++;
            // 下次提醒阈值 = 当前累计时长 + 30分钟
            nextDiscChangeCheckTime = totalSoFar + CONTINUE_REMIND_INTERVAL;
            showInfo(QString("继续打磨（第 %1/%2 次），%3 分钟后再次提醒")
                     .arg(discChangeContinueCount).arg(MAX_CONTINUE_COUNT).arg(CONTINUE_REMIND_INTERVAL / 60), InfoLevel::INFO);
        }

        // 恢复机器人运行
        emit sendRobotStatusSig(true);
        showInfo("已发送机器人继续工作信号", InfoLevel::INFO);

        // 重启定时器继续监测
        polishStartTime = QDateTime::currentDateTime();
        polishDurationTimer->start();
    }
}


