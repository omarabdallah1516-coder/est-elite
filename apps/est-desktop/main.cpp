// EST ELITE desktop application: the range (stations, competition, live results).

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include <exception>
#include <iostream>

#include "est/app/range_controller.hpp"

int main(int argc, char* argv[]) {
    // One look on every platform (the native Windows style depends on the OS theme).
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    }
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("EST ELITE"));
    QGuiApplication::setApplicationName(QStringLiteral("EST ELITE"));
    QGuiApplication::setApplicationVersion(QStringLiteral(EST_VERSION));

    // --smoke-test: start with an empty database in a temporary folder, load the whole UI
    // and exit 0 if it loaded. Used to check an installation (every DLL, plugin and QML
    // module present) without touching the user's data.
    const QStringList args = QGuiApplication::arguments();
    const bool smoke_test = args.contains(QStringLiteral("--smoke-test"));
    // Interface language: --language en|ar for this run, otherwise the last one chosen in
    // the window (stored in the user's settings; a smoke test never reads or writes them).
    QString language = smoke_test ? QStringLiteral("en")
                                  : QSettings().value(QStringLiteral("language"),
                                                      QStringLiteral("en")).toString();
    if (const qsizetype i = args.indexOf(QStringLiteral("--language")); i >= 0) {
        if (i + 1 >= args.size() || !est::app::Language::supported(args[i + 1])) {
            std::cerr << "--language needs en or ar\n";
            return 1;
        }
        language = args[i + 1];
    }
    if (!est::app::Language::supported(language)) {
        language = QStringLiteral("en");
    }
    QTemporaryDir smoke_dir;
    if (smoke_test && !smoke_dir.isValid()) {
        return 1;
    }
    const QString data_dir =
        smoke_test ? smoke_dir.path()
                   : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!QDir().mkpath(data_dir + QStringLiteral("/backups"))) {
        std::cerr << "cannot create data folder " << data_dir.toStdString() << '\n';
        return 1;
    }

    est::app::RangeController::Options options;
    options.database_path = data_dir + QStringLiteral("/est-elite.db");
    options.backup_directory = data_dir + QStringLiteral("/backups");
    const QString documents =
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    options.reports_directory =
        smoke_test ? data_dir + QStringLiteral("/reports")
                   : (documents.isEmpty() ? data_dir : documents) +
                         QStringLiteral("/EST ELITE Reports");
    if (smoke_test) {
        options.discovery_port = 0;  // no network listener
    }
    options.language = language;
    const QString user = qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER"));
    if (!user.isEmpty()) {
        options.actor = user;
    }

    std::unique_ptr<est::app::RangeController> range;
    try {
        range = std::make_unique<est::app::RangeController>(options);
    } catch (const std::exception& e) {
        std::cerr << "cannot open the database " << options.database_path.toStdString() << ": "
                  << e.what() << '\n';
        return 1;
    }

    QQmlApplicationEngine engine;
    const auto apply_direction = [&range] {
        QGuiApplication::setLayoutDirection(range->language()->rightToLeft() ? Qt::RightToLeft
                                                                             : Qt::LeftToRight);
    };
    apply_direction();
    QObject::connect(range->language(), &est::app::Language::changed, &engine,
                     [&engine, &range, apply_direction, smoke_test] {
                         apply_direction();
                         engine.retranslate();
                         if (!smoke_test) {
                             QSettings().setValue(QStringLiteral("language"),
                                                  range->language()->code());
                         }
                     });
    engine.setInitialProperties(
        {{QStringLiteral("range"), QVariant::fromValue(range.get())}});
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    if (smoke_test) {
        std::cout << "EST ELITE " << EST_VERSION << ": user interface loaded ("
                  << range->language()->code().toStdString() << ")\n";
        QTimer::singleShot(0, &app, [] { QCoreApplication::exit(0); });
    }
    return QGuiApplication::exec();
}
