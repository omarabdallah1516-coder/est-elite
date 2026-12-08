#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <map>
#include <vector>

#include "est/proto/frame.hpp"
#include "est/proto/messages.hpp"
#include "est/sim/acoustic_model.hpp"

namespace est::device {

struct SimulatedTargetOptions {
    QString device_id = QStringLiteral("SIM-0001");
    QString firmware_version = QStringLiteral("est-sim-1");
    sim::AcousticModelConfig model;
    std::uint32_t clock_hz = 80'000'000;
    int heartbeat_interval_ms = 1000;
    /// Sequence number of the first shot. A real target persists its counter across
    /// resets; reusing numbers is detected by the desktop as a conflict.
    std::uint32_t first_sequence = 1;
    /// UDP discovery beacons: sent to beacon_address:beacon_port every
    /// beacon_interval_ms once listening. Port 0 disables them.
    quint16 beacon_port = 0;
    QString beacon_address = QStringLiteral("255.255.255.255");
    int beacon_interval_ms = 2000;
};

/// A software stand-in for a target, speaking protocol v1 as a TCP server.
///
/// It identifies itself as DeviceKind::Simulator, so everything it produces is stored as
/// SIMULATION data. Like the firmware, it keeps every shot until it is acknowledged and
/// resends unacknowledged shots after each new connection. Fault-injection hooks exist
/// for tests: drop the client, stop heartbeats, ignore acks, send raw bytes.
class SimulatedTarget : public QObject {
    Q_OBJECT
public:
    explicit SimulatedTarget(SimulatedTargetOptions options, QObject* parent = nullptr);
    ~SimulatedTarget() override;

    /// Listens on 127.0.0.1 (or `address`) and `port` (0 picks a free port).
    bool listen(quint16 port = 0, const QString& address = QStringLiteral("127.0.0.1"));
    [[nodiscard]] quint16 port() const { return server_.serverPort(); }
    [[nodiscard]] QString errorString() const { return server_.errorString(); }

    /// Simulates an impact; returns its sequence number. Sent now if a client is
    /// connected, otherwise on the next connection.
    std::uint32_t fire(locate::Point2 impact_mm);

    [[nodiscard]] bool hasClient() const;
    [[nodiscard]] std::size_t pendingCount() const noexcept { return pending_.size(); }
    [[nodiscard]] std::uint64_t acksReceived() const noexcept { return acks_; }
    [[nodiscard]] std::uint64_t shotsSent() const noexcept { return shots_sent_; }

    // Fault injection (tests and demonstrations).
    void dropClient();
    void setHeartbeatsEnabled(bool enabled);
    void setIgnoreAcks(bool ignore) { ignore_acks_ = ignore; }
    void setBeaconsEnabled(bool enabled);
    void sendRaw(const QByteArray& bytes);

signals:
    void clientConnected();
    void clientDisconnected();
    void ackReceived(std::uint32_t sequence);

private:
    void onNewConnection();
    void onClientReadyRead();
    void sendFrame(proto::MessageType type, std::uint32_t sequence,
                   const std::vector<std::uint8_t>& payload);
    void sendHeartbeat();
    void sendBeacon();
    [[nodiscard]] proto::ShotEvent makeEvent(locate::Point2 impact_mm);

    SimulatedTargetOptions options_;
    sim::AcousticTargetModel model_;
    QTcpServer server_;
    QPointer<QTcpSocket> client_;
    QTimer heartbeat_timer_;
    QTimer beacon_timer_;
    QUdpSocket beacon_socket_;
    proto::FrameDecoder decoder_;
    std::map<std::uint32_t, std::vector<std::uint8_t>> pending_;  ///< seq -> ShotEvent payload
    std::uint32_t next_sequence_;
    std::uint64_t ticks_ = 1'000'000;
    std::uint64_t acks_ = 0;
    std::uint64_t shots_sent_ = 0;
    std::uint32_t uptime_ms_ = 0;
    bool ignore_acks_ = false;
};

}  // namespace est::device
