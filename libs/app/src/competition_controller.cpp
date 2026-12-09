#include "est/app/competition_controller.hpp"

#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <exception>

#include "est/reports/pdf.hpp"
#include "est/reports/report_data.hpp"
#include "est/rules/rule_set.hpp"
#include "report_export.hpp"
#include "est/session/athletes.hpp"
#include "est/session/competition.hpp"
#include "est/session/final.hpp"

namespace est::app {
namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

CompetitionController::CompetitionController(std::shared_ptr<data::Database> db, QString actor,
                                             QString reports_directory, QObject* parent)
    : QObject(parent),
      db_(std::move(db)),
      actor_(std::move(actor)),
      reports_directory_(std::move(reports_directory)) {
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
    refreshFinal();
}

void CompetitionController::refreshFinal() {
    final_id_ = 0;
    final_status_.clear();
    final_stage_shot_ = 0;
    final_format_text_.clear();
    final_standings_.clear();
    if (current_ != 0) {
        try {
            if (const auto id = session::final_for_competition(*db_, current_)) {
                const session::FinalStandings st = session::final_standings(*db_, *id);
                final_id_ = *id;
                final_status_ = QString::fromUtf8(session::to_string(st.status).data());
                final_stage_shot_ = st.stage_shot;
                QStringList series;
                for (int n : st.format.opening_series) {
                    series.push_back(QString::number(n));
                }
                final_format_text_ =
                    QStringLiteral("%1 finalists · series of %2 shots (%3 s) · then single "
                                   "shots (%4 s) · eliminations from shot %5, every %6 shots · "
                                   "%7 shots")
                        .arg(st.format.finalists)
                        .arg(series.join(QStringLiteral(" + ")))
                        .arg(st.format.series_time_s)
                        .arg(st.format.single_shot_time_s)
                        .arg(st.format.first_elimination_after)
                        .arg(st.format.eliminate_every)
                        .arg(st.format.shots);
                for (const session::Finalist& f : st.finalists) {
                    QVariantMap m;
                    m[QStringLiteral("athleteId")] = static_cast<qint64>(f.athlete_id);
                    m[QStringLiteral("name")] = q(f.name);
                    m[QStringLiteral("sessionId")] = static_cast<qint64>(f.session_id);
                    m[QStringLiteral("state")] = q(f.session_state);
                    m[QStringLiteral("startPosition")] = f.start_position;
                    m[QStringLiteral("qualificationRank")] = f.qualification_rank;
                    m[QStringLiteral("shots")] = static_cast<int>(f.shots.size());
                    m[QStringLiteral("total")] =
                        QStringLiteral("%1.%2").arg(f.total / 10).arg(f.total % 10);
                    m[QStringLiteral("lastShot")] =
                        f.shots.empty() ? QString()
                                        : QStringLiteral("%1.%2")
                                              .arg(f.shots.back() / 10)
                                              .arg(f.shots.back() % 10);
                    m[QStringLiteral("place")] = f.place ? QVariant(*f.place) : QVariant();
                    m[QStringLiteral("eliminatedAfter")] =
                        f.eliminated_after ? *f.eliminated_after : 0;
                    m[QStringLiteral("excess")] = f.excess_shots;
                    m[QStringLiteral("tied")] =
                        std::find(st.tied_athletes.begin(), st.tied_athletes.end(),
                                  f.athlete_id) != st.tied_athletes.end();
                    final_standings_.push_back(m);
                }
            }
        } catch (const std::exception& e) {
            fail(QString::fromUtf8(e.what()));
        }
    }
    emit finalChanged();
}

bool CompetitionController::createFinal() {
    clearError();
    if (current_ == 0) {
        return fail(QStringLiteral("create or choose a competition first"));
    }
    try {
        (void)session::create_final(*db_, current_, actor_.toStdString());
    } catch (const std::exception& e) {
        return fail(QString::fromUtf8(e.what()));
    }
    refreshFinal();
    return true;
}

bool CompetitionController::recordFinalDecision(qint64 athlete_id, const QString& referee,
                                                const QString& reason) {
    clearError();
    if (final_id_ == 0) {
        return fail(QStringLiteral("this competition has no final"));
    }
    try {
        (void)session::record_final_decision(*db_, final_id_, final_stage_shot_, athlete_id,
                                             referee.trimmed().toStdString(),
                                             reason.trimmed().toStdString());
    } catch (const std::exception& e) {
        return fail(QString::fromUtf8(e.what()));
    }
    refreshFinal();
    return true;
}

QString CompetitionController::exportResults(const QString& stage, const QString& format) {
    clearError();
    if (current_ == 0) {
        fail(QStringLiteral("create or choose a competition first"));
        return {};
    }
    QString error;
    QString path;
    try {
        reports::ReportHeader header;
        std::vector<reports::Table> tables;
        std::string name;
        if (stage == QStringLiteral("QUALIFICATION")) {
            const auto r = reports::qualification_report(*db_, current_);
            header = r.header;
            name = r.competition;
            tables = {reports::header_table(r.header, {{"Competition", r.competition}}),
                      reports::qualification_table(r)};
        } else if (stage == QStringLiteral("FINAL")) {
            const auto r = reports::final_report(*db_, current_);
            header = r.header;
            name = r.competition;
            tables = {reports::header_table(r.header, {{"Competition", r.competition}}),
                      reports::final_table(r)};
        } else {
            fail(QStringLiteral("unknown stage %1").arg(stage));
            return {};
        }
        header.title += " - " + name;
        path = detail::export_report(
            reports_directory_, q(name) + QLatin1Char('-') + stage.toLower(), format, tables,
            [&](const QString& p, QString* e) {
                return reports::write_tables_pdf(
                    header, std::vector<reports::Table>(tables.begin() + 1, tables.end()), p, e);
            },
            &error);
    } catch (const std::exception& e) {
        error = QString::fromUtf8(e.what());
    }
    if (path.isEmpty()) {
        fail(error);
        return {};
    }
    last_export_ = path;
    emit lastExportChanged();
    return path;
}

QString CompetitionController::reportsFolderUrl() const {
    return QUrl::fromLocalFile(reports_directory_).toString();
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
