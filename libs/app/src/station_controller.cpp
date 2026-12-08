#include "est/app/station_controller.hpp"

#include <QVariantMap>

#include <algorithm>
#include <exception>
#include <functional>

#include "est/rules/rule_set.hpp"
#include "est/session/athletes.hpp"

namespace est::app {
namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }

data::Database open_database(const StationController::Options& o) {
    data::DatabaseOptions options;
    if (!o.backup_directory.isEmpty()) {
        options.backup_directory = std::filesystem::path(o.backup_directory.toStdU16String());
    }
    return data::Database::open(o.database_path.toStdString(), options);
}

}  // namespace

StationController::StationController(Options options, QObject* parent)
    : QObject(parent),
      options_(std::move(options)),
      db_(std::make_unique<data::Database>(open_database(options_))) {
    connect(&discovery_, &device::DiscoveryListener::targetFound, this,
            &StationController::discoveredChanged);
    connect(&discovery_, &device::DiscoveryListener::targetChanged, this,
            &StationController::discoveredChanged);
    connect(&discovery_, &device::DiscoveryListener::targetLost, this,
            &StationController::discoveredChanged);
    if (options_.discovery_port != 0 && !discovery_.start(options_.discovery_port)) {
        last_problem_ = QStringLiteral("discovery unavailable on UDP port %1: %2")
                            .arg(options_.discovery_port)
                            .arg(discovery_.errorString());
    }
}

StationController::~StationController() {
    if (station_) {
        station_->stop();
    }
}

bool StationController::fail(const QString& message) {
    last_error_ = message;
    emit lastErrorChanged();
    return false;
}

void StationController::clearError() {
    if (!last_error_.isEmpty()) {
        last_error_.clear();
        emit lastErrorChanged();
    }
}

void StationController::rebuildStation(const device::LinkOptions& link) {
    if (station_) {
        station_->stop();
        station_.reset();
    }
    hello_.reset();
    station_ = std::make_unique<device::StationService>(*db_, link);
    connect(&station_->link(), &device::TargetLink::stateChanged, this,
            &StationController::connectionChanged);
    connect(station_.get(), &device::StationService::deviceRegistered, this,
            [this](std::int64_t, const proto::Hello& hello) {
                hello_ = hello;
                emit connectionChanged();
            });
    connect(station_.get(), &device::StationService::shotStored, this,
            &StationController::onShotStored);
    connect(station_.get(), &device::StationService::shotRejected, this,
            [this](std::uint32_t sequence, const QString& reason) {
                last_problem_ = QStringLiteral("shot %1 not stored: %2").arg(sequence).arg(reason);
                emit lastProblemChanged();
            });
    connect(station_.get(), &device::StationService::problem, this, [this](const QString& p) {
        last_problem_ = p;
        emit lastProblemChanged();
    });
}

bool StationController::connectToTarget(const QString& host, int port) {
    clearError();
    if (session_ && (session_->state == session::SessionState::Running ||
                     session_->state == session::SessionState::Paused)) {
        return fail(QStringLiteral("finish or abort the session before changing the target"));
    }
    if (host.trimmed().isEmpty() || port <= 0 || port > 65535) {
        return fail(QStringLiteral("enter a target address and a port between 1 and 65535"));
    }
    device::LinkOptions link = options_.link;
    link.host = host.trimmed();
    link.port = static_cast<quint16>(port);
    rebuildStation(link);
    station_->start();
    emit connectionChanged();
    return true;
}

void StationController::disconnectTarget() {
    if (station_) {
        station_->stop();
        station_.reset();
    }
    hello_.reset();
    emit connectionChanged();
}

QString StationController::connectionState() const {
    if (!station_) {
        return QStringLiteral("Disconnected");
    }
    switch (station_->link().state()) {
        case device::TargetLink::State::Stopped: return QStringLiteral("Disconnected");
        case device::TargetLink::State::Connecting: return QStringLiteral("Connecting");
        case device::TargetLink::State::AwaitingHello: return QStringLiteral("Connecting");
        case device::TargetLink::State::Online: return QStringLiteral("Online");
        case device::TargetLink::State::WaitingToReconnect: return QStringLiteral("Reconnecting");
    }
    return QStringLiteral("Disconnected");
}

