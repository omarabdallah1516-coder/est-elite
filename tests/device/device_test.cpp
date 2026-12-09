// End-to-end tests over real TCP sockets on localhost: SimulatedTarget -> TargetLink ->
// StationService -> ingest pipeline -> SQLite. All data here is SIMULATION data.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QElapsedTimer>
#include <QNetworkInterface>
#include <QNetworkProxy>

#include <gtest/gtest.h>

#include <functional>
#include <set>

#include "../data/test_support.hpp"
#include "../locate/layouts.hpp"
#include "est/device/discovery.hpp"
#include "est/device/simulated_target.hpp"
#include "est/device/station_service.hpp"
#include "est/rules/rule_set.hpp"

using est::device::LinkOptions;
using est::device::SimulatedTarget;
using est::device::SimulatedTargetOptions;
using est::device::StationService;
using est::device::TargetLink;

namespace {

/// Runs the event loop until `done` is true or `timeout_ms` passes.
bool wait_until(const std::function<bool()>& done, int timeout_ms = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

/// Lets the event loop run for a while (to prove that something does NOT happen).
void pump(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

SimulatedTargetOptions sim_options(std::uint32_t first_sequence = 1) {
    SimulatedTargetOptions o;
    o.model.true_layout = est::test::square_layout();
    o.model.timing_sigma_us = 0.0;
    o.heartbeat_interval_ms = 100;
    o.first_sequence = first_sequence;
    return o;
}

LinkOptions link_options(quint16 port) {
    LinkOptions o;
    o.port = port;
    o.silence_timeout_ms = 400;
    o.connect_timeout_ms = 1000;
    o.min_backoff_ms = 50;
    o.max_backoff_ms = 200;
    return o;
}

class DeviceTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        athlete_ = est::test::insert_athlete(db_->connection());
        sim_session_ = est::test::insert_session(db_->connection(), athlete_, "SIMULATION");
    }

    StationService::SessionSetup setup(std::int64_t session_id) {
        StationService::SessionSetup s;
        s.session_id = session_id;
        s.layout = est::test::square_layout();
        s.localization.timing_sigma_us = 0.02;
        s.target = &est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.3").target;
        return s;
    }

    std::int64_t shots_in(std::int64_t session_id) {
        est::data::Statement s(db_->connection(),
                               "SELECT COUNT(*) FROM shots WHERE session_id = ?");
        s.bind(1, session_id);
        s.step();
        return s.column_int64(0);
    }

    std::int64_t rows(std::string_view table) {
        return est::test::count_rows(db_->connection(), table);
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t athlete_ = 0;
    std::int64_t sim_session_ = 0;
};

}  // namespace

TEST_F(DeviceTest, ShotsAreStoredAndAcknowledged) {
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen()) << target.errorString().toStdString();
    StationService station(*db_, link_options(target.port()));
    station.setSession(setup(sim_session_));
    std::vector<int> scores;
    QObject::connect(&station, &StationService::shotStored,
                     [&](const est::pipeline::IngestResult& r) {
                         scores.push_back(r.score ? r.score->decimal_tenths : -1);
                     });
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));
    ASSERT_TRUE(station.deviceId().has_value());

    target.fire({0.0, 0.0});
    target.fire({12.0, -7.0});
    target.fire({-60.0, 20.0});
    ASSERT_TRUE(wait_until([&] { return target.pendingCount() == 0; }));
    EXPECT_EQ(target.acksReceived(), 3u);
    EXPECT_EQ(shots_in(sim_session_), 3);
    ASSERT_EQ(scores.size(), 3u);
    EXPECT_EQ(scores[0], 109);  // dead centre
    const auto& spec = est::rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.3").target;
    EXPECT_EQ(scores[1], est::scoring::score_shot(spec, 12.0, -7.0).decimal_tenths);

    est::data::Statement s(db_->connection(),
                           "SELECT DISTINCT data_source FROM shots WHERE session_id = ?");
    s.bind(1, sim_session_);
    ASSERT_TRUE(s.step());
    EXPECT_EQ(s.column_text(0), "SIMULATION");
    EXPECT_FALSE(s.step());
}

