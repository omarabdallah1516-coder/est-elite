#include "est/device/discovery.hpp"

#include <QNetworkDatagram>
#include <QNetworkProxy>

#include <algorithm>
#include <span>

#include "est/proto/frame.hpp"

namespace est::device {

DiscoveryListener::DiscoveryListener(int expiry_ms, QObject* parent)
    : QObject(parent), expiry_ms_(expiry_ms) {
    socket_.setProxy(QNetworkProxy::NoProxy);
    connect(&socket_, &QUdpSocket::readyRead, this, &DiscoveryListener::onReadyRead);
    connect(&expiry_timer_, &QTimer::timeout, this, &DiscoveryListener::expire);
}

bool DiscoveryListener::start(quint16 port) {
    if (!socket_.bind(QHostAddress::AnyIPv4, port,
                      QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        return false;
    }
    expiry_timer_.start(std::max(50, expiry_ms_ / 4));
    return true;
}

void DiscoveryListener::stop() {
    expiry_timer_.stop();
    socket_.close();
}

std::vector<DiscoveredTarget> DiscoveryListener::targets() const {
    std::vector<DiscoveredTarget> out;
    for (const auto& entry : entries_) {
        out.push_back(entry.target);
    }
    return out;
}

void DiscoveryListener::onReadyRead() {
    while (socket_.hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket_.receiveDatagram();
        const QByteArray data = datagram.data();
        // Exactly one complete, CRC-valid Beacon frame per datagram.
        proto::FrameDecoder decoder;
        decoder.feed(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(data.constData()),
            static_cast<std::size_t>(data.size())));
        const auto frame = decoder.next();
        if (!frame || frame->type != proto::MessageType::Beacon || decoder.buffered() != 0 ||
            decoder.stats().bytes_skipped != 0) {
            ++invalid_;
            continue;
        }
        DiscoveredTarget target;
        try {
            target.beacon = proto::decode_beacon(frame->payload);
        } catch (const proto::DecodeError&) {
            ++invalid_;
            continue;
        }
        target.address = datagram.senderAddress();
        const QString id = QString::fromStdString(target.beacon.device_id);
        auto it = entries_.find(id);
        if (it == entries_.end()) {
            Entry entry{target, {}};
            entry.last_seen.start();
            entries_.insert(id, entry);
            emit targetFound(target);
            continue;
        }
        const auto& old = it->target;
        const bool changed = old.address != target.address ||
                             old.beacon.tcp_port != target.beacon.tcp_port ||
                             old.beacon.kind != target.beacon.kind ||
                             old.beacon.firmware_version != target.beacon.firmware_version;
        it->target = target;
        it->last_seen.restart();
        if (changed) {
            emit targetChanged(target);
        }
    }
}

void DiscoveryListener::expire() {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->last_seen.elapsed() > expiry_ms_) {
            const QString id = it.key();
            it = entries_.erase(it);
            emit targetLost(id);
        } else {
            ++it;
        }
    }
}

}  // namespace est::device
