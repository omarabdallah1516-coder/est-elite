#pragma once

#include <QElapsedTimer>
#include <QHostAddress>
#include <QMap>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <vector>

#include "est/proto/messages.hpp"

namespace est::device {

inline constexpr quint16 kDefaultDiscoveryPort = 5556;

struct DiscoveredTarget {
    proto::Beacon beacon;
    QHostAddress address;  ///< sender of the beacon; connect to address:beacon.tcp_port
};

/// Listens for UDP discovery beacons and keeps the list of targets seen recently.
/// A target is dropped from the list when no beacon arrived for `expiry_ms`.
class DiscoveryListener : public QObject {
    Q_OBJECT
public:
    explicit DiscoveryListener(int expiry_ms = 6500, QObject* parent = nullptr);

    /// Binds the UDP port (0 picks a free port, for tests). Returns false on failure.
    bool start(quint16 port = kDefaultDiscoveryPort);
    void stop();
    [[nodiscard]] quint16 port() const { return socket_.localPort(); }
    [[nodiscard]] QString errorString() const { return socket_.errorString(); }

    [[nodiscard]] std::vector<DiscoveredTarget> targets() const;
    [[nodiscard]] std::uint64_t invalidDatagrams() const noexcept { return invalid_; }

signals:
    void targetFound(const est::device::DiscoveredTarget& target);
    /// Address, port or firmware changed for a known device id.
    void targetChanged(const est::device::DiscoveredTarget& target);
    void targetLost(const QString& device_id);

private:
    struct Entry {
        DiscoveredTarget target;
        QElapsedTimer last_seen;
    };
    void onReadyRead();
    void expire();

    QUdpSocket socket_;
    QTimer expiry_timer_;
    QMap<QString, Entry> entries_;
    int expiry_ms_;
    std::uint64_t invalid_ = 0;
};

}  // namespace est::device
