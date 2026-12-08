// Loads the real QML UI offscreen, drives it through its own controls against the
// simulated target, and fails on any QML warning (binding errors, type errors).

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>

#include <gtest/gtest.h>

#include <functional>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/app/station_controller.hpp"
#include "est/device/simulated_target.hpp"

namespace {

QStringList& qml_warnings() {
    static QStringList list;
    return list;
}

bool wait_for(const std::function<bool()>& done, int timeout_ms = 5000) {
    QElapsedTimer t;
    t.start();
    while (!done()) {
        if (t.elapsed() > timeout_ms) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

QObject* find(QObject* root, const char* name) {
    return root->findChild<QObject*>(QString::fromLatin1(name));
}

void click(QObject* button) {
    ASSERT_NE(button, nullptr);
    ASSERT_TRUE(button->property("enabled").toBool())
        << button->objectName().toStdString() << " is disabled";
    QMetaObject::invokeMethod(button, "clicked");
}

}  // namespace

TEST(QmlUi, LoadsWithoutWarningsAndRunsASessionThroughItsControls) {
    est::test::TempDir dir;
    est::device::SimulatedTargetOptions sim;
    sim.model.true_layout = est::test::square_layout();
    sim.model.timing_sigma_us = 0.0;
    sim.heartbeat_interval_ms = 100;
    est::device::SimulatedTarget target(sim);
    ASSERT_TRUE(target.listen());

    est::app::StationController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    est::app::StationController controller(o);

    // Only QML errors count (binding, type and reference errors), not platform log
    // messages such as missing fonts on the offscreen platform.
    qml_warnings().clear();
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlEngine::warnings, [](const QList<QQmlError>& errors) {
        for (const QQmlError& e : errors) {
            qml_warnings().push_back(e.toString());
        }
    });
    engine.setInitialProperties({{QStringLiteral("controller"), QVariant::fromValue(&controller)}});
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    ASSERT_EQ(engine.rootObjects().size(), 1) << qml_warnings().join('\n').toStdString();
    QObject* root = engine.rootObjects().front();

    // Connect through the UI.
    find(root, "portField")->setProperty("text", QString::number(target.port()));
    click(find(root, "connectButton"));
    ASSERT_TRUE(wait_for([&] { return controller.targetOnline(); }));
    EXPECT_TRUE(find(root, "connectionLabel")->property("text").toString().contains("Online"));

    // Add an athlete through the UI; it becomes the selected athlete.
    find(root, "firstNameField")->setProperty("text", QStringLiteral("Mona"));
    find(root, "lastNameField")->setProperty("text", QStringLiteral("Hassan"));
    click(find(root, "addAthleteButton"));
    ASSERT_EQ(controller.athletes().size(), 1) << controller.lastError().toStdString();
    QCoreApplication::processEvents();
    EXPECT_EQ(find(root, "athleteCombo")->property("currentIndex").toInt(), 0);

    // Start, fire one sighter and two match shots, pause, resume, complete.
    click(find(root, "startButton"));
    ASSERT_EQ(controller.sessionState(), QStringLiteral("RUNNING"))
        << controller.lastError().toStdString();
    target.fire({0.0, 0.0});
    ASSERT_TRUE(wait_for([&] { return controller.shots()->rowCount() == 1; }));
    QObject* sighter = find(root, "sighterSwitch");
    ASSERT_NE(sighter, nullptr);
    sighter->setProperty("checked", false);
    QMetaObject::invokeMethod(sighter, "toggled");
    EXPECT_FALSE(controller.sighterMode());
    target.fire({0.0, 0.0});
    target.fire({10.0, 0.0});
    ASSERT_TRUE(wait_for([&] { return controller.shots()->rowCount() == 3; }));
    QCoreApplication::processEvents();
    EXPECT_EQ(find(root, "shotList")->property("count").toInt(), 3);
    EXPECT_EQ(find(root, "totalLabel")->property("text").toString(), controller.totalText());

    // Optional screenshot for documentation and visual review.
    if (const QString path = qEnvironmentVariable("EST_UI_SCREENSHOT"); !path.isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(root)) {
            QCoreApplication::processEvents();
            window->grabWindow().save(path);
        }
    }

    click(find(root, "pauseButton"));
    EXPECT_EQ(controller.sessionState(), QStringLiteral("PAUSED"));
    click(find(root, "pauseButton"));  // now labelled Resume
    EXPECT_EQ(controller.sessionState(), QStringLiteral("RUNNING"));
    click(find(root, "completeButton"));
    EXPECT_EQ(controller.sessionState(), QStringLiteral("COMPLETED"));
    QCoreApplication::processEvents();

    // Orderly teardown: release the scene graph before the engine goes away.
    if (auto* window = qobject_cast<QQuickWindow*>(root)) {
        window->close();
        window->releaseResources();
    }
    delete root;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    EXPECT_TRUE(qml_warnings().isEmpty()) << qml_warnings().join('\n').toStdString();
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");  // same style as the application
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
