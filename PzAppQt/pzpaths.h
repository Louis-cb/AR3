#ifndef PZPATHS_H
#define PZPATHS_H

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>

// 原 MFC 程序的所有数据文件（气象表、弹道表、流程说明、外部计算程序等）都放在
// exe 同级目录，代码里直接用相对文件名打开，依赖“当前工作目录 = exe 目录”。
//
// Qt 版用 Qt Creator 构建时，可执行文件在影子构建目录里，相对路径会失效
// （例如点“显示流程内容”提示找不到 liuchengText.txt）。这里统一按下面的顺序找数据目录：
//   0. 环境变量 PZ_DATA_DIR（调试时想指定其它数据目录可以设它）
//   1. exe 同级 data          2. exe 同级
//   3. 从 exe 所在目录逐级向上（最多 6 层）：<上> data / <上> / <上> PzAppQt data
//      —— 覆盖 Qt Creator 把 exe 放在 <项目父目录>/build-PzAppQt-xxx/debug 的情况
//   4. 当前工作目录 data      5. 当前工作目录
// 找到第一个含关键数据文件的目录后缓存，后续调用不再遍历。
//
// 注意：这里不依赖编译期传入的源码路径（原来的 PZ_SOURCE_DIR 宏在路径含空格时
// 会把 make 命令拆断，导致编译失败），因此 Windows 路径含空格/括号、或整个工程
// 换到 Linux 都能正常工作。
inline QString pzDataDir()
{
    static QString cached;
    if (!cached.isEmpty()) {
        return cached;
    }

    // 用来判断“这个目录确实是数据目录”的标记文件，原程序必带
    const QStringList markers = QStringList()
        << QStringLiteral("liuchengText.txt")
        << QStringLiteral("weather.txt")
        << QStringLiteral("BRE3_Data.dat");

    const auto looksLikeDataDir = [&markers](const QString &dir) -> bool {
        if (dir.isEmpty()) {
            return false;
        }
        // Linux 区分大小写：标记文件也按"忽略大小写"匹配，避免数据目录被判成不存在
        const QDir d(dir);
        const QStringList entries = d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QString &marker : markers) {
            if (QFileInfo::exists(dir + QLatin1Char('/') + marker)) {
                return true;
            }
            for (const QString &entry : entries) {
                if (entry.compare(marker, Qt::CaseInsensitive) == 0) {
                    return true;
                }
            }
        }
        return false;
    };

    QStringList candidates;

    const QString envDir = qEnvironmentVariable("PZ_DATA_DIR");
    if (!envDir.isEmpty()) {
        candidates << envDir;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << appDir + QStringLiteral("/data") << appDir;

    // 影子构建目录：exe 在 <父目录>/build-PzAppQt-*/debug 下，数据在源码目录里
    QDir upDir(appDir);
    for (int level = 0; level < 6; ++level) {
        if (!upDir.cdUp()) {
            break;
        }
        const QString base = upDir.absolutePath();
        candidates << base + QStringLiteral("/data")
                   << base + QStringLiteral("/PzAppQt/data")
                   << base;
    }

    candidates << QDir::currentPath() + QStringLiteral("/data")
               << QDir::currentPath();

    for (const QString &dir : candidates) {
        if (!looksLikeDataDir(dir)) {
            continue;
        }
        // 关键：原工程的数据文件和移过去的 data 目录里**同名**（liuchengText.txt /
        // BRE3_Data.dat / weather.txt 两边都有），所以“工作目录 = 源码根目录”时
        // 会误判成源码根。这里再判一层：如果该目录下还有 PzAppQt/data，就优先用它。
        const QString nested = dir + QStringLiteral("/PzAppQt/data");
        cached = QDir::cleanPath(looksLikeDataDir(nested) ? nested : dir);
        return cached;
    }

    cached = appDir;   // 都没找到时退回 exe 目录，由调用方处理文件不存在
    return cached;
}

// 取数据文件的完整路径；文件不存在时仍返回数据目录下的路径，便于错误提示显示位置。
// [Linux 兼容] 按"大小写不敏感"在 dir 下找子项：Linux 区分大小写，而原工程里
// 大量文件名大小写混用（xz.dat 对 XZ.DAT、SG.exe 对 SG.EXE、gdwc.dat 对 gdwc.DAT …），
// Windows 下等价、Linux 下会直接打不开。这里先试精确名，失败再按目录项忽略大小写匹配。
inline QString pzResolveChild(const QString &dir, const QString &name)
{
    const QString exact = dir + QLatin1Char('/') + name;
    if (QFileInfo::exists(exact) || name.isEmpty()) {
        return exact;
    }
    const QDir d(dir);
    const QStringList entries = d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QString &entry : entries) {
        if (entry.compare(name, Qt::CaseInsensitive) == 0) {
            return dir + QLatin1Char('/') + entry;
        }
    }
    return exact;
}

// 逐级解析（支持 "map/Rwanda_StdVec.wks"、"AR3hh/res" 这类相对路径）
inline QString pzResolvePath(const QString &base, const QString &relative)
{
    QString cur = base;
    const QStringList parts = QString(relative).replace(QLatin1Char('\\'), QLatin1Char('/'))
                                  .split(QLatin1Char('/'), QString::SkipEmptyParts);
    for (const QString &part : parts) {
        cur = pzResolveChild(cur, part);
    }
    return cur;
}

inline QString pzDataFile(const QString &name)
{
    return pzResolvePath(pzDataDir(), name);
}

// 取数据目录下的子目录（如 Conf、AR3、AR3hh/res）
inline QString pzDataSubDir(const QString &sub)
{
    return pzResolvePath(pzDataDir(), sub);
}

// 原程序读 /Conf/Language.ini；数据目录里没有 Conf 时，回退到 exe 同级的 Conf。
inline QString pzConfFile(const QString &name)
{
    const QString inData = pzResolveChild(pzDataSubDir(QStringLiteral("Conf")), name);
    if (QFileInfo::exists(inData)) {
        return inData;
    }
    const QString besideExe = QCoreApplication::applicationDirPath()
                              + QStringLiteral("/Conf/") + name;
    if (QFileInfo::exists(besideExe)) {
        return besideExe;
    }
    return inData;
}

#endif // PZPATHS_H
