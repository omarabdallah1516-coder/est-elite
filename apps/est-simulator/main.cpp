// est-simulator: a simulated acoustic target that speaks protocol v1 over TCP.
// Everything it produces is SIMULATION data; the desktop stores it as such and refuses it
// in real-hardware sessions.

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>

#include <random>

#include "est/device/simulated_target.hpp"

namespace {

QTextStream& out() {
    static QTextStream stream(stdout);
    return stream;
}

}  // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("est-simulator"));
    QCoreApplication::setApplicationVersion(QStringLiteral(EST_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Simulated EST target (SIMULATION data only, never real results)."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption port_opt(QStringLiteral("port"), QStringLiteral("TCP port."),
                                      QStringLiteral("port"), QStringLiteral("5555"));
    const QCommandLineOption id_opt(QStringLiteral("device-id"), QStringLiteral("Device id."),
                                    QStringLiteral("id"), QStringLiteral("SIM-0001"));
    const QCommandLineOption shots_opt(QStringLiteral("shots"),
                                       QStringLiteral("Shots to fire (0 = none, just serve)."),
                                       QStringLiteral("n"), QStringLiteral("10"));
    const QCommandLineOption interval_opt(QStringLiteral("interval-ms"),
                                          QStringLiteral("Time between shots."),
                                          QStringLiteral("ms"), QStringLiteral("2000"));
    const QCommandLineOption spread_opt(QStringLiteral("spread-mm"),
                                        QStringLiteral("Group size, 1 sigma per axis."),
                                        QStringLiteral("mm"), QStringLiteral("12"));
    const QCommandLineOption half_opt(QStringLiteral("sensor-half-mm"),
                                      QStringLiteral("Sensors on a square of this half-size."),
                                      QStringLiteral("mm"), QStringLiteral("100"));
    const QCommandLineOption noise_opt(QStringLiteral("noise-us"),
                                       QStringLiteral("Timing noise per channel, 1 sigma."),
                                       QStringLiteral("us"), QStringLiteral("0.5"));
    const QCommandLineOption temp_opt(QStringLiteral("temperature"),
                                      QStringLiteral("Air temperature in degrees C."),
                                      QStringLiteral("c"), QStringLiteral("20"));
    const QCommandLineOption seed_opt(QStringLiteral("seed"), QStringLiteral("Random seed."),
                                      QStringLiteral("n"), QStringLiteral("1"));
    const QCommandLineOption first_seq_opt(
        QStringLiteral("first-sequence"),
        QStringLiteral("Sequence number of the first shot (persist it between runs)."),
        QStringLiteral("n"), QStringLiteral("1"));
    const QCommandLineOption beacon_opt(
        QStringLiteral("beacon-port"),
        QStringLiteral("UDP discovery port for broadcast beacons (0 = off)."),
        QStringLiteral("port"), QStringLiteral("5556"));
    const QCommandLineOption stay_opt(QStringLiteral("stay"),
                                      QStringLiteral("Keep running after all shots are acked."));
    parser.addOptions({port_opt, id_opt, shots_opt, interval_opt, spread_opt, half_opt, noise_opt,
                       temp_opt, seed_opt, first_seq_opt, beacon_opt, stay_opt});
    parser.process(app);

    bool ok = true;
    auto number = [&](const QCommandLineOption& opt) {
        bool good = false;
        const double v = parser.value(opt).toDouble(&good);
        if (!good) {
            out() << "invalid value for --" << opt.names().first() << '\n';
            ok = false;
        }
        return v;
    };
    const auto port = static_cast<quint16>(number(port_opt));
    const int shots = static_cast<int>(number(shots_opt));
    const int interval_ms = static_cast<int>(number(interval_opt));
    const double spread = number(spread_opt);
    const double half = number(half_opt);
    const double noise = number(noise_opt);
    const double temperature = number(temp_opt);
    const auto seed = static_cast<std::uint64_t>(number(seed_opt));
    const auto first_seq = static_cast<std::uint32_t>(number(first_seq_opt));
    const auto beacon_port = static_cast<quint16>(number(beacon_opt));
    if (!ok || shots < 0 || interval_ms <= 0 || spread < 0 || half <= 0 || noise < 0) {
        out() << "invalid arguments; see --help\n";
        return 2;
    }

    est::device::SimulatedTargetOptions options;
    options.device_id = parser.value(id_opt);
    options.model.true_layout = {{{-half, half}, {half, half}, {half, -half}, {-half, -half}},
                                 {0.0, 0.0, 0.0, 0.0}};
    options.model.temperature_c = temperature;
    options.model.timing_sigma_us = noise;
    options.model.seed = seed;
    options.first_sequence = first_seq;
    options.beacon_port = beacon_port;

    est::device::SimulatedTarget target(options);
    if (!target.listen(port, QStringLiteral("0.0.0.0"))) {
        out() << "cannot listen on port " << port << ": " << target.errorString() << '\n';
        return 1;
    }
    out() << "[SIMULATION] target " << options.device_id << " listening on port "
          << target.port() << '\n';
    out().flush();

    QObject::connect(&target, &est::device::SimulatedTarget::clientConnected, [] {
        out() << "[SIMULATION] desktop connected\n";
        out().flush();
    });
    QObject::connect(&target, &est::device::SimulatedTarget::clientDisconnected, [] {
        out() << "[SIMULATION] desktop disconnected\n";
        out().flush();
    });

    std::mt19937_64 rng(seed ^ 0x5eedULL);
    std::normal_distribution<double> group(0.0, spread);
    int fired = 0;
    QTimer fire_timer;
    auto finish_if_done = [&] {
        if (fired >= shots && target.pendingCount() == 0 && !parser.isSet(stay_opt)) {
            out() << "[SIMULATION] all " << shots << " shots acknowledged; exiting\n";
            out().flush();
            QCoreApplication::quit();
        }
    };
    QObject::connect(&target, &est::device::SimulatedTarget::ackReceived,
                     [&](std::uint32_t seq) {
                         out() << "[SIMULATION] ack " << seq << '\n';
                         out().flush();
                         finish_if_done();
                     });
    QObject::connect(&fire_timer, &QTimer::timeout, [&] {
        if (fired >= shots) {
            fire_timer.stop();
            finish_if_done();
            return;
        }
        if (!target.hasClient()) {
            return;  // wait for a desktop before firing
        }
        const est::locate::Point2 p{group(rng), group(rng)};
        const auto seq = target.fire(p);
        ++fired;
        out() << "[SIMULATION] shot " << fired << "/" << shots << " seq " << seq << " at ("
              << QString::number(p.x_mm, 'f', 2) << ", " << QString::number(p.y_mm, 'f', 2)
              << ") mm\n";
        out().flush();
    });
    fire_timer.start(interval_ms);
    return QCoreApplication::exec();
}
