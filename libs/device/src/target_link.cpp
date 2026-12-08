#include "est/device/target_link.hpp"

#include <QNetworkProxy>

#include <algorithm>
#include <span>

namespace est::device {

TargetLink::TargetLink(LinkOptions options, QObject* parent)
    : QObject(parent), options_(std::move(options)), backoff_ms_(options_.min_backoff_ms) {
    // Targets are on the local range network: never route through a system proxy.
    socket_.setProxy(QNetworkProxy::NoProxy);
    silence_timer_.setSingleShot(true);
    connect_timer_.setSingleShot(true);
    reconnect_timer_.setSingleShot(true);
    connect(&socket_, &QTcpSocket::connected, this, &TargetLink::onConnected);
    connect(&socket_, &QTcpSocket::readyRead, this, &TargetLink::onReadyRead);
    connect(&socket_, &QTcpSocket::disconnected, this, &TargetLink::onDisconnected);
    connect(&socket_, &QTcpSocket::errorOccurred, this, &TargetLink::onSocketError);
    connect(&silence_timer_, &QTimer::timeout, this, [this] {
        dropConnection(QStringLiteral("no data from target for %1 ms")
                           .arg(options_.silence_timeout_ms));
    });
    connect(&connect_timer_, &QTimer::timeout, this, [this] {
        dropConnection(QStringLiteral("connection attempt timed out after %1 ms")
                           .arg(options_.connect_timeout_ms));
    });
    connect(&reconnect_timer_, &QTimer::timeout, this, &TargetLink::connectNow);
}

TargetLink::~TargetLink() {
    state_ = State::Stopped;  // no signals or reconnects while tearing down
    socket_.disconnect(this);
    socket_.abort();
}

proto::DecoderStats TargetLink::decoderStats() const noexcept {
    proto::DecoderStats total = past_stats_;
    const auto& now = decoder_.stats();
    total.frames += now.frames;
    total.crc_errors += now.crc_errors;
    total.bad_headers += now.bad_headers;
    total.bytes_skipped += now.bytes_skipped;
    return total;
}

void TargetLink::setState(State state) {
    if (state_ != state) {
        state_ = state;
        emit stateChanged(state);
    }
}

void TargetLink::start() {
    if (state_ != State::Stopped) {
        return;
    }
    backoff_ms_ = options_.min_backoff_ms;
    connectNow();
}

void TargetLink::stop() {
    setState(State::Stopped);
    silence_timer_.stop();
    connect_timer_.stop();
    reconnect_timer_.stop();
    dropping_ = true;
    socket_.abort();
    dropping_ = false;
    hello_.reset();
}

void TargetLink::connectNow() {
    past_stats_ = decoderStats();
    decoder_ = proto::FrameDecoder{};
    hello_.reset();
    setState(State::Connecting);
    connect_timer_.start(options_.connect_timeout_ms);
    socket_.connectToHost(options_.host, options_.port);
}

void TargetLink::onConnected() {
    connect_timer_.stop();
    ++connections_;
    setState(State::AwaitingHello);
    silence_timer_.start(options_.silence_timeout_ms);  // the Hello must come in time too
}

void TargetLink::onReadyRead() {
    const QByteArray bytes = socket_.readAll();
    decoder_.feed(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.constData()),
        static_cast<std::size_t>(bytes.size())));
    while (state_ == State::AwaitingHello || state_ == State::Online) {
        auto frame = decoder_.next();
        if (!frame) {
            break;
        }
        handleFrame(*frame);
    }
}

