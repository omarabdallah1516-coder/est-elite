#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>
#include <optional>

#include "est/app/shot_list_model.hpp"
#include "est/calibration/profile.hpp"
#include "est/data/database.hpp"
#include "est/device/discovery.hpp"
#include "est/device/station_service.hpp"
#include "est/session/session.hpp"

namespace est::app {

/// Everything one shooting station's screen needs, exposed to QML. Holds no UI code, so
/// it is tested headless with the simulator.
///
/// Flow: connect to a target -> the target's Hello decides the data source (a simulator
/// can only create SIMULATION sessions) -> choose athlete and rule set -> start session
/// -> shots are stored by the pipeline and appear in `shots` -> pause/resume/complete or
/// abort. Every action that can fail reports through `lastError` and returns false.
class StationController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString stationName READ stationName NOTIFY nameChanged)
    Q_PROPERTY(int stationNumber READ stationNumber CONSTANT)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionChanged)
    Q_PROPERTY(bool targetOnline READ targetOnline NOTIFY connectionChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY connectionChanged)
    Q_PROPERTY(bool simulatedTarget READ simulatedTarget NOTIFY connectionChanged)
    Q_PROPERTY(QVariantList discoveredTargets READ discoveredTargets NOTIFY discoveredChanged)
    Q_PROPERTY(QVariantList athletes READ athletes NOTIFY athletesChanged)
    Q_PROPERTY(QVariantList ruleSets READ ruleSets CONSTANT)
    Q_PROPERTY(qint64 sessionId READ sessionId NOTIFY sessionChanged)
    Q_PROPERTY(QString sessionState READ sessionState NOTIFY sessionChanged)
    Q_PROPERTY(QString sessionKind READ sessionKind NOTIFY sessionChanged)
    Q_PROPERTY(QString athleteName READ athleteName NOTIFY sessionChanged)
    Q_PROPERTY(qint64 competitionId READ competitionId NOTIFY sessionChanged)
    Q_PROPERTY(QString dataSource READ dataSource NOTIFY sessionChanged)
    Q_PROPERTY(bool ruleSetVerified READ ruleSetVerified NOTIFY sessionChanged)
    Q_PROPERTY(bool sighterMode READ sighterMode NOTIFY sessionChanged)
    Q_PROPERTY(bool sightersAllowed READ sightersAllowed NOTIFY summaryChanged)
    Q_PROPERTY(QVariantList ringDiameters READ ringDiameters NOTIFY sessionChanged)
    Q_PROPERTY(double innerTenDiameter READ innerTenDiameter NOTIFY sessionChanged)
    Q_PROPERTY(double blackDiameter READ blackDiameter NOTIFY sessionChanged)
    Q_PROPERTY(double projectileDiameter READ projectileDiameter NOTIFY sessionChanged)
    Q_PROPERTY(bool layoutCalibrated READ layoutCalibrated NOTIFY sessionChanged)
    Q_PROPERTY(QString calibrationText READ calibrationText NOTIFY sessionChanged)
    Q_PROPERTY(QString totalText READ totalText NOTIFY summaryChanged)
    Q_PROPERTY(int integerTotal READ integerTotal NOTIFY summaryChanged)
    Q_PROPERTY(int scoredShots READ scoredShots NOTIFY summaryChanged)
    Q_PROPERTY(int plannedShots READ plannedShots NOTIFY sessionChanged)
    Q_PROPERTY(int innerTens READ innerTens NOTIFY summaryChanged)
    Q_PROPERTY(int invalidShots READ invalidShots NOTIFY summaryChanged)
    Q_PROPERTY(int boundaryUncertain READ boundaryUncertain NOTIFY summaryChanged)
    Q_PROPERTY(QVariantList seriesTotals READ seriesTotals NOTIFY summaryChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString lastProblem READ lastProblem NOTIFY lastProblemChanged)
    Q_PROPERTY(est::app::ShotListModel* shots READ shots CONSTANT)
    Q_PROPERTY(QString lastExport READ lastExport NOTIFY lastExportChanged)
    Q_PROPERTY(QString reportsFolderUrl READ reportsFolderUrl CONSTANT)

