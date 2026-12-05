#ifndef QUERYDATA_H
#define QUERYDATA_H

#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Ui {
class QueryData;
}

// 对应原 MFC 类：CQueryData（资源 IDD_DLG_QUERYDATA，源文件 QueryData.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 功能：按“查询方式 + 报文编号 + 起止时间”查询接收报文，结果显示在 5 列的列表里。
//
// 原文有两点特殊之处，移植时保持行为一致：
//   1. OnBtnQuery() 只拼出 SQL，**从未真正执行**（函数在第 157 行就结束了，连
//      Recordset 都没打开），整个函数唯一会弹的提示是开头那句 MessageBox("database query!")；
//   2. 原 SQL 里的 "frm Recmsg" 是 "from" 的笔误；本文按“从接收报文表 Recmsg 查”理解。
class QueryData : public QDialog
{
    Q_OBJECT

public:
    explicit QueryData(QWidget *parent = nullptr);
    ~QueryData() override;

    // 原 DBConnection()（原文件第 183 行）：原函数体整段被注释掉、直接 return FALSE
    bool dbConnection();

    // 原 InitQueryDataList()（原文件第 96 行）：建立 5 列、列宽 60/60/100/100/240
    void initQueryDataList();

public slots:
    // 原 OnBtnClose()（原文件第 85 行）
    void onBtnClose();
    // 原 OnBtnQuery()（原文件第 112 行）
    void onBtnQuery();
    // 原 OnSelchangeComboQuerytype()（原文件第 159 行）
    void onSelchangeComboQuerytype();
    // 原 OnButton1()（原文件第 213 行，即“连接数据库”按钮）
    void onButton1();

    // 原程序没有的操作：按当前语言重建本界面的静态文案（标签/按钮/列头）。
    // 见 .cpp 里的说明 —— 本界面的词条不在 Conf/Language.ini 的 [QueryData] 节里。
    void retranslate();

private:
    // 原程序“取数据”的那一段：ADO 查 AR3\msg.mdb 的 Recmsg 表。
    // Qt 版没有数据库（报文已改成 MsgCtrl 里的内存表），这里先返回空表，
    // 具体 TODO 与建议接口见 .cpp 里的实现。
    QVector<QStringList> fetchRows(int msgType, const QString &key);

    Ui::QueryData *ui;
};

#endif // QUERYDATA_H
