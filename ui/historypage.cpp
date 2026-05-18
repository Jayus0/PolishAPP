#include "historypage.h"
#include "ui_historypage.h"
#include <QPushButton>
#include <QDate>
#include <QMessageBox>
#include <QFile>
#include <QFileInfo>
#include <QSplitter>
#include <QHeaderView>
#include <QGridLayout>

#include "helper/config/eijsonfile.h"

HistoryPage::HistoryPage(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::HistoryPage) {
    ui->setupUi(this);
    connect(ui->btnBackToMain, &QPushButton::clicked, this, &HistoryPage::backRequested);

    initImageDisplays();
    initWidget();
}

HistoryPage::~HistoryPage() {
    delete ui;
}

void HistoryPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

void HistoryPage::initImageDisplays()
{
    const QString labelStyle =
        "QLabel {"
        "  background-color: #1a2535;"
        "  border: 1px solid #2d3f55;"
        "  border-radius: 4px;"
        "  color: #6b7682;"
        "  font-size: 14pt;"
        "}";
    ui->preImageLabel->setStyleSheet(labelStyle);
    ui->afterImageLabel->setStyleSheet(labelStyle);
    ui->preImageLabel->setMinimumSize(200, 150);
    ui->afterImageLabel->setMinimumSize(200, 150);
}

void HistoryPage::initWidget()
{
    ui->tableFields->setColumnCount(7);
    //设置表头
    QStringList hearders;
    hearders<<"工号"<<"姓名"<<"开始打磨时间"<<"结束打磨时间"<<"单次作业时长"<<"打磨率"<<"工件长宽高(mm*mm*mm)";
    ui->tableFields->setHorizontalHeaderLabels(hearders);

    // 设置选择行为
    ui->tableFields->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableFields->setSelectionMode(QAbstractItemView::SingleSelection);

    // 设置表头样式
    ui->tableFields->horizontalHeader()->setStretchLastSection(false);
    ui->tableFields->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    ui->tableFields->horizontalHeader()->setMinimumSectionSize(40);

    connect(ui->tableFields->horizontalHeader(), &QHeaderView::sectionResized,
            this, &HistoryPage::onHeaderSectionResized);

//    ui->tableFields->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
//    ui->tableFields->setEditTriggers(QAbstractItemView::NoEditTriggers);

    ui->tableFields->setAlternatingRowColors(false);

    ui->btnBackToMain->setIcon(QIcon(":/icon/icons/back.png"));
    ui->btnBackToMain->setIconSize(QSize(40,40));
    ui->btnBackToMain->setFixedSize(45, 45);

    // 设置左右面板初始比例 2:3
    ui->bodySplitter->setSizes({400, 600});
    ui->bodySplitter->setHandleWidth(6);

    // 顶部栏和筛选栏不拉伸，主体区占满剩余高度
    auto* gl = qobject_cast<QGridLayout*>(layout());
    if (gl) {
        gl->setRowStretch(0, 0);
        gl->setRowStretch(1, 0);
        gl->setRowStretch(2, 1);
    }
}

void HistoryPage::on_btnQuery_clicked()
{
    QDate s = ui->dateBegin->date();
    QDate e = ui->dateEnd->date();

    if (s > e)
    {
        QMessageBox::critical(this, "错误" ,"开始日期不能大于结束日期，请重新选择!!!");
        return;
    }

    EiJsonFile* jsonfile = EiJsonFile::getInstance();
    std::vector<PolishRecord> result = jsonfile->queryByTimeRange(QDateTime(s, QTime(0, 0, 0)), QDateTime(e, QTime(23, 59, 59)));

    m_records = result;

    ui->tableFields->setRowCount(static_cast<int>(result.size()));

    // 填充数据
    for (int row = 0; row < result.size(); ++row) {
        const auto& data = result[row];

        QString meshTip = QString("打磨前: %1\n打磨后: %2")
                              .arg(QString::fromStdString(data.startPolishMeshFileName))
                              .arg(QString::fromStdString(data.overPolishMeshFileName));

        auto setItem = [&](int col, QTableWidgetItem* item) {
            item->setToolTip(meshTip);
            ui->tableFields->setItem(row, col, item);
        };

        setItem(0, new QTableWidgetItem(data.operatorID));
        setItem(1, new QTableWidgetItem(data.operatorName));
        setItem(2, new QTableWidgetItem(data.startPolishTime.toString("yyyy-MM-dd hh:mm:ss")));
        setItem(3, new QTableWidgetItem(data.overPolishTime.toString("yyyy-MM-dd hh:mm:ss")));

        // 计算时间差并转换为字符串
        qint64 seconds = data.startPolishTime.secsTo(data.overPolishTime);
        int hours = seconds / 3600;
        int minutes = (seconds % 3600) / 60;
        int secs = seconds % 60;
        QString timeDiff = QString("%1:%2:%3")
                               .arg(hours, 2, 10, QLatin1Char('0'))
                               .arg(minutes, 2, 10, QLatin1Char('0'))
                               .arg(secs, 2, 10, QLatin1Char('0'));
        setItem(4, new QTableWidgetItem(timeDiff));

        setItem(5, new QTableWidgetItem(QString::number(data.polishRate, 'f', 1) + "%"));

        QString dimStr = QString("%1*%2*%3")
                             .arg(data.workpieceDimensions.x(), 0, 'f', 1)
                             .arg(data.workpieceDimensions.y(), 0, 'f', 1)
                             .arg(data.workpieceDimensions.z(), 0, 'f', 1);
        setItem(6, new QTableWidgetItem(dimStr));
    }
}

