#ifndef LOGININTERFACE_H
#define LOGININTERFACE_H

#include <QDialog>

namespace Ui {
class LoginInterface;
}

class LoginInterface : public QDialog
{
    Q_OBJECT

public:
    explicit LoginInterface(QWidget *parent = nullptr);
    ~LoginInterface();

signals:
    void sendLoginInfoSig(const QString& accont, const QString& pswd);

private slots:
    void on_loginBtn_clicked();

private:
    Ui::LoginInterface *ui;

protected:
    void resizeEvent(QResizeEvent *event) override;
};

#endif // LOGININTERFACE_H
