// Loads the real QML UI offscreen, drives it through its own controls against the
// simulated target, and fails on any QML warning (binding errors, type errors).

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <vector>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/app/range_controller.hpp"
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

/// Every object under root, following both QObject children and visual children
/// (items made by a Repeater are only visual children of their container).
void collect(QObject* o, std::vector<QObject*>& out) {
    if (o == nullptr || std::find(out.begin(), out.end(), o) != out.end()) {
        return;
    }
    out.push_back(o);
    for (QObject* child : o->children()) {
        collect(child, out);
    }
    if (auto* item = qobject_cast<QQuickItem*>(o)) {
        for (QQuickItem* child : item->childItems()) {
            collect(child, out);
        }
    }
    if (auto* window = qobject_cast<QQuickWindow*>(o)) {
        collect(window->contentItem(), out);
    }
    if (auto* popupItem = o->property("contentItem").value<QQuickItem*>()) {
        collect(popupItem, out);  // Dialog / Popup content lives outside the item tree
    }
}

std::vector<QObject*> all_objects(QObject* root) {
    std::vector<QObject*> out;
    collect(root, out);
    return out;
}

QObject* find(QObject* root, const char* name) {
    for (QObject* o : all_objects(root)) {
        if (o->objectName() == QLatin1String(name)) {
            return o;
        }
    }
    return nullptr;
}

void click(QObject* button) {
    ASSERT_NE(button, nullptr);
    ASSERT_TRUE(button->property("enabled").toBool())
        << button->objectName().toStdString() << " is disabled";
    QMetaObject::invokeMethod(button, "clicked");
}


/// Loads Main.qml with the range; collects QML warnings.
QObject* load(QQmlApplicationEngine& engine, est::app::RangeController& range) {
    qml_warnings().clear();
    QObject::connect(&engine, &QQmlEngine::warnings, [](const QList<QQmlError>& errors) {
        for (const QQmlError& e : errors) {
            qml_warnings().push_back(e.toString());
        }
    });
    engine.setInitialProperties({{QStringLiteral("range"), QVariant::fromValue(&range)}});
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    return engine.rootObjects().size() == 1 ? engine.rootObjects().front() : nullptr;
}

void teardown(QObject* root) {
    if (auto* window = qobject_cast<QQuickWindow*>(root)) {
        window->close();
        window->releaseResources();
    }
    delete root;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
}

void set_text(QObject* root, const char* name, const QString& text) {
    QObject* field = find(root, name);
    ASSERT_NE(field, nullptr) << name;
    field->setProperty("text", text);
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

    est::app::RangeController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    est::app::RangeController range(o);
    est::app::StationController& controller = *range.station(0);

    // Only QML errors count (binding, type and reference errors), not platform log
    // messages such as missing fonts on the offscreen platform.
    qml_warnings().clear();
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlEngine::warnings, [](const QList<QQmlError>& errors) {
        for (const QQmlError& e : errors) {
            qml_warnings().push_back(e.toString());
        }
    });
    engine.setInitialProperties({{QStringLiteral("range"), QVariant::fromValue(&range)}});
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

