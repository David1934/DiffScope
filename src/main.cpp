// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
// 必须先引入 QtGlobal：Q_OS_WIN 等平台宏由它定义，
// 否则下面的 #ifdef Q_OS_WIN 会被当成假而跳过 windows.h。
#include <QtGlobal>

#ifdef Q_OS_WIN
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

#include "core/LanguageManager.h"
#include "core/Settings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTextStream>

#include <cstdio>
#include <cstring>

// 版本号由构建系统注入（CMakeLists.txt 的 project VERSION / diffscope.pro 的 VERSION），
// 升级版本只需修改构建文件；未定义时回退到占位版本。
#ifndef QWM_VERSION
#  define QWM_VERSION "1.0.0"
#endif

namespace {

void printUsage()
{
    QTextStream out(stdout);
    out << QCoreApplication::translate("main", "DiffScope - cross-platform file comparison tool\n\n")
        << QCoreApplication::translate("main", "Usage:\n")
        << QCoreApplication::translate("main", "  DiffScope [options] <left> <right>\n")
        << QCoreApplication::translate("main", "  DiffScope [options] --merge <base> <left> <right>\n\n")
        << QCoreApplication::translate("main", "Options:\n")
        << QCoreApplication::translate("main", "  --folder, --dir        Compare folders\n")
        << QCoreApplication::translate("main", "  --image                Compare images\n")
        << QCoreApplication::translate("main", "  --binary               Binary (hex) comparison\n")
        << QCoreApplication::translate("main", "  --table, --csv         Table (CSV/TSV) comparison\n")
        << QCoreApplication::translate("main", "  --merge, --three-way   Three-way merge (requires three paths)\n")
        << QCoreApplication::translate("main", "  --project <file>       Open a JSON project file\n")
        << QCoreApplication::translate("main", "  --ignore-case          Ignore case\n")
        << QCoreApplication::translate("main", "  --recursive            Compare folders recursively\n")
        << QCoreApplication::translate("main", "  --filter:<rule>        Set the folder filter\n")
        << QCoreApplication::translate("main", "  --new-instance         Force a new instance\n")
        << QCoreApplication::translate("main", "  --portable             Portable mode (settings next to the executable)\n")
        << QCoreApplication::translate("main", "  --help, -h             Show this help\n");
}

#ifdef Q_OS_WIN
// 显式设置 AppUserModelID，Windows 任务栏才能把窗口与本程序
//（及 .rc 嵌入的图标）正确关联，避免显示为未知应用的图标。
// 这里在运行时从 shell32.dll 解析该函数，而不是直接调用：
// 旧版 SDK/MinGW 的 shobjidl.h 会用 WIN32_WINNT 条件编译屏蔽其声明。
void applyAppUserModelId()
{
    using SetAppUserModelIdFn = HRESULT(WINAPI*)(PCWSTR);
    const HMODULE shell32 = ::LoadLibraryW(L"shell32.dll");
    if (!shell32)
        return;
    const FARPROC proc =
        ::GetProcAddress(shell32, "SetCurrentProcessExplicitAppUserModelID");
    if (!proc)
        return;
    // 用 memcpy 在函数指针间做位拷贝：直接 reinterpret_cast 会触发
    // -Wcast-function-type（本项目按错误处理），而 FARPROC 与目标
    // 函数指针宽度一致，位拷贝是明确定义的。
    SetAppUserModelIdFn fn = nullptr;
    static_assert(sizeof(fn) == sizeof(proc), "function pointer size mismatch");
    std::memcpy(&fn, &proc, sizeof(fn));
    fn(L"DiffScope.DiffScope");
    // 有意不释放 shell32：进程存活期间保持加载，避免图标关联失效。
}
#endif

} // namespace

int main(int argc, char* argv[])
{
#ifdef Q_OS_WIN
    applyAppUserModelId();
#endif

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("DiffScope"));
    QApplication::setApplicationName(QStringLiteral("DiffScope"));
    QApplication::setApplicationVersion(QStringLiteral(QWM_VERSION));
    // 优先使用多尺寸 ICO；ICO 图像插件不可用时回退到内嵌 SVG。
    QIcon windowIcon(QStringLiteral(":/icons/app.ico"));
    if (windowIcon.isNull())
        windowIcon = QIcon(QStringLiteral(":/icons/app.svg"));
    QApplication::setWindowIcon(windowIcon);

    QStringList arguments = QCoreApplication::arguments();
    if (!arguments.isEmpty())
        arguments.removeFirst();

    const bool portable = arguments.contains(QStringLiteral("--portable"));
    const bool forceNewInstance = arguments.contains(QStringLiteral("--new-instance"));
    qwm::Settings::instance().setPortableMode(portable);

    // 按设置加载界面语言（默认英文；中文需加载嵌入的 .qm）。
    qwm::LanguageManager::applyLanguage(app,
                                       qwm::LanguageManager::currentLanguage());

    if (arguments.contains(QStringLiteral("--help"))
        || arguments.contains(QStringLiteral("-h"))) {
        printUsage();
        return 0;
    }

    const QString theme = qwm::Settings::instance()
                              .value(QStringLiteral("Appearance/Theme"),
                                     QStringLiteral("light"))
                              .toString();
    qwm::Theme::apply(app, qwm::Theme::modeFromString(theme));

    const QString serverName = QStringLiteral("DiffScope.SingleInstance");
    const bool singleInstance =
        qwm::Settings::instance().singleInstance() && !forceNewInstance;

    // 已有实例：把命令行转发给它后退出。
    if (singleInstance) {
        QLocalSocket socket;
        socket.connectToServer(serverName);
        if (socket.waitForConnected(300)) {
            const QByteArray payload = arguments.join(QLatin1Char('\n')).toUtf8();
            socket.write(payload);
            socket.flush();
            socket.waitForBytesWritten(1000);
            socket.disconnectFromServer();
            return 0;
        }
    }

    qwm::MainWindow window;
    window.show();

    QLocalServer* server = nullptr;
    if (singleInstance) {
        QLocalServer::removeServer(serverName);
        server = new QLocalServer(&app);
        server->setSocketOptions(QLocalServer::UserAccessOption);
        if (!server->listen(serverName)) {
            // 监听失败不影响主功能，只是退化为多实例运行。
            server->deleteLater();
            server = nullptr;
        } else {
            QObject::connect(server, &QLocalServer::newConnection, &window,
                             [server, &window]() {
                                 while (QLocalSocket* socket = server->nextPendingConnection()) {
                                     auto process = [&window](QLocalSocket* client) {
                                         const QByteArray data = client->readAll();
                                         if (data.isEmpty())
                                             return;
                                         const QStringList args =
                                             QString::fromUtf8(data)
                                                 .split(QLatin1Char('\n'),
                                                        Qt::SkipEmptyParts);
                                         window.handleCommandLine(args);
                                         window.raise();
                                         window.activateWindow();
                                     };
                                     QObject::connect(socket, &QLocalSocket::readyRead,
                                                      &window, [socket, process] {
                                                          process(socket);
                                                      });
                                     QObject::connect(socket, &QLocalSocket::disconnected,
                                                      socket, &QObject::deleteLater);
                                     if (socket->bytesAvailable() > 0)
                                         process(socket);
                                 }
                             });
        }
    }

    window.handleCommandLine(arguments);
    return app.exec();
}