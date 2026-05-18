QT       += core gui network websockets

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET = Polishing_APP
TEMPLATE = app

# The following define makes your compiler emit warnings if you use
# any feature of Qt which has been marked as deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# 测试/正式版本功能开关：1 = 测试版（开启），0 = 正式版（关闭）
DEFINES += VERSION_2_6_2=1
DEFINES += VERSION_2_6_3=1

INCLUDEPATH += ui
DEPENDPATH += ui

# You can also make your code fail to compile if you use deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

CONFIG += c++11

SOURCES += \
    commuication/tcp/eitcpsocket.cpp \
    commuication/websocket/eiwebsocket.cpp \
    helper/config/eijsonfile.cpp \
    helper/log/logger.cpp \
    helper/vtk/eivtkshow.cpp \
    main.cpp \
    ui/dashboardpage.cpp \
    ui/historypage.cpp \
    ui/logininterface.cpp \
    ui/mainwindow.cpp \
    ui/personnelmanagerdialog.cpp \
    ui/settingspage.cpp

HEADERS += \
    commuication/tcp/eitcpsocket.h \
    commuication/websocket/eiwebsocket.h \
    helper/common/eicommon.h \
    helper/config/eijsonfile.h \
    helper/log/logger.h \
    helper/vtk/eivtkshow.h \
    ui/dashboardpage.h \
    ui/historypage.h \
    ui/logininterface.h \
    ui/mainwindow.h \
    ui/personnelmanagerdialog.h \
    ui/settingspage.h

FORMS += \
    ui/dashboardpage.ui \
    ui/historypage.ui \
    ui/logininterface.ui \
    ui/mainwindow.ui \
    ui/personnelmanagerdialog.ui \
    ui/settingspage.ui

#引入VTK和PCL等include和lib文件
INCLUDEPATH += /usr/include/eigen3

INCLUDEPATH += /usr/local/include/vtk-8.2
LIBS += /usr/local/lib/libvtk*.so

INCLUDEPATH += /usr/local/include/pcl-1.13
LIBS += /usr/local/lib/libpcl_*.so

# 编译器与链接器设置
QMAKE_CXXFLAGS += -std=c++14 -pthread
#QMAKE_LFLAGS += -Wl,-rpath,/opt/ros/$$ROS_DISTRO/lib


# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    resources.qrc

RC_ICONS = icons/logo.ico