TEST_F(DeviceTest, LostAcksAndReconnectCauseNoLossAndNoDuplicates) {
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen());
    StationService station(*db_, link_options(target.port()));
    station.setSession(setup(sim_session_));
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));

    // Acks get lost: the desktop stores the shots but the target keeps them.
    target.setIgnoreAcks(true);
    for (int i = 0; i < 3; ++i) {
        target.fire({static_cast<double>(i) * 5.0, 0.0});
    }
    ASSERT_TRUE(wait_until([&] { return station.storedCount() == 3; }));
    EXPECT_EQ(target.pendingCount(), 3u);

    // Connection breaks; two more shots are fired while nobody is listening.
    target.dropClient();
    target.fire({0.0, 20.0});
    target.fire({0.0, -20.0});
    target.setIgnoreAcks(false);

    // The link reconnects by itself; the target resends all five.
    ASSERT_TRUE(wait_until([&] { return target.pendingCount() == 0; }));
    EXPECT_GE(station.link().connectionCount(), 2u);
    EXPECT_EQ(station.storedCount(), 5u);
    EXPECT_EQ(station.duplicateCount(), 3u);
    EXPECT_EQ(shots_in(sim_session_), 5);
    EXPECT_EQ(rows("raw_shot_events"), 5);

    // Shot numbers are 1..5 with no gaps or repeats.
    est::data::Statement s(db_->connection(),
                           "SELECT shot_number FROM shots WHERE session_id = ? ORDER BY id");
    s.bind(1, sim_session_);
    std::vector<std::int64_t> numbers;
    while (s.step()) {
        numbers.push_back(s.column_int64(0));
    }
    EXPECT_EQ(numbers, (std::vector<std::int64_t>{1, 2, 3, 4, 5}));
}

TEST_F(DeviceTest, SilentTargetIsDisconnectedAndReconnected) {
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen());
    StationService station(*db_, link_options(target.port()));
    std::vector<QString> problems;
    QObject::connect(&station, &StationService::problem,
                     [&](const QString& p) { problems.push_back(p); });
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));

    // Heartbeats keep a healthy link up well past the silence timeout (400 ms).
    pump(1500);
    EXPECT_EQ(station.link().state(), TargetLink::State::Online);
    EXPECT_EQ(station.link().connectionCount(), 1u);

    target.setHeartbeatsEnabled(false);  // socket stays open, but the target goes quiet
    ASSERT_TRUE(wait_until(
        [&] { return station.link().state() == TargetLink::State::WaitingToReconnect; }, 2000));
    bool reported = false;
    for (const auto& p : problems) {
        reported = reported || p.contains(QStringLiteral("no data from target"));
    }
    EXPECT_TRUE(reported);

    target.setHeartbeatsEnabled(true);
    ASSERT_TRUE(wait_until([&] {
        return station.link().state() == TargetLink::State::Online &&
               station.link().connectionCount() >= 2;
    }));
}

TEST_F(DeviceTest, GarbageOnTheWireIsSkippedAndCounted) {
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen());
    StationService station(*db_, link_options(target.port()));
    station.setSession(setup(sim_session_));
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));

    QByteArray junk(300, '\0');
    for (int i = 0; i < junk.size(); ++i) {
        junk[i] = static_cast<char>((i * 37 + 11) & 0xff);
    }
    junk[100] = 'E';  // a fake magic that must not produce a frame
    junk[101] = 'S';
    target.sendRaw(junk);
    target.fire({3.0, 4.0});
    ASSERT_TRUE(wait_until([&] { return target.pendingCount() == 0; }));
    EXPECT_EQ(shots_in(sim_session_), 1);
    EXPECT_GT(station.link().decoderStats().bytes_skipped, 0u);
    EXPECT_EQ(station.link().state(), TargetLink::State::Online);
}