bool StationController::targetOnline() const {
    return station_ && station_->link().state() == device::TargetLink::State::Online && hello_;
}

QString StationController::deviceName() const { return hello_ ? q(hello_->device_id) : QString(); }

bool StationController::simulatedTarget() const {
    return hello_ && hello_->kind == proto::DeviceKind::Simulator;
}

QVariantList StationController::discoveredTargets() const {
    QVariantList out;
    for (const auto& t : discovery_.targets()) {
        QVariantMap m;
        m[QStringLiteral("deviceId")] = q(t.beacon.device_id);
        m[QStringLiteral("host")] = t.address.toString();
        m[QStringLiteral("port")] = t.beacon.tcp_port;
        m[QStringLiteral("simulator")] = t.beacon.kind == proto::DeviceKind::Simulator;
        out.push_back(m);
    }
    return out;
}

qint64 StationController::createAthlete(const QString& first_name, const QString& last_name,
                                        const QString& code) {
    clearError();
    session::Athlete a;
    a.first_name = first_name.toStdString();
    a.last_name = last_name.toStdString();
    if (!code.trimmed().isEmpty()) {
        a.code = code.toStdString();
    }
    try {
        const auto id = session::create_athlete(*db_, a, options_.actor.toStdString());
        emit athletesChanged();
        return id;
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
        return 0;
    }
}

QVariantList StationController::athletes() const {
    QVariantList out;
    for (const auto& a : session::list_athletes(*db_)) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<qint64>(a.id);
        m[QStringLiteral("name")] = q(a.last_name) + QStringLiteral(", ") + q(a.first_name);
        m[QStringLiteral("code")] = a.code ? q(*a.code) : QString();
        out.push_back(m);
    }
    return out;
}

QVariantList StationController::ruleSets() const {
    QVariantList out;
    for (const auto& set : rules::builtin_rule_sets()) {
        QVariantMap m;
        m[QStringLiteral("code")] = q(set.target.code);
        m[QStringLiteral("version")] = q(set.target.version);
        m[QStringLiteral("discipline")] =
            QString::fromUtf8(scoring::to_string(set.target.discipline).data());
        m[QStringLiteral("verified")] = set.target.verified;
        out.push_back(m);
    }
    return out;
}

bool StationController::startSession(qint64 athlete_id, const QString& kind,
                                     const QString& rule_set_code,
                                     const QString& rule_set_version, int planned_shots) {
    clearError();
    if (session_ && (session_->state == session::SessionState::Running ||
                     session_->state == session::SessionState::Paused)) {
        return fail(QStringLiteral("a session is already in progress"));
    }
    if (!targetOnline()) {
        return fail(QStringLiteral("connect to a target first; its type decides whether the "
                                   "session records real or simulated shots"));
    }
    const auto parsed_kind = session::session_kind_from_string(kind.toStdString());
    if (!parsed_kind) {
        return fail(QStringLiteral("unknown session kind %1").arg(kind));
    }
    session::NewSession n;
    n.athlete_id = athlete_id;
    n.kind = *parsed_kind;
    n.data_source = pipeline::data_source_for(hello_->kind);
    n.rule_set_code = rule_set_code.toStdString();
    n.rule_set_version = rule_set_version.toStdString();
    if (planned_shots > 0) {
        n.planned_shots = planned_shots;
    }
    n.device_id = station_->deviceId();
    try {
        const auto id = session::create_session(*db_, n, options_.actor.toStdString());
        session_ = session::apply_event(*db_, id, session::SessionEvent::Start,
                                        options_.actor.toStdString());
        target_ = &rules::find_builtin(n.rule_set_code, n.rule_set_version).target;
    } catch (const std::exception& e) {
        return fail(QString::fromUtf8(e.what()));
    }
    shots_.clear();
    sighter_mode_ = session::sighters_allowed(*db_, session_->id);  // start with sighters
    device::StationService::SessionSetup setup;
    setup.session_id = session_->id;
    const double h = options_.nominal_sensor_half_mm;
    setup.layout = {{{-h, h}, {h, h}, {h, -h}, {-h, -h}}, {0.0, 0.0, 0.0, 0.0}};
    setup.target = target_;
    setup.sighter = sighter_mode_;
    station_->setSession(setup);
    refreshSummary();
    emit sessionChanged();
    return true;
}