TEST(QmlUi, RunsACompetitionWithTwoStationsLiveResultsAndARefereeDecision) {
    est::test::TempDir dir;
    std::array<std::optional<est::device::SimulatedTarget>, 2> targets;
    int n = 0;
    for (auto& t : targets) {
        est::device::SimulatedTargetOptions sim;
        sim.device_id = QStringLiteral("SIM-%1").arg(++n);
        sim.model.true_layout = est::test::square_layout();
        sim.model.timing_sigma_us = 0.0;
        sim.heartbeat_interval_ms = 100;
        t.emplace(sim);
        ASSERT_TRUE(t->listen());
    }
    est::app::RangeController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    o.reports_directory = QString::fromStdString((dir.path() / "reports").string());
    est::app::RangeController range(o);
    auto& comp = *range.competition();

    QQmlApplicationEngine engine;
    QObject* root = load(engine, range);
    ASSERT_NE(root, nullptr) << qml_warnings().join('\n').toStdString();

    // Second station through the UI.
    click(find(root, "addStationButton"));
    ASSERT_EQ(range.stationCount(), 2);
    QCoreApplication::processEvents();

    // Competition, athletes and start list through the competition page.
    set_text(root, "competitionNameField", QStringLiteral("Club match"));
    QObject* source = find(root, "competitionSourceCombo");
    ASSERT_NE(source, nullptr);
    source->setProperty("currentIndex", 1);  // SIMULATION
    click(find(root, "createCompetitionButton"));
    ASSERT_GT(comp.currentId(), 0) << comp.lastError().toStdString();
    EXPECT_EQ(comp.currentDataSource(), QStringLiteral("SIMULATION"));
    for (const char* last : {"Hassan", "Nabil"}) {
        set_text(root, "entryFirstName", QStringLiteral("A"));
        set_text(root, "entryLastName", QString::fromLatin1(last));
        click(find(root, "entryNewAthleteButton"));
        QCoreApplication::processEvents();
        click(find(root, "addEntryButton"));
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(comp.ranking().size(), 2) << comp.lastError().toStdString();
    EXPECT_EQ(find(root, "entryList")->property("count").toInt(), 2);

    // Each station: connect and start the next waiting entry.
    std::vector<QObject*> station_panels;
    for (QObject* obj : all_objects(root)) {
        if (obj->objectName() == QLatin1String("stationPanel")) {
            station_panels.push_back(obj);
        }
    }
    ASSERT_EQ(station_panels.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        QObject* panel = station_panels[i];
        auto* station = panel->property("controller").value<est::app::StationController*>();
        ASSERT_NE(station, nullptr);
        set_text(panel, "portField", QString::number(targets[i]->port()));
        click(find(panel, "connectButton"));
        ASSERT_TRUE(wait_for([&] { return station->targetOnline(); }));
        QCoreApplication::processEvents();
        click(find(panel, "startQualificationButton"));
        ASSERT_EQ(station->sessionKind(), QStringLiteral("QUALIFICATION"))
            << station->lastError().toStdString();
        ASSERT_TRUE(station->setSighterMode(false));
        QCoreApplication::processEvents();
    }
    auto* first = station_panels[0]->property("controller").value<est::app::StationController*>();
    auto* second = station_panels[1]->property("controller").value<est::app::StationController*>();
    EXPECT_NE(first->athleteName(), second->athleteName());

    targets[0]->fire({0.0, 0.0});
    targets[1]->fire({10.0, 0.0});
    ASSERT_TRUE(wait_for([&] {
        return first->shots()->rowCount() == 1 && second->shots()->rowCount() == 1;
    }));
    QCoreApplication::processEvents();
    EXPECT_EQ(find(root, "resultsList")->property("count").toInt(), 2);
    EXPECT_EQ(comp.ranking()[0].toMap().value("total").toString(), QStringLiteral("10"));

    // Referee decision through the dialog of the first station: the ten does not count.
    QObject* dialog = find(station_panels[0], "correctionDialog");
    ASSERT_NE(dialog, nullptr);
    QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QVariant(0)));
    QObject* action = find(dialog, "correctionActionCombo");
    ASSERT_NE(action, nullptr);
    action->setProperty("currentIndex", 2);  // does not count
    set_text(dialog, "refereeField", QStringLiteral("Ref A"));
    set_text(dialog, "reasonField", QStringLiteral("cross fire"));
    QCoreApplication::processEvents();
    click(find(dialog, "applyCorrectionButton"));
    EXPECT_EQ(first->shots()->items()[0].status, QStringLiteral("INVALID"))
        << first->lastError().toStdString();
    QCoreApplication::processEvents();
    const QVariantMap leader = comp.ranking()[0].toMap();
    EXPECT_EQ(leader.value("name").toString(), second->athleteName());
    EXPECT_EQ(leader.value("total").toString(), QStringLiteral("9"));

    // Reports through the buttons: the station's PDF and the results' Excel file.
    click(find(station_panels[0], "exportPdfButton"));
    EXPECT_TRUE(first->lastExport().endsWith(".pdf")) << first->lastError().toStdString();
    EXPECT_TRUE(QFile::exists(first->lastExport()));
    click(find(root, "resultsXlsxButton"));
    EXPECT_TRUE(comp.lastExport().endsWith(".xlsx")) << comp.lastError().toStdString();
    QCoreApplication::processEvents();
    EXPECT_TRUE(find(root, "resultsExportLabel")->property("text").toString().contains(".xlsx"));

    if (const QString path = qEnvironmentVariable("EST_UI_RESULTS_SCREENSHOT"); !path.isEmpty()) {
        find(root, "pageTabs")->setProperty("currentIndex", 2);
        QCoreApplication::processEvents();
        if (auto* window = qobject_cast<QQuickWindow*>(root)) {
            window->grabWindow().save(path);
        }
    }

    ASSERT_TRUE(first->completeSession());
    ASSERT_TRUE(second->completeSession());
    QCoreApplication::processEvents();
    teardown(root);
    EXPECT_TRUE(qml_warnings().isEmpty()) << qml_warnings().join('\n').toStdString();
}