public:
    struct Options {
        QString database_path;
        QString backup_directory;  ///< empty: no pre-migration backups
        QString actor = QStringLiteral("operator");
        /// Nominal sensor square (half side, mm), used for a target with no calibration
        /// profile.
        double nominal_sensor_half_mm = 100.0;
        /// Position uncertainty (1 sigma, mm) added for a real target while its layout is
        /// the nominal square (no calibration profile): keeps near-line flags honest.
        double uncalibrated_model_sigma_mm = 1.0;
        device::LinkOptions link;
        quint16 discovery_port = device::kDefaultDiscoveryPort;  ///< 0: no discovery
        QString name = QStringLiteral("Station 1");
        /// Number shown as "Station N" in the interface language; 0: `name` as given.
        int number = 0;
        /// Several stations in one window share one database and one discovery listener
        /// (only one socket can bind the discovery port). When set, database_path,
        /// backup_directory and discovery_port are not used.
        std::shared_ptr<data::Database> database;
        /// Where exported reports go; empty disables exports.
        QString reports_directory;
        device::DiscoveryListener* discovery = nullptr;
    };

    explicit StationController(Options options, QObject* parent = nullptr);
    ~StationController() override;

    // Target connection
    Q_INVOKABLE bool connectToTarget(const QString& host, int port);
    Q_INVOKABLE void disconnectTarget();

    // Athletes
    Q_INVOKABLE qint64 createAthlete(const QString& first_name, const QString& last_name,
                                     const QString& code);

    // Session
    /// kind: TRAINING, QUALIFICATION, FINAL or CUSTOM. plannedShots <= 0 means open.
    Q_INVOKABLE bool startSession(qint64 athlete_id, const QString& kind,
                                  const QString& rule_set_code, const QString& rule_set_version,
                                  int planned_shots);
    Q_INVOKABLE bool pauseSession();
    Q_INVOKABLE bool resumeSession();
    Q_INVOKABLE bool completeSession();
    Q_INVOKABLE bool abortSession(const QString& reason);
    Q_INVOKABLE bool setSighterMode(bool sighters);
    /// Starts the qualification of a competition entry on this target: the session takes
    /// the competition's rule set, shot count and data source, which must match the target.
    Q_INVOKABLE bool startQualification(qint64 entry_id);
    /// Starts a session prepared elsewhere (a finalist's FINAL session) on this target;
    /// its data source must match the target.
    Q_INVOKABLE bool startPreparedSession(qint64 session_id);

    // Referee corrections (append-only; the shot record never changes)
    /// action: RESCORE (x_mm, y_mm measured by the referee), INVALID or ACCEPT.
    Q_INVOKABLE bool correctShot(int row, const QString& action, double x_mm, double y_mm,
                                 const QString& referee, const QString& reason);
    /// Corrections of the shot in `row`, oldest first.
    Q_INVOKABLE QVariantList correctionHistory(int row) const;
    /// Writes the current session's report: format PDF, XLSX or CSV. Returns the file
    /// path (also in lastExport), or an empty string with lastError set.
    Q_INVOKABLE QString exportSessionReport(const QString& format);

    /// Re-reads the athlete list (another station or the competition screen added one).
    void refreshAthletes() { emit athletesChanged(); }
    /// The interface language changed: texts made here (station name, calibration) are
    /// read again.
    void retranslate();
    /// Drops the target connection and shows why (used by the range, e.g. when another
    /// station already uses the same target).
    void refuseTarget(const QString& reason);
    /// Forgets which target is connected, so no other station is measured against it,
    /// without touching the link (safe inside the link's own signals). Used right before
    /// a queued refuseTarget.
    void releaseTargetClaim();

    [[nodiscard]] QString stationName() const;
    [[nodiscard]] int stationNumber() const noexcept { return options_.number; }
    [[nodiscard]] QString connectionState() const;
    [[nodiscard]] bool targetOnline() const;
    [[nodiscard]] QString deviceName() const;
    [[nodiscard]] bool simulatedTarget() const;
    [[nodiscard]] QVariantList discoveredTargets() const;
    [[nodiscard]] QVariantList athletes() const;
    [[nodiscard]] QVariantList ruleSets() const;
    [[nodiscard]] qint64 sessionId() const;
    [[nodiscard]] QString sessionState() const;
    [[nodiscard]] QString sessionKind() const;
    [[nodiscard]] QString athleteName() const;
    [[nodiscard]] qint64 competitionId() const;
    [[nodiscard]] QString dataSource() const;
    [[nodiscard]] bool ruleSetVerified() const;
    [[nodiscard]] bool sighterMode() const noexcept { return sighter_mode_; }
    [[nodiscard]] bool sightersAllowed() const;
    [[nodiscard]] QVariantList ringDiameters() const;
    [[nodiscard]] double innerTenDiameter() const;
    [[nodiscard]] double blackDiameter() const;
    [[nodiscard]] double projectileDiameter() const;
    /// Whether the running session locates shots with a stored calibration profile.
    [[nodiscard]] bool layoutCalibrated() const noexcept { return profile_.has_value(); }
    [[nodiscard]] QString calibrationText() const;
    /// The profile the current session uses (0: nominal layout).
    [[nodiscard]] qint64 calibrationProfileId() const noexcept {
        return profile_ ? profile_->id : 0;
    }
    [[nodiscard]] QString totalText() const;
    [[nodiscard]] int integerTotal() const noexcept { return summary_.integer_total; }
    [[nodiscard]] int scoredShots() const noexcept { return summary_.scored_shots; }
    [[nodiscard]] int plannedShots() const;
    [[nodiscard]] int innerTens() const noexcept { return summary_.inner_tens; }
    [[nodiscard]] int invalidShots() const noexcept { return summary_.invalid_shots; }
    [[nodiscard]] int boundaryUncertain() const noexcept { return summary_.boundary_uncertain; }
    [[nodiscard]] QVariantList seriesTotals() const;
    [[nodiscard]] QString lastError() const { return last_error_; }
    [[nodiscard]] QString lastProblem() const { return last_problem_; }
    [[nodiscard]] ShotListModel* shots() noexcept { return &shots_; }
    [[nodiscard]] QString lastExport() const { return last_export_; }
    [[nodiscard]] QString reportsFolderUrl() const;

    [[nodiscard]] data::Database& database() noexcept { return *db_; }

