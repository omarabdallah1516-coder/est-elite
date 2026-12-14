#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>
#include <vector>

#include "est/app/competition_controller.hpp"
#include "est/app/language.hpp"
#include "est/app/station_controller.hpp"
#include "est/device/discovery.hpp"

namespace est::app {

/// The whole range in one window: several shooting stations (one target each) sharing
/// one database and one discovery listener, plus the competition screen whose live
/// results follow every station.
class RangeController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList stations READ stations NOTIFY stationsChanged)
    Q_PROPERTY(int stationCount READ stationCount NOTIFY stationsChanged)
    Q_PROPERTY(est::app::CompetitionController* competition READ competition CONSTANT)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString discoveryProblem READ discoveryProblem CONSTANT)
    Q_PROPERTY(est::app::Language* language READ language CONSTANT)

public:
    struct Options {
        QString database_path;
        QString backup_directory;  ///< empty: no pre-migration backups
        QString actor = QStringLiteral("operator");
        double nominal_sensor_half_mm = 100.0;
        device::LinkOptions link;
        quint16 discovery_port = device::kDefaultDiscoveryPort;  ///< 0: no discovery
        int initial_stations = 1;
        QString reports_directory;  ///< empty: exports refused with a message
        QString language = QStringLiteral("en");  ///< interface language, see Language
    };

    explicit RangeController(Options options, QObject* parent = nullptr);
    ~RangeController() override;

    /// Adds a station; returns its index.
    Q_INVOKABLE int addStation();
    /// Removes a station that has no session in progress.
    Q_INVOKABLE bool removeStation(int index);

    [[nodiscard]] QVariantList stations() const;
    [[nodiscard]] int stationCount() const noexcept { return static_cast<int>(stations_.size()); }
    [[nodiscard]] StationController* station(int index) const;
    [[nodiscard]] CompetitionController* competition() const noexcept { return competition_.get(); }
    [[nodiscard]] QString lastError() const { return last_error_; }
    [[nodiscard]] QString discoveryProblem() const { return discovery_problem_; }
    [[nodiscard]] data::Database& database() noexcept { return *db_; }
    [[nodiscard]] Language* language() noexcept { return &language_; }

signals:
    void stationsChanged();
    void lastErrorChanged();

private:
    void propagateAthletes();

    void retranslate();

    Options options_;
    Language language_;
    std::shared_ptr<data::Database> db_;
    device::DiscoveryListener discovery_;
    std::unique_ptr<CompetitionController> competition_;
    std::vector<std::unique_ptr<StationController>> stations_;
    int next_number_ = 1;
    bool propagating_ = false;
    QString last_error_;
    QString discovery_problem_;
};

}  // namespace est::app