void HistoryPage::on_btnAll_clicked()
{
    EiJsonFile* jsonfile = EiJsonFile::getInstance();
    std::vector<PolishRecord> result = jsonfile->queryAll();

    m_records = result;

    ui->tableFields->setRowCount(static_cast<int>(result.size()));

    // 填充数据
    for (int row = 0; row < result.size(); ++row) {
        const auto& data = result[row];

        QString meshTip = QString("打磨前: %1\n打磨后: %2")
                              .arg(QString::fromStdString(data.startPolishMeshFileName))
                              .arg(QString::fromStdString(data.overPolishMeshFileName));

        auto setItem = [&](int col, QTableWidgetItem* item) {
            item->setToolTip(meshTip);
            ui->tableFields->setItem(row, col, item);
        };

        setItem(0, new QTableWidgetItem(data.operatorID));
        setItem(1, new QTableWidgetItem(data.operatorName));
        setItem(2, new QTableWidgetItem(data.startPolishTime.toString("yyyy-MM-dd hh:mm:ss")));
        setItem(3, new QTableWidgetItem(data.overPolishTime.toString("yyyy-MM-dd hh:mm:ss")));

        // 计算时间差并转换为字符串
        qint64 seconds = data.startPolishTime.secsTo(data.overPolishTime);
        int hours = seconds / 3600;
        int minutes = (seconds % 3600) / 60;
        int secs = seconds % 60;
        QString timeDiff = QString("%1:%2:%3")
                               .arg(hours, 2, 10, QLatin1Char('0'))
                               .arg(minutes, 2, 10, QLatin1Char('0'))
                               .arg(secs, 2, 10, QLatin1Char('0'));
        setItem(4, new QTableWidgetItem(timeDiff));

        setItem(5, new QTableWidgetItem(QString::number(data.polishRate, 'f', 1) + "%"));

        QString dimStr = QString("%1*%2*%3")
                             .arg(data.workpieceDimensions.x(), 0, 'f', 1)
                             .arg(data.workpieceDimensions.y(), 0, 'f', 1)
                             .arg(data.workpieceDimensions.z(), 0, 'f', 1);
        setItem(6, new QTableWidgetItem(dimStr));
    }
}

void HistoryPage::on_delDataBtn_clicked()
{
    int currentRow = ui->tableFields->currentRow();
    if (currentRow < 0 || currentRow >= m_records.size()) return;

    QMessageBox::StandardButton reply = QMessageBox::question(this, "确认","是否删除该条数据？");
    if (reply == QMessageBox::No) return;

    EiJsonFile* jsonfile = EiJsonFile::getInstance();
    bool flag = jsonfile->deleteData(m_records[currentRow]);

    if (flag) {
        m_records.erase(m_records.begin() + currentRow);
        ui->tableFields->removeRow(currentRow);
        QMessageBox::information(this, "消息", "数据删除成功");
    } else {
        QMessageBox::critical(this, "错误", "数据删除失败");
    }
}

void HistoryPage::on_compareDataBtn_clicked()
{
    int currentRow = ui->tableFields->currentRow();
    if (currentRow < 0 || currentRow >= static_cast<int>(m_records.size())) return;

    showPreMeshFile(QString::fromStdString(m_records[currentRow].startPolishRGBFileName));
    showAfterMeshFile(QString::fromStdString(m_records[currentRow].overPolishRGBFileName));
}

bool HistoryPage::showPreMeshFile(QString filename)
{
    if (filename.isEmpty() || !QFile::exists(filename)) {
        ui->preImageLabel->setText("无图像");
        qDebug() << filename + " 不存在";
        return false;
    }
    QPixmap pixmap(filename);
    if (pixmap.isNull()) {
        ui->preImageLabel->setText("图像加载失败");
        qDebug() << "Failed to load image: " << filename;
        return false;
    }
    ui->preImageLabel->setPixmap(
        pixmap.scaled(ui->preImageLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );
    return true;
}

bool HistoryPage::showAfterMeshFile(QString filename)
{
    if (filename.isEmpty() || !QFile::exists(filename)) {
        ui->afterImageLabel->setText("无图像");
        qDebug() << filename + " 不存在";
        return false;
    }
    QPixmap pixmap(filename);
    if (pixmap.isNull()) {
        ui->afterImageLabel->setText("图像加载失败");
        qDebug() << "Failed to load image: " << filename;
        return false;
    }
    ui->afterImageLabel->setPixmap(
        pixmap.scaled(ui->afterImageLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)
    );
    return true;
}

void HistoryPage::onHeaderSectionResized(int logicalIndex, int /*oldSize*/, int newSize)
{
    QHeaderView* header = ui->tableFields->horizontalHeader();
    int colCount = ui->tableFields->columnCount();
    int viewportWidth = ui->tableFields->viewport()->width();

    // 计算其他列已占用的宽度
    int otherWidth = 0;
    for (int i = 0; i < colCount; ++i) {
        if (i != logicalIndex)
            otherWidth += header->sectionSize(i);
    }

    // 当前列最多只能占满剩余空间
    int maxAllowed = viewportWidth - otherWidth;
    if (maxAllowed < header->minimumSectionSize())
        maxAllowed = header->minimumSectionSize();

    if (newSize > maxAllowed) {
        // 断开信号防止递归
        disconnect(header, &QHeaderView::sectionResized,
                   this, &HistoryPage::onHeaderSectionResized);
        header->resizeSection(logicalIndex, maxAllowed);
        connect(header, &QHeaderView::sectionResized,
                this, &HistoryPage::onHeaderSectionResized);
    }
}