signals:
    void nameChanged();
    void connectionChanged();
    /// The connected target sent its Hello (deviceName is now its id).
    void targetIdentified();
    void discoveredChanged();
    void athletesChanged();
    void sessionChanged();
    void summaryChanged();
    void lastErrorChanged();
    void lastProblemChanged();
    void lastExportChanged();
    /// A shot was stored and is in `shots` (for sounds / flashes in the UI).
    void shotArrived(int row);

private:
    bool fail(const QString& message);
    void clearError();
    bool applyEvent(session::SessionEvent event, const QString& reason = {});
    void refreshSummary();
    void onShotStored(const pipeline::IngestResult& result);
    void rebuildStation(const device::LinkOptions& link);
    bool beginSession(std::int64_t session_id);

    Options options_;
    std::shared_ptr<data::Database> db_;
    std::unique_ptr<device::StationService> station_;
    device::DiscoveryListener own_discovery_;
    device::DiscoveryListener* discovery_ = &own_discovery_;
    ShotListModel shots_;
    std::optional<proto::Hello> hello_;
    std::optional<session::SessionInfo> session_;
    std::optional<calibration::Profile> profile_;
    QString athlete_name_;
    const scoring::TargetSpec* target_ = nullptr;
    session::SessionSummary summary_;
    bool sighter_mode_ = false;
    QString last_error_;
    QString last_problem_;
    QString last_export_;
};

}  // namespace est::app
