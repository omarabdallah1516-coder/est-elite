#pragma once

#include <QObject>
#include <QString>
#include <QTcpSocket>
#include <QTimer>

#include <cstdint>
#include <optional>
#include <vector>

#include "est/proto/frame.hpp"
#include "est/proto/messages.hpp"

namespace est::device {

struct LinkOptions {
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 5555;
    /// Disconnect when no valid frame arrives for this long (about three heartbeats).
    int silence_timeout_ms = 3500;
    /// Give up a connection attempt after this long.
    int connect_timeout_ms = 3000;
    /// Reconnect delay starts here and doubles after each failure, up to the maximum.
    int min_backoff_ms = 250;
    int max_backoff_ms = 5000;
};

/// The desktop's connection to one target (hardware or simulator) over TCP.
///
/// Keeps reconnecting until stop() is called. A connection is Online once the target's
/// Hello has been decoded; shot events before that are a protocol error and close the
/// connection. Frames with a bad CRC are dropped by the decoder and counted; a payload
/// that does not decode is reported and not acknowledged.
class TargetLink : public QObject {
    Q_OBJECT
public:
    enum class State { Stopped, Connecting, AwaitingHello, Online, WaitingToReconnect };
    Q_ENUM(State)

    explicit TargetLink(LinkOptions options, QObject* parent = nullptr);
    ~TargetLink() override;

    void start();
    void stop();

    /// Acknowledges a stored shot. Returns false if not connected (the target will
    /// resend the shot after reconnecting, and it will then be classified a duplicate).
    bool sendAck(std::uint32_t sequence);
    /// Sends a command; returns false if not connected.
    bool sendCommand(proto::CommandCode code);

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] const std::optional<proto::Hello>& hello() const noexcept { return hello_; }
    /// Totals over all connections so far.
    [[nodiscard]] proto::DecoderStats decoderStats() const noexcept;
    [[nodiscard]] std::uint64_t connectionCount() const noexcept { return connections_; }
    [[nodiscard]] std::uint64_t payloadErrors() const noexcept { return payload_errors_; }
    [[nodiscard]] int currentBackoffMs() const noexcept { return backoff_ms_; }

signals:
    void stateChanged(est::device::TargetLink::State state);
    void helloReceived(const est::proto::Hello& hello);
    void heartbeatReceived(const est::proto::Heartbeat& heartbeat);
    void shotReceived(std::uint32_t sequence, const est::proto::ShotEvent& event,
                      const std::vector<std::uint8_t>& payload);
    /// Human-readable problem for the log (decode errors, timeouts, socket errors).
    void problem(const QString& message);

private:
    void setState(State state);
    void connectNow();
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onSocketError();
    void dropConnection(const QString& reason);
    void scheduleReconnect();
    void handleFrame(const proto::Frame& frame);

    LinkOptions options_;
    QTcpSocket socket_;
    QTimer silence_timer_;
    QTimer connect_timer_;
    QTimer reconnect_timer_;
    proto::FrameDecoder decoder_;
    proto::DecoderStats past_stats_;  ///< from connections before the current one
    std::optional<proto::Hello> hello_;
    State state_ = State::Stopped;
    int backoff_ms_ = 0;
    std::uint64_t connections_ = 0;
    std::uint64_t payload_errors_ = 0;
    bool dropping_ = false;
};

}  // namespace est::device