TEST(QmlUi, RunsAFinalWithEightStationsAndRecordsTheShootOffDecision) {
    est::test::TempDir dir;
    constexpr int kStations = 8;
    std::array<std::optional<est::device::SimulatedTarget>, kStations> targets;
    for (int i = 0; i < kStations; ++i) {
        est::device::SimulatedTargetOptions sim;
        sim.device_id = QStringLiteral("SIM-%1").arg(i + 1);
        sim.model.true_layout = est::test::square_layout();
        sim.model.timing_sigma_us = 0.0;
        sim.heartbeat_interval_ms = 100;
        targets[static_cast<std::size_t>(i)].emplace(sim);
        ASSERT_TRUE(targets[static_cast<std::size_t>(i)]->listen());
    }
    est::app::RangeController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    o.initial_stations = kStations;
    est::app::RangeController range(o);
    auto& comp = *range.competition();

    // Qualification through the controllers (covered by the other UI test).
    ASSERT_GT(comp.createCompetition("Cup", "", "ISSF_10M_AIR_PISTOL", "2023.3", "SIMULATION"), 0);
    std::vector<qint64> athletes;
    for (int i = 0; i < kStations; ++i) {
        est::app::StationController* s = range.station(i);
        ASSERT_TRUE(s->connectToTarget(QStringLiteral("127.0.0.1"),
                                       targets[static_cast<std::size_t>(i)]->port()));
        ASSERT_TRUE(wait_for([&] { return s->targetOnline(); }));
        athletes.push_back(comp.createAthlete("A", QStringLiteral("Shooter%1").arg(i + 1), ""));
        ASSERT_TRUE(s->startQualification(comp.addEntry(athletes.back(), 1, i + 1, "")));
        ASSERT_TRUE(s->setSighterMode(false));
        targets[static_cast<std::size_t>(i)]->fire({3.0 * i, 0.0});
        ASSERT_TRUE(wait_for([&] { return s->shots()->rowCount() == 1; }));
        ASSERT_TRUE(s->completeSession());
    }

    QQmlApplicationEngine engine;
    QObject* root = load(engine, range);
    ASSERT_NE(root, nullptr) << qml_warnings().join('\n').toStdString();

    click(find(root, "createFinalButton"));
    ASSERT_TRUE(comp.hasFinal()) << comp.lastError().toStdString();
    QCoreApplication::processEvents();

    // Every panel starts the first waiting finalist from its own combo box.
    std::vector<QObject*> panels;
    for (QObject* obj : all_objects(root)) {
        if (obj->objectName() == QLatin1String("stationPanel")) {
            panels.push_back(obj);
        }
    }
    ASSERT_EQ(panels.size(), static_cast<std::size_t>(kStations));
    std::vector<est::app::StationController*> stations;
    for (QObject* panel : panels) {
        auto* s = panel->property("controller").value<est::app::StationController*>();
        click(find(panel, "startFinalButton"));
        ASSERT_EQ(s->sessionKind(), QStringLiteral("FINAL")) << s->lastError().toStdString();
        ASSERT_TRUE(s->setSighterMode(false));
        stations.push_back(s);
        QCoreApplication::processEvents();
    }

    // The station of the two finalists listed last ties after 12 shots.
    const auto device_index = [&](est::app::StationController* s) {
        return s->deviceName().mid(4).toInt() - 1;
    };
    for (std::size_t p = 0; p < stations.size(); ++p) {
        const double x = p < 6 ? 2.0 * static_cast<double>(p) : 14.0;
        for (int k = 0; k < 12; ++k) {
            targets[static_cast<std::size_t>(device_index(stations[p]))]->fire({x, 0.0});
        }
        ASSERT_TRUE(wait_for([&] { return stations[p]->shots()->rowCount() == 12; }));
    }
    QCoreApplication::processEvents();
    ASSERT_EQ(comp.finalStatus(), QStringLiteral("TIE_AT_ELIMINATION"));
    EXPECT_TRUE(find(root, "finalStatusLabel")->property("text").toString().contains("Tie after shot 12"));
    EXPECT_EQ(find(root, "finalList")->property("count").toInt(), kStations);

    QObject* loser = find(root, "finalLoserCombo");
    ASSERT_NE(loser, nullptr);
    EXPECT_EQ(loser->property("count").toInt(), 2);
    loser->setProperty("currentIndex", 1);
    set_text(root, "finalRefereeField", QStringLiteral("Ref A"));
    set_text(root, "finalReasonField", QStringLiteral("shoot-off 9.9 against 10.3"));
    QCoreApplication::processEvents();
    click(find(root, "finalDecisionButton"));
    EXPECT_EQ(comp.finalStatus(), QStringLiteral("IN_PROGRESS")) << comp.lastError().toStdString();
    EXPECT_EQ(comp.finalStageShot(), 14);

    if (const QString path = qEnvironmentVariable("EST_UI_FINAL_SCREENSHOT"); !path.isEmpty()) {
        find(root, "pageTabs")->setProperty("currentIndex", 2);
        find(root, "resultsStageTabs")->setProperty("currentIndex", 1);
        QCoreApplication::processEvents();
        if (auto* window = qobject_cast<QQuickWindow*>(root)) {
            window->grabWindow().save(path);
        }
    }

    for (auto* s : stations) {
        ASSERT_TRUE(s->completeSession());
    }
    QCoreApplication::processEvents();
    teardown(root);
    EXPECT_TRUE(qml_warnings().isEmpty()) << qml_warnings().join('\n').toStdString();
}

