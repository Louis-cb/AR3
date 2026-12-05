#include <QApplication>
#include <QFont>
#include <QDebug>
#include <QTimer>

#ifdef Q_OS_WIN
// Qt 的头文件已先包含 windows.h，这里直接声明（user32.dll，Vista+）
extern "C" __declspec(dllimport) int __stdcall SetProcessDPIAware(void);
#endif

#include "mainwindow.h"

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // 不跟随 Windows 的显示缩放（125%/150%）：把进程声明为 DPI 感知，
    // 系统就不会再对窗口做位图拉伸，界面按物理像素 1:1 绘制。
    SetProcessDPIAware();
#endif

    // 关掉 Qt 自身的高 DPI 缩放，并强制按 96 DPI 计算字体尺寸，
    // 这样 14pt 在任何缩放下都渲染成 19px，与按像素写死的界面尺寸保持一致。
    QApplication::setAttribute(Qt::AA_DisableHighDpiScaling, true);
    QApplication::setAttribute(Qt::AA_Use96Dpi, true);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("PzAppDlg"));

    QFont font(QStringLiteral("宋体"));
    font.setPixelSize(19);   // 14pt @96dpi，固定像素，不随系统缩放变化
    app.setFont(font);

    MainWindow w;
    w.show();

    // 冒烟测试：PZ_SMOKE_PNG=<输出png> 时打开导航页、加载底图、截图后退出。
    // 用于 Linux（含 QT_QPA_PLATFORM=offscreen）与 CI 验证"界面能显示、地图能加载"。
    const QString smokePng = qEnvironmentVariable("PZ_SMOKE_PNG");
    if (!smokePng.isEmpty()) {
        QTimer::singleShot(1200, [&w, smokePng]() {
            const bool ok = w.pzSmokeTest(smokePng);
            qInfo() << "[SMOKE] RESULT" << (ok ? "OK" : "FAIL");
            QCoreApplication::exit(ok ? 0 : 3);
        });
    }

    return app.exec();
}
