#include "personnelmanagerdialog.h"
#include "ui_personnelmanagerdialog.h"
#include <QMessageBox>
#include <QHeaderView>

PersonnelManagerDialog::PersonnelManagerDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::PersonnelManagerDialog)
{
    ui->setupUi(this);
    
    // 设置表格列宽自适应
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    
    // 加载数据
    loadData();
}

PersonnelManagerDialog::~PersonnelManagerDialog()
{
    delete ui;
}

void PersonnelManagerDialog::loadData()
{
    ui->tableWidget->setRowCount(0); // 清空
    auto list = PersonalInfoJsonFile::getInstance()->getAllPersons();
    
    for(const auto& p : list) {
        int row = ui->tableWidget->rowCount();
        ui->tableWidget->insertRow(row);
        ui->tableWidget->setItem(row, 0, new QTableWidgetItem(p.personalAccount));
        ui->tableWidget->setItem(row, 1, new QTableWidgetItem(p.personalName));
    }
}

void PersonnelManagerDialog::clearInputs()
{
    ui->lineEdit_account->clear();
    ui->lineEdit_password->clear();
    ui->lineEdit_name->clear();
}

void PersonnelManagerDialog::on_btnAdd_clicked()
{
    QString account = ui->lineEdit_account->text().trimmed();
    QString pwd = ui->lineEdit_password->text().trimmed();
    QString name = ui->lineEdit_name->text().trimmed();
    
    if(account.isEmpty() || pwd.isEmpty() || name.isEmpty()){
        QMessageBox::warning(this, "提示", "请填写完整信息");
        return;
    }
    
    PersonInfo info{account, pwd, name};
    if(PersonalInfoJsonFile::getInstance()->addPerson(info)){
        QMessageBox::information(this, "成功", "添加成功");
        loadData();
        clearInputs();
    } else {
        QMessageBox::warning(this, "失败", "添加失败，账号可能已存在");
    }
}

void PersonnelManagerDialog::on_btnUpdate_clicked()
{
    QString account = ui->lineEdit_account->text().trimmed();
    QString pwd = ui->lineEdit_password->text().trimmed();
    QString name = ui->lineEdit_name->text().trimmed();
    
    if(account.isEmpty()){
        QMessageBox::warning(this, "提示", "请选择或输入要修改的账号");
        return;
    }
    
    // 获取原信息
    PersonInfo oldInfo = PersonalInfoJsonFile::getInstance()->getPerson(account);
    if(oldInfo.personalAccount.isEmpty()){
        QMessageBox::warning(this, "错误", "找不到该账号");
        return;
    }
    
    // 如果密码为空则不修改
    if(pwd.isEmpty()){
        pwd = oldInfo.personalPSWD;
    }
    
    PersonInfo newInfo{account, pwd, name};
    if(PersonalInfoJsonFile::getInstance()->updatePerson(newInfo)){
        QMessageBox::information(this, "成功", "修改成功");
        loadData();
        clearInputs();
    } else {
        QMessageBox::warning(this, "失败", "修改失败");
    }
}

void PersonnelManagerDialog::on_btnDelete_clicked()
{
    int row = ui->tableWidget->currentRow();
    if(row < 0){
        QMessageBox::warning(this, "提示", "请选择要删除的行");
        return;
    }
    
    QString account = ui->tableWidget->item(row, 0)->text();
    if(QMessageBox::question(this, "确认", "确定删除该用户吗？") == QMessageBox::Yes){
        if(PersonalInfoJsonFile::getInstance()->deletePerson(account)){
            loadData();
            clearInputs();
        } else {
            QMessageBox::warning(this, "失败", "删除失败");
        }
    }
}

void PersonnelManagerDialog::on_btnRefresh_clicked()
{
    loadData();
}

void PersonnelManagerDialog::on_tableWidget_itemSelectionChanged()
{
    int row = ui->tableWidget->currentRow();
    if(row >= 0){
        QString account = ui->tableWidget->item(row, 0)->text();
        PersonInfo info = PersonalInfoJsonFile::getInstance()->getPerson(account);
        
        ui->lineEdit_account->setText(info.personalAccount);
        ui->lineEdit_password->setText(info.personalPSWD); // 回显密码
        ui->lineEdit_name->setText(info.personalName);
    }
}
