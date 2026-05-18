#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QScreen>
#include <QMetaType>
#include <QProcess>

#include "ui/mainwindow.h"
#include "ui/logininterface.h"
#include "helper/log/logger.h"


int main(int argc, char *argv[]) {
    // 设置高DPI缩放策略
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);


    Logger::instance().log(spdlog::level::level_enum::info, "","**********Polish APP Start**********");

    app.setWindowIcon(QIcon(":/icon/icons/logo.ico"));
    app.setApplicationName("Polishing APP");



    QFile style(":/style.qss");
    if (style.open(QIODevice::ReadOnly)) {
        app.setStyleSheet(QString::fromUtf8(style.readAll()));
        style.close();
    }

    qRegisterMetaType<TakePhotoType>("TakePhotoType");
    qRegisterMetaType<RobotStatus>("RobotStatus");
    qRegisterMetaType<PolishRecord>("PolishRecord");
    qRegisterMetaType<Ei3DBox>("Ei3DBox");
    qRegisterMetaType<PolishInfo>("PolishInfo");
    qRegisterMetaType<InfoLevel>("InfoLevel");
    qRegisterMetaType<RequestType>("RequestType");
    qRegisterMetaType<NoetherParams>("NoetherParams");
    qRegisterMetaType<DescartesParams>("DescartesParams");
    qRegisterMetaType<WorkpieceInfo>("WorkpieceInfo");

    MainWindow w;

    if (w.performLogin()) {
        w.connectCom();
        // 设置合理的最小窗口尺寸
        w.setMinimumSize(1280, 720);

        // 获取主屏幕的可用区域（排除任务栏等）
        QScreen *screen = QApplication::primaryScreen();
        if (screen) {
            QRect screenGeometry = screen->availableGeometry();
            qDebug() << "Screen available geometry:" << screenGeometry;

            // 直接最大化，让Qt自动处理布局
            w.showMaximized();
        } else {
            // 备用方案
            w.showMaximized();
        }
        return app.exec();
    } else {
        return 0;
    }

}


