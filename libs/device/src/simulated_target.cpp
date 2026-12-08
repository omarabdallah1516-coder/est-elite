#include "est/device/simulated_target.hpp"

#include <QHostAddress>
#include <QNetworkProxy>

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

namespace est::device {

SimulatedTarget::SimulatedTarget(SimulatedTargetOptions options, QObject* parent)
    : QObject(parent),
      options_(std::move(options)),
      model_(options_.model),
      next_sequence_(options_.first_sequence) {
    server_.setProxy(QNetworkProxy::NoProxy);
    beacon_socket_.setProxy(QNetworkProxy::NoProxy);
    connect(&server_, &QTcpServer::newConnection, this, &SimulatedTarget::onNewConnection);
    connect(&heartbeat_timer_, &QTimer::timeout, this, &SimulatedTarget::sendHeartbeat);
    connect(&beacon_timer_, &QTimer::timeout, this, &SimulatedTarget::sendBeacon);
    heartbeat_timer_.start(options_.heartbeat_interval_ms);
}

SimulatedTarget::~SimulatedTarget() {
    if (client_) {
        client_->disconnect(this);
        client_->abort();
    }
}

bool SimulatedTarget::listen(quint16 port, const QString& address) {
    if (!server_.listen(QHostAddress(address), port)) {
        return false;
    }
    setBeaconsEnabled(options_.beacon_port != 0);
    return true;
}

void SimulatedTarget::setBeaconsEnabled(bool enabled) {
    if (enabled && options_.beacon_port != 0 && server_.isListening()) {
        sendBeacon();
        beacon_timer_.start(options_.beacon_interval_ms);
    } else {
        beacon_timer_.stop();
    }
}

void SimulatedTarget::sendBeacon() {
    proto::Beacon beacon;
    beacon.kind = proto::DeviceKind::Simulator;
    beacon.device_id = options_.device_id.toStdString();
    beacon.firmware_version = options_.firmware_version.toStdString();
    beacon.tcp_port = server_.serverPort();
    const auto bytes =
        proto::encode_frame({proto::kProtocolVersion, proto::MessageType::Beacon, 0,
                             proto::encode(beacon)});
    beacon_socket_.writeDatagram(reinterpret_cast<const char*>(bytes.data()),
                                 static_cast<qint64>(bytes.size()),
                                 QHostAddress(options_.beacon_address), options_.beacon_port);
}

bool SimulatedTarget::hasClient() const {
    return client_ && client_->state() == QAbstractSocket::ConnectedState;
}

void SimulatedTarget::onNewConnection() {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
        if (client_) {  // one desktop at a time: the newest connection wins
            client_->disconnect(this);
            client_->abort();
            client_->deleteLater();
        }
        client_ = socket;
        decoder_ = proto::FrameDecoder{};
        connect(socket, &QTcpSocket::readyRead, this, &SimulatedTarget::onClientReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            if (client_ == socket) {
                client_ = nullptr;
                emit clientDisconnected();
            }
            socket->deleteLater();
        });

        proto::Hello hello;
        hello.kind = proto::DeviceKind::Simulator;
        hello.device_id = options_.device_id.toStdString();
        hello.firmware_version = options_.firmware_version.toStdString();
        hello.channel_count =
            static_cast<std::uint8_t>(options_.model.true_layout.positions.size());
        hello.clock_hz = options_.clock_hz;
        sendFrame(proto::MessageType::Hello, 0, proto::encode(hello));
        for (const auto& [sequence, payload] : pending_) {  // resend in sequence order
            sendFrame(proto::MessageType::ShotEvent, sequence, payload);
            ++shots_sent_;
        }
        emit clientConnected();
    }
}

