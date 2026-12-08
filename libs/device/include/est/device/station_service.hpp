#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <optional>

#include "est/device/target_link.hpp"
#include "est/pipeline/ingest.hpp"

namespace est::device {

/// One shooting station: a TargetLink feeding the ingest pipeline.
///
/// A shot is acknowledged only after ingest_shot() has committed it (or found it already
/// stored). Shots are not acknowledged, so the target keeps them, when no session is
/// active, when the device kind does not match the session's data source, when the
/// sequence conflicts with a different stored event, or when storage fails.
class StationService : public QObject {
    Q_OBJECT
public:
    /// What the station needs to score shots; the device fields are filled in here.
    struct SessionSetup {
        std::int64_t session_id = 0;
        locate::SensorLayout layout;
        locate::LocalizationOptions localization;
        const scoring::TargetSpec* target = nullptr;
        bool sighter = false;
        double fallback_temperature_c = 20.0;
    };

    StationService(data::Database& db, LinkOptions link_options, QObject* parent = nullptr);

    void start() { link_.start(); }
    void stop() { link_.stop(); }

    /// Starts scoring into a session. Shots that arrived while no session was set were
    /// held by the target; this asks the target to resend them now.
    void setSession(SessionSetup setup);
    void clearSession();
    /// Switches between sighting and match shots for the current session.
    void setSighter(bool sighter);

    [[nodiscard]] TargetLink& link() noexcept { return link_; }
    [[nodiscard]] std::optional<std::int64_t> deviceId() const noexcept { return device_id_; }
    [[nodiscard]] std::uint64_t storedCount() const noexcept { return stored_; }
    [[nodiscard]] std::uint64_t duplicateCount() const noexcept { return duplicates_; }
    [[nodiscard]] std::uint64_t rejectedCount() const noexcept { return rejected_; }

signals:
    void shotStored(const est::pipeline::IngestResult& result);
    /// A shot was not stored and not acknowledged; the reason is for the operator.
    void shotRejected(std::uint32_t sequence, const QString& reason);
    void deviceRegistered(std::int64_t device_id, const est::proto::Hello& hello);
    void problem(const QString& message);

private:
    void onHello(const proto::Hello& hello);
    void onShot(std::uint32_t sequence, const proto::ShotEvent& event,
                const std::vector<std::uint8_t>& payload);
    void reject(std::uint32_t sequence, const QString& reason);

    data::Database& db_;
    TargetLink link_;
    std::optional<SessionSetup> session_;
    std::optional<std::int64_t> device_id_;
    std::optional<proto::DeviceKind> device_kind_;
    std::uint64_t stored_ = 0;
    std::uint64_t duplicates_ = 0;
    std::uint64_t rejected_ = 0;
};

}  // namespace est::device
