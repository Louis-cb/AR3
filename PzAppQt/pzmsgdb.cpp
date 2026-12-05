#include "pzmsgdb.h"
#include "pzpaths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

// ============================================================================
// SQLite 实现。表结构与原 Access 版 msg.mdb 保持一致：
//
//   CREATE TABLE Recmsg(
//       id        INTEGER PRIMARY KEY AUTOINCREMENT,   -- 原 Access 的自增列，SQL 里用来取 max(id)
//       xh        INTEGER,                             -- 序号（界面显示的那一列）
//       CmdCode   INTEGER,                             -- 报文代号
//       RecTime   TEXT,                                -- 时间，原 SQL 用 NOW()
//       SendUnit  TEXT,                                -- 发送单位，原 SQL 用 '%02d'
//       MsgContent TEXT                                -- 报文原始内容
//   );
//   CREATE TABLE SendMsg( …同上… );
// ============================================================================

namespace {

// 连接名：QQ 自带驱动 + 独立名字，避免和工程里其它 QSqlDatabase 冲突
const char *const kConnectionName = "pz_msg_db";

QString nowText()
{
    // 原程序 SQL 里是 NOW()，Access 返回形如 2019-11-07 15:24:49
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

PzMsgDb &PzMsgDb::instance()
{
    static PzMsgDb db;
    return db;
}

PzMsgDb::PzMsgDb()
    : m_open(false)
{
}

PzMsgDb::~PzMsgDb()
{
    close();
}

QString PzMsgDb::tableName(bool received) const
{
    return received ? QStringLiteral("Recmsg") : QStringLiteral("SendMsg");
}

bool PzMsgDb::open(const QString &path)
{
    if (m_open) {
        return true;
    }

    m_path = path;
    if (m_path.isEmpty()) {
        // 默认放在**可执行文件旁边**：原程序也是把 msg.mdb 放在 exe 目录下的 AR3\ 里，
        // 属于“运行期可写数据”，不是随程序发布的只读数据文件。
        // （数据目录 pzDataDir() 可能解析到源码目录，写在那里会污染工程。）
        m_path = QCoreApplication::applicationDirPath() + QStringLiteral("/msg.db");
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath());

    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        m_lastError = QStringLiteral("Qt 没有 QSQLITE 驱动（plugins/sqldrivers/qsqlite.dll）");
        qWarning("PzMsgDb: %s", qPrintable(m_lastError));
        return false;
    }

    QSqlDatabase db = QSqlDatabase::contains(QString::fromLatin1(kConnectionName))
                          ? QSqlDatabase::database(QString::fromLatin1(kConnectionName))
                          : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                      QString::fromLatin1(kConnectionName));
    db.setDatabaseName(m_path);
    if (!db.open()) {
        m_lastError = QStringLiteral("打开数据库 %1 失败：%2").arg(m_path, db.lastError().text());
        qWarning("PzMsgDb: %s", qPrintable(m_lastError));
        return false;
    }
    if (!ensureSchema(QString::fromLatin1(kConnectionName))) {
        return false;
    }

    m_open = true;
    m_lastError.clear();
    qWarning("PzMsgDb: 已打开 %s", qPrintable(m_path));
    return true;
}