void SimulatedTarget::onClientReadyRead() {
    if (!client_) {
        return;
    }
    const QByteArray bytes = client_->readAll();
    decoder_.feed(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.constData()),
        static_cast<std::size_t>(bytes.size())));
    while (auto frame = decoder_.next()) {
        if (frame->type == proto::MessageType::Command) {
            try {
                if (proto::decode_command(frame->payload).code ==
                    proto::CommandCode::ResendUnacked) {
                    for (const auto& [sequence, payload] : pending_) {
                        sendFrame(proto::MessageType::ShotEvent, sequence, payload);
                        ++shots_sent_;
                    }
                }
            } catch (const proto::DecodeError&) {
                // unknown command: ignored, as the firmware will do
            }
            continue;
        }
        if (frame->type != proto::MessageType::Ack || ignore_acks_) {
            continue;
        }
        try {
            const auto ack = proto::decode_ack(frame->payload);
            if (pending_.erase(ack.acked_sequence) > 0) {
                ++acks_;
            }
            emit ackReceived(ack.acked_sequence);
        } catch (const proto::DecodeError&) {
            // a malformed ack acknowledges nothing; the shot stays pending
        }
    }
}

void SimulatedTarget::sendFrame(proto::MessageType type, std::uint32_t sequence,
                                const std::vector<std::uint8_t>& payload) {
    if (!hasClient()) {
        return;
    }
    const auto bytes = proto::encode_frame({proto::kProtocolVersion, type, sequence, payload});
    client_->write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<qint64>(bytes.size()));
}

void SimulatedTarget::sendHeartbeat() {
    uptime_ms_ += static_cast<std::uint32_t>(options_.heartbeat_interval_ms);
    proto::Heartbeat hb;
    hb.uptime_ms = uptime_ms_;
    hb.temperature_centi_c =
        static_cast<std::int16_t>(std::lround(options_.model.temperature_c * 100.0));
    hb.supply_mv = 5000;
    hb.wifi_rssi_dbm = -50;
    hb.unacked_shots = static_cast<std::uint32_t>(pending_.size());
    hb.channel_noise_floor.assign(options_.model.true_layout.positions.size(), 10);
    sendFrame(proto::MessageType::Heartbeat, 0, proto::encode(hb));
}

proto::ShotEvent SimulatedTarget::makeEvent(locate::Point2 impact_mm) {
    const auto arrivals = model_.simulate(impact_mm, 0.0);
    double first = std::numeric_limits<double>::infinity();
    for (const auto& t : arrivals.arrival_us) {
        if (t) {
            first = std::min(first, *t);
        }
    }
    proto::ShotEvent event;
    ticks_ += options_.clock_hz;  // shots one simulated second apart on the target clock
    event.trigger_ticks = ticks_;
    event.clock_hz = options_.clock_hz;
    event.temperature_centi_c =
        static_cast<std::int16_t>(std::lround(options_.model.temperature_c * 100.0));
    const double ticks_per_us = static_cast<double>(options_.clock_hz) / 1e6;
    for (const auto& t : arrivals.arrival_us) {
        proto::ShotEvent::Channel ch;
        ch.triggered = t.has_value();
        if (t) {
            ch.arrival_offset_ticks =
                static_cast<std::uint32_t>(std::lround((*t - first) * ticks_per_us));
            ch.peak = 2000;
        }
        event.channels.push_back(ch);
    }
    return event;
}

std::uint32_t SimulatedTarget::fire(locate::Point2 impact_mm) {
    const std::uint32_t sequence = next_sequence_++;
    auto payload = proto::encode(makeEvent(impact_mm));
    const auto& stored = pending_.emplace(sequence, std::move(payload)).first->second;
    if (hasClient()) {
        sendFrame(proto::MessageType::ShotEvent, sequence, stored);
        ++shots_sent_;
    }
    return sequence;
}

void SimulatedTarget::dropClient() {
    if (client_) {
        client_->abort();
    }
}

void SimulatedTarget::setHeartbeatsEnabled(bool enabled) {
    if (enabled) {
        heartbeat_timer_.start(options_.heartbeat_interval_ms);
    } else {
        heartbeat_timer_.stop();
    }
}

void SimulatedTarget::sendRaw(const QByteArray& bytes) {
    if (hasClient()) {
        client_->write(bytes);
    }
}

}  // namespace est::device
