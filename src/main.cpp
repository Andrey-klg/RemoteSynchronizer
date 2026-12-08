#include <QApplication>
#include <QCommandLineParser>
#include <iostream>

#include "window.h"

int main(int argc, char **argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]).startsWith("--headless-")) { headless = true; }
    }
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QCoreApplication::setOrganizationName("QtSyncProject");
    QCoreApplication::setApplicationName("QtSync");
    QCoreApplication::setApplicationVersion("1.0.0");
    std::unique_ptr<QCoreApplication> app;
    if (headless) {
        app.reset(new QCoreApplication(argc, argv));
    } else {
        app.reset(new QApplication(argc, argv));
    }
    const QString stateDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    app->setProperty("syncStateDirectory", stateDirectory);
    QCoreApplication::setApplicationName("RemoteSychronizer");
    if (!headless) { QApplication::setApplicationDisplayName("RemoteSychronizer"); }

    QCommandLineParser parser;
    parser.setApplicationDescription("RemoteSychronizer — двусторонняя синхронизация файлов / Qt 5.15.2");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({{"headless-server", "Сервер без графического интерфейса."},
                       {"headless-client", "Одна синхронизация без GUI."},
                       {"mode", "Начальный режим GUI: server или client.", "mode"},
                       {"host", "Адрес сервера / интерфейс прослушивания.", "host"},
                       {"port", "TCP-порт.", "port", "45454"},
                       {"share", "Общий файл или каталог; можно повторять.", "path"},
                       {"destination", "Каталог клиента.", "path"},
                       {"password", "Пароль (предпочтительно DATASYNC_PASSWORD).", "password"},
                       {"id", "Постоянный идентификатор сервера.", "id"},
                       {"delete-policy", "Удаления в CLI: ask, cancel, continue. По умолчанию ask.", "policy", "ask"},
                       {"screenshot", "Сохранить снимок интерфейса и завершить (для проверки оформления).", "png"}});
    parser.process(*app);
    if (headless) {
        if (parser.isSet("headless-server") == parser.isSet("headless-client")) {
            std::cerr << "Choose one headless mode\n";
            return 1;
        }
        bool ok = false;
        const int port = parser.value("port").toInt(&ok);
        if (!ok || port < (parser.isSet("headless-server") ? 0 : 1) || port > 65535) { return 1; }
        const QString policy = parser.value("delete-policy");
        if (policy != "ask" && policy != "cancel" && policy != "continue") { return 1; }
        QString pwd = parser.isSet("password") ? parser.value("password") : qEnvironmentVariable("DATASYNC_PASSWORD");
        Engine engine;
        bool requested = false, cancelled = false;
        QObject::connect(&engine, &Engine::log, [](const QString &s) {
            std::cout << s.toUtf8().constData() << std::endl;
        });
        QObject::connect(&engine, &Engine::error, app.get(), [&](const QString &s) {
            std::cerr << s.toUtf8().constData() << std::endl;
            app->exit(1);
        });
        QObject::connect(&engine, &Engine::serverActive, [&](bool on, int actualPort) {
            if (on) { std::cout << "LISTENING " << actualPort << std::endl; }
        });
        QObject::connect(&engine, &Engine::inventory, &engine, [&](const QVariantList &, bool) {
            if (!requested) {
                requested = true;
                QTimer::singleShot(0, &engine, &Engine::synchronize);
            }
        });
        QObject::connect(&engine, &Engine::deletionsRequired, &engine, [&](const QStringList &paths) {
            std::cout << "DELETIONS " << paths.size() << std::endl;
            for (const auto &p : paths) {
                std::cout << p.toUtf8().constData() << std::endl;
            }
            bool proceed = policy == "continue";
            if (policy == "ask") {
                std::cout << "Continue? [y/N]: " << std::flush;
                std::string answer;
                std::getline(std::cin, answer);
                proceed = answer == "y" || answer == "Y";
            }
            cancelled = !proceed;
            engine.confirmDeletions(proceed);
        });
        QObject::connect(&engine, &Engine::syncFinished, app.get(), [&](bool success) {
            std::cout << (success ? "SYNC_OK" : "SYNC_CANCELLED_OR_FAILED") << std::endl;
            app->exit(success ? 0 : (cancelled ? 2 : 1));
        });
        QTimer::singleShot(0, &engine, [&] {
            if (parser.isSet("headless-server")) {
                QSettings settings("QtSyncProject", "QtSync");
                QString id = parser.value("id");
                if (id.isEmpty()) {
                    id = settings.value("server/id").toString();
                    if (id.isEmpty()) {
                        id = Sync::nonce();
                        settings.setValue("server/id", id);
                    }
                }
                engine.startServer(parser.isSet("host") ? parser.value("host") : "0.0.0.0", port, pwd, parser.values("share"), id);
            } else {
                engine.connectClient(parser.isSet("host") ? parser.value("host") : "127.0.0.1", port, pwd, parser.value("destination"));
            }
        });
        return app->exec();
    }
    QApplication &gui = *static_cast<QApplication *>(app.get());
    applyTheme(gui);
    gui.setWindowIcon(applicationIcon(QColor("#70ddc8")));
    bool serverMode = parser.value("mode") == "server";
    if (!parser.isSet("mode")) {
        QDialog d;
        d.setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint);
        d.setWindowIcon(gui.windowIcon());
        d.setWindowTitle("Добро пожаловать в RemoteSychronizer");
        d.setMinimumWidth(580);
        QVBoxLayout layout(&d);
        layout.setContentsMargins(32, 30, 32, 30);
        layout.setSpacing(18);
        QLabel logo;
        logo.setPixmap(gui.windowIcon().pixmap(40, 40));
        QLabel brand("RemoteSychronizer");
        brand.setObjectName("brand");
        QHBoxLayout *brandLayout = new QHBoxLayout;
        brandLayout->setSpacing(12);
        brandLayout->addWidget(&logo);
        brandLayout->addWidget(&brand);
        brandLayout->addStretch();
        layout.addLayout(brandLayout);
        QLabel heading("Выберите режим работы");
        heading.setObjectName("title");
        layout.addWidget(&heading);
        QLabel hint("Обменивайтесь изменениями, сохраняйте версии и контролируйте удаления.");
        hint.setWordWrap(true);
        hint.setObjectName("muted");
        layout.addWidget(&hint);
        QPushButton server("Сервер синхронизации\nВыбрать файлы и открыть доступ");
        server.setObjectName("primary");
        server.setMinimumHeight(75);
        layout.addWidget(&server);
        QPushButton client("Клиент\nПодключиться и синхронизировать каталог");
        client.setMinimumHeight(75);
        layout.addWidget(&client);
        QObject::connect(&server, &QPushButton::clicked, &d, [&] {
            serverMode = true;
            d.accept();
        });
        QObject::connect(&client, &QPushButton::clicked, &d, [&] {
            serverMode = false;
            d.accept();
        });
        if (d.exec() != QDialog::Accepted) { return 0; }
    }
    MainWindow window(serverMode);
    window.show();
    if (parser.isSet("screenshot")) {
        QTimer::singleShot(600, &window, [&] {
            const bool ok = window.grab().save(parser.value("screenshot"));
            gui.exit(ok ? 0 : 1);
        });
    }
    return gui.exec();
}