void PzMsgDb::close()
{
    if (QSqlDatabase::contains(QString::fromLatin1(kConnectionName))) {
        {
            QSqlDatabase db = QSqlDatabase::database(QString::fromLatin1(kConnectionName));
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(QString::fromLatin1(kConnectionName));
    }
    m_open = false;
}

bool PzMsgDb::ensureSchema(const QString &connectionName)
{
    QSqlDatabase db = QSqlDatabase::database(connectionName);
    const QStringList tables = { QStringLiteral("Recmsg"), QStringLiteral("SendMsg") };
    for (const QString &table : tables) {
        QSqlQuery q(db);
        const QString sql = QStringLiteral(
            "CREATE TABLE IF NOT EXISTS %1 ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " xh INTEGER,"
            " CmdCode INTEGER,"
            " RecTime TEXT,"
            " SendUnit TEXT,"
            " MsgContent TEXT)").arg(table);
        if (!q.exec(sql)) {
            m_lastError = QStringLiteral("建表 %1 失败：%2").arg(table, q.lastError().text());
            qWarning("PzMsgDb: %s", qPrintable(m_lastError));
            return false;
        }
    }
    return true;
}

int PzMsgDb::nextXh(bool received) const
{
    if (!m_open) {
        return 1;
    }
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    // 原程序的序号是“当前表里最大 xh + 1”
    q.prepare(QStringLiteral("SELECT IFNULL(MAX(xh), 0) FROM %1").arg(tableName(received)));
    if (q.exec() && q.next()) {
        return q.value(0).toInt() + 1;
    }
    return 1;
}

bool PzMsgDb::appendReceived(int cmdCode, const QString &sendUnit, const QString &content,
                             QString *insertedTime)
{
    if (!m_open) {
        return false;
    }
    const QString time = nowText();
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    // 与原 PzAppDlgDlg.cpp 的
    //   insert into Recmsg (xh,CmdCode,RecTime,SendUnit,MsgContent) values(%d,%d,NOW(),'%02d','…')
    // 等价，只是 xh 由这里算好，时间用本地时间字符串（同一格式）。
    q.prepare(QStringLiteral("INSERT INTO Recmsg (xh, CmdCode, RecTime, SendUnit, MsgContent)"
                             " VALUES (?, ?, ?, ?, ?)"));
    q.addBindValue(nextXh(true));
    q.addBindValue(cmdCode);
    q.addBindValue(time);
    q.addBindValue(sendUnit);
    q.addBindValue(content);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    if (insertedTime != nullptr) {
        *insertedTime = time;
    }
    return true;
}

bool PzMsgDb::appendSent(int cmdCode, const QString &sendUnit, const QString &content,
                         QString *insertedTime)
{
    if (!m_open) {
        return false;
    }
    const QString time = nowText();
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    q.prepare(QStringLiteral("INSERT INTO SendMsg (xh, CmdCode, RecTime, SendUnit, MsgContent)"
                             " VALUES (?, ?, ?, ?, ?)"));
    q.addBindValue(nextXh(false));
    q.addBindValue(cmdCode);
    q.addBindValue(time);
    q.addBindValue(sendUnit);
    q.addBindValue(content);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    if (insertedTime != nullptr) {
        *insertedTime = time;
    }
    return true;
}

QVector<PzMsgDb::Record> PzMsgDb::receivedRecords() const
{
    return query(true, -1, QString(), QString());
}

QVector<PzMsgDb::Record> PzMsgDb::sentRecords() const
{
    return query(false, -1, QString(), QString());
}

bool PzMsgDb::findRecord(bool received, int xh, Record *out) const
{
    if (!m_open) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    // 原 RecMsgQuery()：select * from Recmsg where xh = %d
    q.prepare(QStringLiteral("SELECT xh, CmdCode, RecTime, SendUnit, MsgContent FROM %1"
                             " WHERE xh = ?").arg(tableName(received)));
    q.addBindValue(xh);
    if (!q.exec() || !q.next()) {
        return false;
    }
    if (out != nullptr) {
        out->xh = q.value(0).toInt();
        out->cmdCode = q.value(1).toInt();
        out->time = q.value(2).toString();
        out->sendUnit = q.value(3).toString();
        out->content = q.value(4).toString();
    }
    return true;
}

QVector<PzMsgDb::Record> PzMsgDb::query(bool received, int msgType,
                                        const QString &timeFrom, const QString &timeTo) const
{
    QVector<Record> result;
    if (!m_open) {
        return result;
    }

    // QueryData 界面原来的 SQL（QueryData.cpp）：
    //   select xh, CmdCode, RecTime, SendUnit, MsgContent frm Recmsg where …
    // 原文里 "frm"、"whereand" 都是笔误，这里按正确语义拼：
    QString sql = QStringLiteral("SELECT xh, CmdCode, RecTime, SendUnit, MsgContent FROM %1")
                      .arg(tableName(received));
    QStringList conditions;
    if (msgType >= 0) {
        conditions << QStringLiteral("CmdCode = ?");
    }
    if (!timeFrom.isEmpty()) {
        conditions << QStringLiteral("RecTime >= ?");
    }
    if (!timeTo.isEmpty()) {
        conditions << QStringLiteral("RecTime <= ?");
    }
    if (!conditions.isEmpty()) {
        sql += QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));
    }
    sql += QStringLiteral(" ORDER BY xh ASC");

    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    q.prepare(sql);
    if (msgType >= 0) {
        q.addBindValue(msgType);
    }
    if (!timeFrom.isEmpty()) {
        q.addBindValue(timeFrom);
    }
    if (!timeTo.isEmpty()) {
        q.addBindValue(timeTo);
    }
    if (!q.exec()) {
        return result;
    }
    while (q.next()) {
        Record r;
        r.xh = q.value(0).toInt();
        r.cmdCode = q.value(1).toInt();
        r.time = q.value(2).toString();
        r.sendUnit = q.value(3).toString();
        r.content = q.value(4).toString();
        result.append(r);
    }
    return result;
}

bool PzMsgDb::removeOne(bool received, int xh)
{
    if (!m_open) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    // 原：delete from Recmsg where xh=%d
    q.prepare(QStringLiteral("DELETE FROM %1 WHERE xh = ?").arg(tableName(received)));
    q.addBindValue(xh);
    return q.exec();
}

bool PzMsgDb::removeAll()
{
    if (!m_open) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(QString::fromLatin1(kConnectionName)));
    // 原 OnDelAll()：delete from Recmsg + delete from SendMsg
    return q.exec(QStringLiteral("DELETE FROM Recmsg")) && q.exec(QStringLiteral("DELETE FROM SendMsg"));
}