TEST_F(DeviceTest, SimulatorIsRefusedInRealHardwareSessionAndKeepsItsShots) {
    const auto real_session =
        est::test::insert_session(db_->connection(), athlete_, "REAL_HARDWARE");
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen());
    StationService station(*db_, link_options(target.port()));
    station.setSession(setup(real_session));
    std::vector<QString> reasons;
    QObject::connect(&station, &StationService::shotRejected,
                     [&](std::uint32_t, const QString& r) { reasons.push_back(r); });
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));

    target.fire({0.0, 0.0});
    ASSERT_TRUE(wait_until([&] { return !reasons.empty(); }));
    pump(200);
    EXPECT_EQ(target.pendingCount(), 1u);  // never acknowledged
    EXPECT_EQ(target.acksReceived(), 0u);
    EXPECT_EQ(rows("shots"), 0);
    EXPECT_EQ(rows("raw_shot_events"), 0);
    EXPECT_TRUE(reasons.front().contains(QStringLiteral("does not match")));
}

TEST_F(DeviceTest, NoSessionMeansNoAckThenResendOnSessionStart) {
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen());
    StationService station(*db_, link_options(target.port()));
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));

    target.fire({1.0, 1.0});
    ASSERT_TRUE(wait_until([&] { return station.rejectedCount() == 1; }));
    EXPECT_EQ(target.pendingCount(), 1u);

    const auto connections = station.link().connectionCount();
    station.setSession(setup(sim_session_));  // asks the target to resend held shots
    ASSERT_TRUE(wait_until([&] { return target.pendingCount() == 0; }));
    EXPECT_EQ(station.link().connectionCount(), connections);  // no reconnect was needed
    EXPECT_EQ(shots_in(sim_session_), 1);
}

TEST_F(DeviceTest, ResetSequenceCounterIsAConflictNotADuplicate) {
    StationService::SessionSetup s = setup(sim_session_);
    {
        SimulatedTarget first(sim_options(1));
        ASSERT_TRUE(first.listen());
        StationService station(*db_, link_options(first.port()));
        station.setSession(s);
        station.start();
        ASSERT_TRUE(
            wait_until([&] { return station.link().state() == TargetLink::State::Online; }));
        first.fire({0.0, 0.0});
        ASSERT_TRUE(wait_until([&] { return first.pendingCount() == 0; }));
    }
    // Same device id, counter restarted at 1, different shot.
    SimulatedTarget second(sim_options(1));
    ASSERT_TRUE(second.listen());
    StationService station(*db_, link_options(second.port()));
    station.setSession(s);
    std::vector<QString> reasons;
    QObject::connect(&station, &StationService::shotRejected,
                     [&](std::uint32_t, const QString& r) { reasons.push_back(r); });
    station.start();
    ASSERT_TRUE(wait_until([&] { return station.link().state() == TargetLink::State::Online; }));
    second.fire({40.0, 40.0});
    ASSERT_TRUE(wait_until([&] { return !reasons.empty(); }));
    EXPECT_TRUE(reasons.front().contains(QStringLiteral("already used")));
    EXPECT_EQ(second.pendingCount(), 1u);
    EXPECT_EQ(shots_in(sim_session_), 1);
}

TEST_F(DeviceTest, UnreachableTargetBacksOffUpToTheLimit) {
    quint16 port = 0;
    {
        SimulatedTarget probe(sim_options());
        ASSERT_TRUE(probe.listen());
        port = probe.port();
    }  // port is now closed
    TargetLink link(link_options(port));
    int attempts = 0;
    QObject::connect(&link, &TargetLink::stateChanged, [&](TargetLink::State st) {
        if (st == TargetLink::State::Connecting) {
            ++attempts;
        }
    });
    link.start();
    ASSERT_TRUE(wait_until([&] { return attempts >= 5; }, 5000));
    EXPECT_EQ(link.currentBackoffMs(), 200);  // capped at max_backoff_ms
    link.stop();
    EXPECT_EQ(link.state(), TargetLink::State::Stopped);
    const int after_stop = attempts;
    pump(400);
    EXPECT_EQ(attempts, after_stop);  // stop() really stops reconnecting
}

