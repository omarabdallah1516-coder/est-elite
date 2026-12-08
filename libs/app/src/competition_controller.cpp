#include "est/app/competition_controller.hpp"

#include <QVariantMap>

#include <exception>

#include "est/rules/rule_set.hpp"
#include "est/session/athletes.hpp"
#include "est/session/competition.hpp"

namespace est::app {
namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

CompetitionController::CompetitionController(std::shared_ptr<data::Database> db, QString actor,
                                             QObject* parent)
    : QObject(parent), db_(std::move(db)), actor_(std::move(actor)) {
    const auto list = session::list_competitions(*db_);
    if (!list.empty()) {
        current_ = list.front().id;
        refresh();
    }
}

bool CompetitionController::fail(const QString& message) {
    last_error_ = message;
    emit lastErrorChanged();
    return false;
}

void CompetitionController::clearError() {
    if (!last_error_.isEmpty()) {
        last_error_.clear();
        emit lastErrorChanged();
    }
}

qint64 CompetitionController::createCompetition(const QString& name, const QString& venue,
                                                const QString& rule_set_code,
                                                const QString& rule_set_version,
                                                const QString& data_source) {
    clearError();
    const auto source = core::data_source_from_string(data_source.toStdString());
    if (!source || (*source != core::DataSource::RealHardware &&
                    *source != core::DataSource::Simulation)) {
        fail(QStringLiteral("choose REAL_HARDWARE or SIMULATION"));
        return 0;
    }
    session::NewCompetition n;
    n.name = name.trimmed().toStdString();
    if (!venue.trimmed().isEmpty()) {
        n.venue = venue.trimmed().toStdString();
    }
    n.rule_set_code = rule_set_code.toStdString();
    n.rule_set_version = rule_set_version.toStdString();
    n.data_source = *source;
    try {
        const auto id = session::create_competition(*db_, n, actor_.toStdString());
        emit competitionsChanged();
        selectCompetition(id);
        return id;
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
        return 0;
    }
}

bool CompetitionController::selectCompetition(qint64 id) {
    clearError();
    for (const auto& c : session::list_competitions(*db_)) {
        if (c.id == id) {
            current_ = id;
            emit currentChanged();
            refresh();
            return true;
        }
    }
    return fail(QStringLiteral("competition %1 does not exist").arg(id));
}

qint64 CompetitionController::createAthlete(const QString& first_name, const QString& last_name,
                                           const QString& code) {
    clearError();
    session::Athlete a;
    a.first_name = first_name.trimmed().toStdString();
    a.last_name = last_name.trimmed().toStdString();
    if (!code.trimmed().isEmpty()) {
        a.code = code.trimmed().toStdString();
    }
    try {
        const auto id = session::create_athlete(*db_, a, actor_.toStdString());
        emit athletesChanged();
        return id;
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
        return 0;
    }
}

qint64 CompetitionController::addEntry(qint64 athlete_id, int relay, int firing_point,
                                       const QString& bib) {
    clearError();
    if (current_ == 0) {
        fail(QStringLiteral("create or choose a competition first"));
        return 0;
    }
    try {
        const auto id = session::add_entry(
            *db_, current_, athlete_id, relay, firing_point,
            bib.trimmed().isEmpty() ? std::nullopt : std::optional(bib.trimmed().toStdString()),
            actor_.toStdString());
        emit competitionsChanged();  // entry count
        refresh();
        return id;
    } catch (const std::exception& e) {
        fail(QString::fromUtf8(e.what()));
        return 0;
    }
}

void CompetitionController::refresh() {
    QVariantList out;
    if (current_ != 0) {
        try {
            for (const auto& e : session::qualification_ranking(*db_, current_)) {
                QVariantMap m;
                m[QStringLiteral("rank")] = e.rank ? QVariant(*e.rank) : QVariant();
                m[QStringLiteral("tied")] = e.tied;
                m[QStringLiteral("entryId")] = static_cast<qint64>(e.entry_id);
                m[QStringLiteral("athleteId")] = static_cast<qint64>(e.athlete_id);
                m[QStringLiteral("name")] = q(e.athlete_name);
                m[QStringLiteral("relay")] = e.relay;
                m[QStringLiteral("firingPoint")] = e.firing_point;
                m[QStringLiteral("sessionId")] =
                    e.session_id ? static_cast<qint64>(*e.session_id) : qint64{0};
                m[QStringLiteral("state")] = q(e.session_state);
                m[QStringLiteral("shots")] = e.shots;
                m[QStringLiteral("total")] = e.shots > 0 ? q(e.total_text) : QString();
                m[QStringLiteral("innerTens")] = e.inner_tens;
                QStringList series;
                for (int s : e.series) {
                    series.push_back(e.total_text.find('.') == std::string::npos
                                         ? QString::number(s)
                                         : QStringLiteral("%1.%2").arg(s / 10).arg(s % 10));
                }
                m[QStringLiteral("series")] = series.join(QStringLiteral("  "));
                out.push_back(m);
            }
        } catch (const std::exception& e) {
            fail(QString::fromUtf8(e.what()));
        }
    }
    ranking_ = out;
    emit rankingChanged();
}

QVariantMap CompetitionController::currentInfo() const {
    for (const auto& c : session::list_competitions(*db_)) {
        if (c.id == current_) {
            QVariantMap m;
            m[QStringLiteral("name")] = q(c.name);
            m[QStringLiteral("rules")] = q(c.rule_set_code) + QLatin1Char(' ') +
                                         q(c.rule_set_version);
            m[QStringLiteral("source")] = QString::fromUtf8(core::to_string(c.data_source).data());
            m[QStringLiteral("verified")] =
                rules::find_builtin(c.rule_set_code, c.rule_set_version).target.verified;
            return m;
        }
    }
    return {};
}

QVariantList CompetitionController::competitions() const {
    QVariantList out;
    for (const auto& c : session::list_competitions(*db_)) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<qint64>(c.id);
        m[QStringLiteral("name")] = q(c.name);
        m[QStringLiteral("label")] = q(c.name) + QStringLiteral(" · ") + q(c.rule_set_code) +
                                     QStringLiteral(" · ") +
                                     QString::fromUtf8(core::to_string(c.data_source).data());
        m[QStringLiteral("entries")] = c.entries;
        out.push_back(m);
    }
    return out;
}

QString CompetitionController::currentName() const {
    return currentInfo().value(QStringLiteral("name")).toString();
}
QString CompetitionController::currentRuleSet() const {
    return currentInfo().value(QStringLiteral("rules")).toString();
}
QString CompetitionController::currentDataSource() const {
    return currentInfo().value(QStringLiteral("source")).toString();
}
bool CompetitionController::currentVerified() const {
    return currentInfo().value(QStringLiteral("verified")).toBool();
}

QVariantList CompetitionController::ruleSets() const {
    QVariantList out;
    for (const auto& set : rules::builtin_rule_sets()) {
        if (!set.qualification) {
            continue;
        }
        QVariantMap m;
        m[QStringLiteral("code")] = q(set.target.code);
        m[QStringLiteral("version")] = q(set.target.version);
        m[QStringLiteral("verified")] = set.target.verified;
        out.push_back(m);
    }
    return out;
}

QVariantList CompetitionController::athletes() const {
    QVariantList out;
    for (const auto& a : session::list_athletes(*db_)) {
        QVariantMap m;
        m[QStringLiteral("id")] = static_cast<qint64>(a.id);
        m[QStringLiteral("name")] = q(a.last_name) + QStringLiteral(", ") + q(a.first_name);
        out.push_back(m);
    }
    return out;
}

}  // namespace est::app
