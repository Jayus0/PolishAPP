#ifndef HISTORYPAGE_H
#define HISTORYPAGE_H

#include <QWidget>
#include <QLabel>
#include <QPixmap>

#include "helper/common/eicommon.h"
#include "helper/config/eijsonfile.h"

#include <vector>

namespace Ui { class HistoryPage; }

class HistoryPage : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPage(QWidget* parent = nullptr);
    ~HistoryPage() override;

signals:
    void backRequested();

public slots:

private slots:
    void on_btnQuery_clicked();
    void on_btnAll_clicked();
    void on_delDataBtn_clicked();
    void on_compareDataBtn_clicked();
    void onHeaderSectionResized(int logicalIndex, int oldSize, int newSize);

protected:
    //Event
    void resizeEvent(QResizeEvent *event) override;

public:
    //function

private:
    //function
    void initWidget();
    void initImageDisplays();

    bool showPreMeshFile(QString filename);
    bool showAfterMeshFile(QString filename);

public:
    //number

private:

    std::vector<PolishRecord> m_records;

    Ui::HistoryPage* ui;
};

#endif // HISTORYPAGE_H