TEST(Discovery, BeaconsAreFoundUpdatedAndExpire) {
    est::device::DiscoveryListener listener(/*expiry_ms=*/400);
    ASSERT_TRUE(listener.start(0)) << listener.errorString().toStdString();
    std::vector<est::device::DiscoveredTarget> found;
    std::vector<QString> lost;
    QObject::connect(&listener, &est::device::DiscoveryListener::targetFound,
                     [&](const est::device::DiscoveredTarget& t) { found.push_back(t); });
    QObject::connect(&listener, &est::device::DiscoveryListener::targetLost,
                     [&](const QString& id) { lost.push_back(id); });

    auto options = sim_options();
    options.device_id = QStringLiteral("SIM-DISC");
    options.beacon_port = listener.port();
    options.beacon_address = QStringLiteral("127.0.0.1");
    options.beacon_interval_ms = 100;
    SimulatedTarget target(options);
    ASSERT_TRUE(target.listen());

    ASSERT_TRUE(wait_until([&] { return !found.empty(); }));
    EXPECT_EQ(found.front().beacon.device_id, "SIM-DISC");
    EXPECT_EQ(found.front().beacon.kind, est::proto::DeviceKind::Simulator);
    EXPECT_EQ(found.front().beacon.tcp_port, target.port());
    EXPECT_EQ(found.front().address, QHostAddress(QHostAddress::LocalHost));

    pump(500);  // repeated beacons keep it alive and do not re-announce it
    EXPECT_EQ(found.size(), 1u);
    EXPECT_TRUE(lost.empty());
    EXPECT_EQ(listener.targets().size(), 1u);

    // A discovered target can be connected to directly.
    TargetLink link(link_options(found.front().beacon.tcp_port));
    link.start();
    ASSERT_TRUE(wait_until([&] { return link.state() == TargetLink::State::Online; }));
    link.stop();

    target.setBeaconsEnabled(false);
    ASSERT_TRUE(wait_until([&] { return !lost.empty(); }, 2000));
    EXPECT_EQ(lost.front(), QStringLiteral("SIM-DISC"));
    EXPECT_TRUE(listener.targets().empty());
}

TEST(Discovery, JunkDatagramsAreCountedAndIgnored) {
    est::device::DiscoveryListener listener;
    ASSERT_TRUE(listener.start(0));
    QUdpSocket sender;
    sender.setProxy(QNetworkProxy::NoProxy);
    // Not a frame; a valid frame of the wrong type; a beacon frame with trailing junk.
    sender.writeDatagram(QByteArray("hello there"), QHostAddress::LocalHost, listener.port());
    const auto hb = est::proto::encode_frame({est::proto::kProtocolVersion,
                                              est::proto::MessageType::Heartbeat, 0,
                                              est::proto::encode(est::proto::Heartbeat{})});
    sender.writeDatagram(reinterpret_cast<const char*>(hb.data()),
                         static_cast<qint64>(hb.size()), QHostAddress::LocalHost,
                         listener.port());
    auto beacon = est::proto::encode_frame(
        {est::proto::kProtocolVersion, est::proto::MessageType::Beacon, 0,
         est::proto::encode(est::proto::Beacon{est::proto::DeviceKind::HardwareTarget, "T", "1",
                                               5555})});
    beacon.push_back(0xAA);
    sender.writeDatagram(reinterpret_cast<const char*>(beacon.data()),
                         static_cast<qint64>(beacon.size()), QHostAddress::LocalHost,
                         listener.port());
    ASSERT_TRUE(wait_until([&] { return listener.invalidDatagrams() == 3; }));
    EXPECT_TRUE(listener.targets().empty());
}

TEST(Proxy, DeviceSocketsNeverUseASystemProxy) {
    // A configured application/system proxy must not capture range-network traffic.
    // Qt never proxies loopback, so use a real interface address.
    QHostAddress lan;
    for (const QHostAddress& a : QNetworkInterface::allAddresses()) {
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) {
            lan = a;
            break;
        }
    }
    ASSERT_FALSE(lan.isNull()) << "test needs a non-loopback IPv4 interface";
    QNetworkProxy::setApplicationProxy(
        QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"), 9));
    SimulatedTarget target(sim_options());
    ASSERT_TRUE(target.listen(0, lan.toString()));
    auto options = link_options(target.port());
    options.host = lan.toString();
    TargetLink link(options);
    link.start();
    const bool online =
        wait_until([&] { return link.state() == TargetLink::State::Online; }, 3000);
    link.stop();
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    EXPECT_TRUE(online);
}

int main(int argc, char** argv) {
    // QGuiApplication (offscreen): the station tests also export PDF reports, which need
    // fonts. The device code itself uses Qt Core and Network only.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
