#include "est/app/range_controller.hpp"

#include <algorithm>

namespace est::app {
namespace {

std::shared_ptr<data::Database> open_database(const RangeController::Options& o) {
    data::DatabaseOptions options;
    if (!o.backup_directory.isEmpty()) {
        options.backup_directory = std::filesystem::path(o.backup_directory.toStdU16String());
    }
    return std::make_shared<data::Database>(
        data::Database::open(o.database_path.toStdString(), options));
}

}  // namespace

RangeController::RangeController(Options options, QObject* parent)
    : QObject(parent), options_(std::move(options)), db_(open_database(options_)) {
    language_.setCode(options_.language);
    connect(&language_, &Language::changed, this, &RangeController::retranslate);
    if (options_.discovery_port != 0 && !discovery_.start(options_.discovery_port)) {
        discovery_problem_ = tr("discovery unavailable on UDP port %1: %2")
                                 .arg(options_.discovery_port)
                                 .arg(discovery_.errorString());
    }
    competition_ = std::make_unique<CompetitionController>(db_, options_.actor,
                                                          options_.reports_directory);
    connect(competition_.get(), &CompetitionController::athletesChanged, this,
            &RangeController::propagateAthletes);
    for (int i = 0; i < std::max(1, options_.initial_stations); ++i) {
        addStation();
    }
}

RangeController::~RangeController() {
    // Stations stop their links before the discovery listener goes away, including removed
    // stations still waiting for deleteLater.
    for (const auto& s : stations_) {
        disconnect(s.get(), nullptr, this, nullptr);
        disconnect(s.get(), nullptr, competition_.get(), nullptr);
    }
    stations_.clear();
    qDeleteAll(findChildren<StationController*>(Qt::FindDirectChildrenOnly));
}

int RangeController::addStation() {
    StationController::Options o;
    o.actor = options_.actor;
    o.nominal_sensor_half_mm = options_.nominal_sensor_half_mm;
    o.link = options_.link;
    o.number = next_number_++;
    o.database = db_;
    o.reports_directory = options_.reports_directory;
    o.discovery = &discovery_;
    auto station = std::make_unique<StationController>(std::move(o));
    StationController* s = station.get();
    // Live results follow every stored or corrected shot and every state change.
    connect(s, &StationController::summaryChanged, competition_.get(),
            &CompetitionController::refresh);
    connect(s, &StationController::sessionChanged, competition_.get(),
            &CompetitionController::refresh);
    // An athlete added anywhere is offered everywhere.
    connect(s, &StationController::athletesChanged, this, &RangeController::propagateAthletes);
    // One target, one station: two stations on the same device id would treat each
    // other's shots as duplicates (acknowledged, not stored) or conflicts.
    // Checked when a station's target identifies itself; a station that is reconnecting
    // keeps its claim, so the station that just connected is the one refused.
    connect(s, &StationController::targetIdentified, this, [this, s] {
        const QString id = s->deviceName();
        if (id.isEmpty()) {
            return;
        }
        for (const auto& other : stations_) {
            if (other.get() != s && other->deviceName() == id) {
                // Queued: this runs inside the link's own signal, which must not delete it.
                // Queued events run before any later user action, so no session can start.
                const QString reason = tr("target %1 is already used by %2")
                                           .arg(id, other->stationName());
                // Give the claim up at once, so the other station's own reconnect is not
                // measured against this one before the queued refusal runs.
                s->releaseTargetClaim();
                QMetaObject::invokeMethod(
                    s, [s, reason] { s->refuseTarget(reason); }, Qt::QueuedConnection);
                return;
            }
        }
    });
    stations_.push_back(std::move(station));
    emit stationsChanged();
    return stationCount() - 1;
}

bool RangeController::removeStation(int index) {
    if (index < 0 || index >= stationCount()) {
        last_error_ = tr("no station %1").arg(index + 1);
        emit lastErrorChanged();
        return false;
    }
    StationController* s = stations_[static_cast<std::size_t>(index)].get();
    if (s->sessionState() == QStringLiteral("RUNNING") ||
        s->sessionState() == QStringLiteral("PAUSED")) {
        last_error_ = tr("%1 has a session in progress").arg(s->stationName());
        emit lastErrorChanged();
        return false;
    }
    if (stationCount() == 1) {
        last_error_ = tr("the range needs at least one station");
        emit lastErrorChanged();
        return false;
    }
    if (!last_error_.isEmpty()) {
        last_error_.clear();
        emit lastErrorChanged();
    }
    auto owned = std::move(stations_[static_cast<std::size_t>(index)]);
    disconnect(owned.get(), nullptr, this, nullptr);
    disconnect(owned.get(), nullptr, competition_.get(), nullptr);
    stations_.erase(stations_.begin() + index);
    emit stationsChanged();
    // QML may still hold the pointer until it rebinds; deleted by the event loop or, at the
    // latest, by this controller's destructor.
    owned->disconnectTarget();
    owned->setParent(this);
    owned.release()->deleteLater();
    return true;
}

void RangeController::retranslate() {
    for (const auto& s : stations_) {
        s->retranslate();
    }
    competition_->refresh();  // final format text
}

void RangeController::propagateAthletes() {
    if (propagating_) {
        return;
    }
    propagating_ = true;
    for (const auto& s : stations_) {
        s->refreshAthletes();
    }
    competition_->refreshAthletes();
    propagating_ = false;
}

QVariantList RangeController::stations() const {
    QVariantList out;
    for (const auto& s : stations_) {
        out.push_back(QVariant::fromValue(s.get()));
    }
    return out;
}

StationController* RangeController::station(int index) const {
    return index >= 0 && index < stationCount() ? stations_[static_cast<std::size_t>(index)].get()
                                                : nullptr;
}

}  // namespace est::app
