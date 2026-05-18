#include "logininterface.h"
#include "ui_logininterface.h"

#include <QMessageBox>
#include <QGuiApplication>
#include <QScreen>
#include <QRect>
#include <QPixmap>
#include <QDebug>
#include "helper/config/eijsonfile.h"

LoginInterface::LoginInterface(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::LoginInterface)
{
    ui->setupUi(this);
    setWindowTitle("登陆界面");
    ui->logoLabel->setPixmap(QPixmap(":/icon/icons/11.png"));
}

LoginInterface::~LoginInterface()
{
    delete ui;
}

void LoginInterface::resizeEvent(QResizeEvent *event) {
    qDebug() << "Current size:" << width() << "x" << height();
    QDialog::resizeEvent(event);
}

void LoginInterface::on_loginBtn_clicked()
{
    QString account = ui->accontLineEdit->text().trimmed();
    QString password = ui->pswdLineEdit->text().trimmed();

    // 检查账号和密码是否为空
    if (account.isEmpty() || password.isEmpty()){
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.setWindowTitle("错误");
        msgBox.setText("账号或者密码不能为空");
        msgBox.setStandardButtons(QMessageBox::Ok);

        // Center on primary screen
        QScreen *screen = QGuiApplication::primaryScreen();
        QRect screenGeometry = screen->geometry();
        msgBox.move(screenGeometry.center() - msgBox.rect().center());

        msgBox.exec();
        return;
    }

    // 验证登录信息
    bool isValid = false;

    // 1. 首先检查是否为管理员
    ConfigJsonFile* configFile = ConfigJsonFile::getInstance();
    MannagerConfig managerConfig = configFile->getManagerConfig();

    if (account == managerConfig.userName && password == managerConfig.passWord) {
        // 管理员账号验证通过
        isValid = true;
    } else {
        // 2. 检查是否为已保存的人员
        PersonalInfoJsonFile* personFile = PersonalInfoJsonFile::getInstance();
        PersonInfo personInfo = personFile->getPerson(account);

        if (!personInfo.personalAccount.isEmpty() && personInfo.personalPSWD == password) {
            // 人员账号验证通过
            isValid = true;
        }
    }

    // 如果验证失败，显示错误信息
    if (!isValid) {
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.setWindowTitle("错误");
        msgBox.setText("账号或密码错误，请检查后重试");
        msgBox.setStandardButtons(QMessageBox::Ok);

        // Center on primary screen
        QScreen *screen = QGuiApplication::primaryScreen();
        QRect screenGeometry = screen->geometry();
        msgBox.move(screenGeometry.center() - msgBox.rect().center());

        msgBox.exec();
        return;
    }

    // 验证通过，发送登录信号
    emit sendLoginInfoSig(account, password);
}