bool StationController::applyEvent(session::SessionEvent event, const QString& reason) {
    clearError();
    if (!session_) {
        return fail(QStringLiteral("no session"));
    }
    try {
        session_ = session::apply_event(*db_, session_->id, event, options_.actor.toStdString(),
                                        reason.trimmed().toStdString());
    } catch (const std::exception& e) {
        return fail(QString::fromUtf8(e.what()));
    }
    if ((session_->state == session::SessionState::Completed ||
         session_->state == session::SessionState::Aborted) &&
        station_) {
        station_->clearSession();
    }
    refreshSummary();
    emit sessionChanged();
    return true;
}

bool StationController::pauseSession() { return applyEvent(session::SessionEvent::Pause); }
bool StationController::resumeSession() { return applyEvent(session::SessionEvent::Resume); }
bool StationController::completeSession() { return applyEvent(session::SessionEvent::Complete); }
bool StationController::abortSession(const QString& reason) {
    return applyEvent(session::SessionEvent::Abort, reason);
}

bool StationController::setSighterMode(bool sighters) {
    clearError();
    if (!session_ || !station_) {
        return fail(QStringLiteral("no session"));
    }
    if (sighters && !session::sighters_allowed(*db_, session_->id)) {
        return fail(QStringLiteral("sighting shots are no longer allowed in this session"));
    }
    sighter_mode_ = sighters;
    station_->setSighter(sighters);
    emit sessionChanged();
    return true;
}

void StationController::onShotStored(const pipeline::IngestResult& result) {
    shots_.append(result, sighter_mode_);
    refreshSummary();
    emit shotArrived(shots_.rowCount() - 1);
}

void StationController::refreshSummary() {
    summary_ = session_ ? session::summarize(*db_, session_->id) : session::SessionSummary{};
    emit summaryChanged();
}

qint64 StationController::sessionId() const { return session_ ? session_->id : 0; }

QString StationController::sessionState() const {
    return session_ ? QString::fromUtf8(session::to_string(session_->state).data())
                    : QStringLiteral("NONE");
}

QString StationController::sessionKind() const {
    return session_ ? QString::fromUtf8(session::to_string(session_->kind).data()) : QString();
}

QString StationController::dataSource() const {
    return session_ ? QString::fromUtf8(core::to_string(session_->data_source).data()) : QString();
}

bool StationController::ruleSetVerified() const { return target_ && target_->verified; }

bool StationController::sightersAllowed() const {
    return session_ && session::sighters_allowed(*db_, session_->id);
}

QVariantList StationController::ringDiameters() const {
    QVariantList out;
    if (target_) {
        std::vector<double> d;
        for (const auto& r : target_->rings) {
            d.push_back(r.diameter_mm);
        }
        std::sort(d.begin(), d.end(), std::greater<>());
        for (double v : d) {
            out.push_back(v);
        }
    }
    return out;
}

double StationController::innerTenDiameter() const {
    return target_ ? target_->inner_ten.diameter_mm : 0.0;
}
double StationController::blackDiameter() const {
    return target_ ? target_->black_diameter_mm : 0.0;
}
double StationController::projectileDiameter() const {
    return target_ ? target_->projectile_diameter_mm : 0.0;
}

QString StationController::totalText() const { return format_tenths(summary_.decimal_tenths); }

int StationController::plannedShots() const {
    return session_ && session_->planned_shots ? *session_->planned_shots : 0;
}

QVariantList StationController::seriesTotals() const {
    QVariantList out;
    for (const auto& s : summary_.series) {
        QVariantMap m;
        m[QStringLiteral("series")] = s.series;
        m[QStringLiteral("shots")] = s.shots;
        m[QStringLiteral("total")] = format_tenths(s.decimal_tenths);
        m[QStringLiteral("integer")] = s.integer_total;
        out.push_back(m);
    }
    return out;
}

}  // namespace est::app
