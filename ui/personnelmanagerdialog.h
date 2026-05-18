#ifndef PERSONNELMANAGERDIALOG_H
#define PERSONNELMANAGERDIALOG_H

#include <QDialog>
#include <QTableWidgetItem>
#include "helper/config/eijsonfile.h"

namespace Ui {
class PersonnelManagerDialog;
}

class PersonnelManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PersonnelManagerDialog(QWidget *parent = nullptr);
    ~PersonnelManagerDialog();

private slots:
    void on_btnAdd_clicked();
    void on_btnUpdate_clicked();
    void on_btnDelete_clicked();
    void on_btnRefresh_clicked();
    void on_tableWidget_itemSelectionChanged();

private:
    void loadData();
    void clearInputs();

    Ui::PersonnelManagerDialog *ui;
};

#endif // PERSONNELMANAGERDIALOG_H