void TargetLink::handleFrame(const proto::Frame& frame) {
    silence_timer_.start(options_.silence_timeout_ms);
    try {
        switch (frame.type) {
        case proto::MessageType::Hello: {
            auto hello = proto::decode_hello(frame.payload);
            if (hello_ && (hello_->device_id != hello.device_id || hello_->kind != hello.kind)) {
                dropConnection(QStringLiteral("target changed identity during a connection"));
                return;
            }
            hello_ = std::move(hello);
            backoff_ms_ = options_.min_backoff_ms;  // a healthy connection resets the backoff
            setState(State::Online);
            emit helloReceived(*hello_);
            return;
        }
        case proto::MessageType::Heartbeat:
            if (!hello_) {
                dropConnection(QStringLiteral("heartbeat before Hello"));
                return;
            }
            emit heartbeatReceived(proto::decode_heartbeat(frame.payload));
            return;
        case proto::MessageType::ShotEvent: {
            if (!hello_) {
                dropConnection(QStringLiteral("shot event before Hello"));
                return;
            }
            const auto event = proto::decode_shot_event(frame.payload);
            emit shotReceived(frame.sequence, event, frame.payload);
            return;
        }
        case proto::MessageType::Ack:
        case proto::MessageType::Command:
        case proto::MessageType::Beacon:
            emit problem(QStringLiteral("unexpected message type 0x%1 from target; ignored")
                             .arg(static_cast<int>(frame.type), 2, 16, QLatin1Char('0')));
            return;
        }
        emit problem(QStringLiteral("unknown message type 0x%1 from target; ignored")
                         .arg(static_cast<int>(frame.type), 2, 16, QLatin1Char('0')));
    } catch (const proto::DecodeError& e) {
        ++payload_errors_;
        emit problem(QStringLiteral("undecodable payload (sequence %1): %2")
                         .arg(frame.sequence)
                         .arg(QString::fromStdString(e.what())));
        if (frame.type == proto::MessageType::Hello) {
            dropConnection(QStringLiteral("invalid Hello"));
        }
    }
}

void TargetLink::onDisconnected() {
    if (dropping_ || state_ == State::Stopped) {
        return;
    }
    emit problem(QStringLiteral("target closed the connection"));
    scheduleReconnect();
}

void TargetLink::onSocketError() {
    if (dropping_ || state_ == State::Stopped) {
        return;
    }
    const auto error = socket_.error();
    if (error == QAbstractSocket::RemoteHostClosedError &&
        socket_.state() != QAbstractSocket::UnconnectedState) {
        return;  // onDisconnected follows
    }
    emit problem(QStringLiteral("socket error: %1").arg(socket_.errorString()));
    scheduleReconnect();
}

void TargetLink::dropConnection(const QString& reason) {
    if (state_ == State::Stopped) {
        return;
    }
    emit problem(reason);
    scheduleReconnect();
}

void TargetLink::scheduleReconnect() {
    if (state_ == State::Stopped || state_ == State::WaitingToReconnect) {
        return;
    }
    silence_timer_.stop();
    connect_timer_.stop();
    dropping_ = true;
    socket_.abort();
    dropping_ = false;
    hello_.reset();
    setState(State::WaitingToReconnect);
    reconnect_timer_.start(backoff_ms_);
    backoff_ms_ = std::min(options_.max_backoff_ms, backoff_ms_ * 2);
}

bool TargetLink::sendCommand(proto::CommandCode code) {
    if (state_ != State::Online) {
        return false;
    }
    const auto bytes = proto::encode_frame({proto::kProtocolVersion, proto::MessageType::Command,
                                            0, proto::encode(proto::Command{code})});
    return socket_.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<qint64>(bytes.size())) == static_cast<qint64>(bytes.size());
}

bool TargetLink::sendAck(std::uint32_t sequence) {
    if (state_ != State::Online) {
        return false;
    }
    const auto bytes = proto::encode_frame(
        {proto::kProtocolVersion, proto::MessageType::Ack, 0, proto::encode(proto::Ack{sequence})});
    const auto written = socket_.write(reinterpret_cast<const char*>(bytes.data()),
                                       static_cast<qint64>(bytes.size()));
    return written == static_cast<qint64>(bytes.size());
}

}  // namespace est::device
