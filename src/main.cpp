// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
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

namespace {

void printUsage()
{
    QTextStream out(stdout);
    out << QCoreApplication::translate("main", "DiffScope - cross-platform file comparison tool\n\n")
        << QCoreApplication::translate("main", "Usage:\n")
        << QCoreApplication::translate("main", "  diffscope [options] <left> <right>\n")
        << QCoreApplication::translate("main", "  diffscope [options] --merge <base> <left> <right>\n\n")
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

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("DiffScope"));
    QApplication::setApplicationName(QStringLiteral("DiffScope"));
    QApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));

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