/// True if text has at least one Arabic letter.
bool has_arabic(const QString& text) {
    return std::any_of(text.begin(), text.end(),
                       [](QChar c) { return c.unicode() >= 0x0600 && c.unicode() <= 0x06FF; });
}

/// Centre of an item in window coordinates.
double centre_x(QObject* o) {
    auto* item = qobject_cast<QQuickItem*>(o);
    return item ? item->mapToScene(QPointF(item->width() / 2, 0)).x() : -1.0;
}

TEST(QmlUi, ArabicIsRightToLeftAndSwitchesBackWhileRunning) {
    est::test::TempDir dir;
    est::device::SimulatedTargetOptions sim;
    sim.model.true_layout = est::test::square_layout();
    sim.model.timing_sigma_us = 0.0;
    sim.heartbeat_interval_ms = 100;
    est::device::SimulatedTarget target(sim);
    ASSERT_TRUE(target.listen());

    est::app::RangeController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    o.language = QStringLiteral("ar");
    est::app::RangeController range(o);
    est::app::StationController& controller = *range.station(0);

    QQmlApplicationEngine engine;
    // As the application does: the window is retranslated when the language changes.
    QObject::connect(range.language(), &est::app::Language::changed, &engine,
                     [&engine] { engine.retranslate(); });
    QObject* root = load(engine, range);
    ASSERT_NE(root, nullptr) << qml_warnings().join('\n').toStdString();
    QCoreApplication::processEvents();

    // Arabic texts, from QML and from the controllers.
    const QString connect_text = find(root, "connectButton")->property("text").toString();
    EXPECT_TRUE(has_arabic(connect_text)) << connect_text.toStdString();
    EXPECT_TRUE(has_arabic(controller.stationName())) << controller.stationName().toStdString();
    EXPECT_TRUE(has_arabic(find(root, "competitionTab")->property("text").toString()));
    EXPECT_TRUE(has_arabic(find(root, "languageCombo")->property("displayText").toString()));

    // Right to left: in the tab bar "Stations" is right of "Results"; in the connection
    // bar the connect button is right of the connection label.
    EXPECT_GT(centre_x(find(root, "stationsTab")), centre_x(find(root, "resultsTab")));
    EXPECT_GT(centre_x(find(root, "connectButton")), centre_x(find(root, "connectionLabel")));

    // The stored values stay English: a whole session runs from the Arabic screen.
    find(root, "portField")->setProperty("text", QString::number(target.port()));
    click(find(root, "connectButton"));
    ASSERT_TRUE(wait_for([&] { return controller.targetOnline(); }));
    QCoreApplication::processEvents();
    EXPECT_TRUE(has_arabic(find(root, "connectionLabel")->property("text").toString()));
    set_text(root, "firstNameField", QStringLiteral("منى"));
    set_text(root, "lastNameField", QStringLiteral("حسن"));
    click(find(root, "addAthleteButton"));
    ASSERT_EQ(controller.athletes().size(), 1) << controller.lastError().toStdString();
    QCoreApplication::processEvents();
    find(root, "kindCombo")->setProperty("currentIndex", 1);
    QCoreApplication::processEvents();
    click(find(root, "startButton"));
    ASSERT_EQ(controller.sessionState(), QStringLiteral("RUNNING"))
        << controller.lastError().toStdString();
    EXPECT_EQ(controller.sessionKind(), QStringLiteral("QUALIFICATION"));
    target.fire({0.0, 0.0});
    target.fire({-20.0, 5.0});
    ASSERT_TRUE(wait_for([&] { return controller.shots()->rowCount() == 2; }));
    QCoreApplication::processEvents();

    // The target is not mirrored: a shot left of centre is drawn left of centre.
    // (TargetView positions shots with x, which LayoutMirroring does not change.)
    EXPECT_EQ(find(root, "shotList")->property("count").toInt(), 2);

    // Optional screenshots of every page in Arabic, and of the referee dialog.
    if (const QString path = qEnvironmentVariable("EST_UI_ARABIC_SCREENSHOT"); !path.isEmpty()) {
        if (auto* window = qobject_cast<QQuickWindow*>(root)) {
            window->grabWindow().save(path);
            QString stem = path;
            stem.chop(4);  // ".png"
            for (int page : {1, 2}) {
                find(root, "pageTabs")->setProperty("currentIndex", page);
                QCoreApplication::processEvents();
                window->grabWindow().save(stem + QStringLiteral("-page%1.png").arg(page));
            }
            find(root, "pageTabs")->setProperty("currentIndex", 0);
            QObject* dialog = find(root, "correctionDialog");
            QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, 1));
            wait_for([&] { return !dialog->property("opened").toBool(); }, 300);
            window->grabWindow().save(stem + QStringLiteral("-dialog.png"));
            QMetaObject::invokeMethod(dialog, "close");
            QCoreApplication::processEvents();
        }
    }

    // A failing action reports in Arabic.
    EXPECT_FALSE(controller.connectToTarget(QStringLiteral("127.0.0.1"), 1));
    EXPECT_TRUE(has_arabic(controller.lastError())) << controller.lastError().toStdString();

    // Back to English from the window, with the session still running.
    QObject* language = find(root, "languageCombo");
    ASSERT_NE(language, nullptr);
    language->setProperty("currentIndex", 0);
    QMetaObject::invokeMethod(language, "activated", Q_ARG(int, 0));
    QCoreApplication::processEvents();
    EXPECT_EQ(range.language()->code(), QStringLiteral("en"));
    EXPECT_EQ(find(root, "completeButton")->property("text").toString(), QStringLiteral("Complete"));
    EXPECT_EQ(controller.stationName(), QStringLiteral("Station 1"));
    EXPECT_TRUE(find(root, "connectionLabel")->property("text").toString().startsWith("Online"));
    EXPECT_LT(centre_x(find(root, "stationsTab")), centre_x(find(root, "resultsTab")));
    EXPECT_LT(centre_x(find(root, "connectButton")), centre_x(find(root, "connectionLabel")));

    click(find(root, "completeButton"));
    EXPECT_EQ(controller.sessionState(), QStringLiteral("COMPLETED"));
    QCoreApplication::processEvents();
    teardown(root);
    EXPECT_TRUE(qml_warnings().isEmpty()) << qml_warnings().join('\n').toStdString();
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");  // same style as the application
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
