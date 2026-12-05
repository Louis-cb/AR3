#ifndef PZMSGDB_H
#define PZMSGDB_H

// ============================================================================
// 报文数据库移植
//
// 原程序用 ADO 连 Microsoft Access：`AR3\msg.mdb`，两张表 Recmsg / SendMsg。
// 相关代码分布在：
//   PzAppDlg.cpp      —— ConnectDatabase()，程序启动时打开连接
//   PzAppDlgDlg.cpp   —— 收到/发出报文后 insert into（22 处 ADO 调用）
//   MsgCtrl.cpp       —— 报文处理界面：select / delete（51 处 ADO 调用）
//   QueryData.cpp     —— 数据查询界面：select
//
// 建表语句的字段可以从原程序的 SQL 反推出来（PzAppDlgDlg.cpp 的 insert 语句）：
//   insert into Recmsg (xh,CmdCode,RecTime,SendUnit,MsgContent) values(%d,%d,NOW(),'%02d','…')
//   insert into SendMsg (xh,CmdCode,RecTime,SendUnit,MsgContent) values(…)
//   select xh as lastxh from Recmsg where id=(select max(id) from Recmsg)   ← 表里还有个自增 id
//
// Linux 上没有 Access/Jet 驱动，Qt 自带的 QSQLITE 是跨平台的，所以：
//   * 数据库文件改成 `data/msg.db`（SQLite），表名/字段名/语义与 Access 版完全一致；
//   * 老的 `AR3\msg.mdb` **不会**被自动导入（没有 mdb 解析器），需要时可用
//     Windows 下 Access 导成 CSV 再写个一次性导入脚本，见报告说明。
// ============================================================================

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class PzMsgDb : public QObject
{
    Q_OBJECT

public:
    // 一条报文记录，对应 Recmsg / SendMsg 表的一行
    struct Record
    {
        int xh = 0;          // 序号
        int cmdCode = 0;     // 报文代号（对应 MsgCtrl 里的 SendString 下标）
        QString time;        // RecTime，原 SQL 里用 NOW()，即 "yyyy-MM-dd HH:mm:ss"
        QString sendUnit;    // SendUnit，原 SQL 里是 '%02d'（两位站码）
        QString content;     // MsgContent 报文原始内容
    };

    static PzMsgDb &instance();
    ~PzMsgDb() override;

    // 打开数据库（默认 <数据目录>/msg.db，建表在首次打开时完成）
    bool open(const QString &path = QString());
    void close();
    bool isOpen() const { return m_open; }
    QString lastError() const { return m_lastError; }
    QString databasePath() const { return m_path; }

    // 对应原 PzAppDlgDlg 里收到报文后的 insert into Recmsg / SendMsg
    bool appendReceived(int cmdCode, const QString &sendUnit, const QString &content,
                        QString *insertedTime = nullptr);
    bool appendSent(int cmdCode, const QString &sendUnit, const QString &content,
                    QString *insertedTime = nullptr);

    // 对应原 MsgCtrl::ShowDBData() / ShowSendDBData()：整表按 xh 升序
    QVector<Record> receivedRecords() const;
    QVector<Record> sentRecords() const;

    // 对应原 MsgCtrl::RecMsgQuery()：按序号查一条（找不到返回 false）
    bool findRecord(bool received, int xh, Record *out) const;

    // 对应原 MsgCtrl::OnBtnQuery()（QueryData 界面）：
    //   msgType < 0 表示不限报文代号；时间串为空表示不限
    QVector<Record> query(bool received, int msgType,
                          const QString &timeFrom, const QString &timeTo) const;

    // 对应原 delete from Recmsg where xh=%d / delete from Recmsg（清空）
    bool removeOne(bool received, int xh);
    bool removeAll();

    // 对应原 select max(id)：取当前最大序号，新增时 xh = max+1
    int nextXh(bool received) const;

private:
    PzMsgDb();
    PzMsgDb(const PzMsgDb &) = delete;
    PzMsgDb &operator=(const PzMsgDb &) = delete;

    bool ensureSchema(const QString &connectionName);
    QString tableName(bool received) const;

    bool m_open;
    QString m_path;
    QString m_lastError;
};

#endif // PZMSGDB_H
