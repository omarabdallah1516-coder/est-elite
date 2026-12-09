#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>

#include "est/data/database.hpp"

namespace est::app {

/// Competition screen and live results, exposed to QML: competitions, entries
/// (relay / firing point) and the qualification ranking with referee corrections and the
/// rule set's tie-breaks. Holds no UI code; tested headless.
class CompetitionController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList competitions READ competitions NOTIFY competitionsChanged)
    Q_PROPERTY(qint64 currentId READ currentId NOTIFY currentChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY currentChanged)
    Q_PROPERTY(QString currentRuleSet READ currentRuleSet NOTIFY currentChanged)
    Q_PROPERTY(QString currentDataSource READ currentDataSource NOTIFY currentChanged)
    Q_PROPERTY(bool currentVerified READ currentVerified NOTIFY currentChanged)
    Q_PROPERTY(QVariantList ruleSets READ ruleSets CONSTANT)
    Q_PROPERTY(QVariantList athletes READ athletes NOTIFY athletesChanged)
    Q_PROPERTY(QVariantList ranking READ ranking NOTIFY rankingChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(bool hasFinal READ hasFinal NOTIFY finalChanged)
    Q_PROPERTY(QString finalStatus READ finalStatus NOTIFY finalChanged)
    Q_PROPERTY(int finalStageShot READ finalStageShot NOTIFY finalChanged)
    Q_PROPERTY(QString finalFormatText READ finalFormatText NOTIFY finalChanged)
    /// Finalists: name, athleteId, sessionId, state, startPosition, qualificationRank,
    /// shots, total, lastShot, place (or undefined), eliminatedAfter, excess, tied.
    Q_PROPERTY(QVariantList finalStandings READ finalStandings NOTIFY finalChanged)
    Q_PROPERTY(QString lastExport READ lastExport NOTIFY lastExportChanged)
    Q_PROPERTY(QString reportsFolderUrl READ reportsFolderUrl CONSTANT)

public:
    CompetitionController(std::shared_ptr<data::Database> db, QString actor,
                          QString reports_directory = {}, QObject* parent = nullptr);

    /// Writes the qualification (stage QUALIFICATION) or final (FINAL) results of the
    /// current competition: format PDF, XLSX or CSV. Returns the path or empty.
    Q_INVOKABLE QString exportResults(const QString& stage, const QString& format);

    /// data_source: REAL_HARDWARE or SIMULATION. Selects the new competition.
    Q_INVOKABLE qint64 createCompetition(const QString& name, const QString& venue,
                                         const QString& rule_set_code,
                                         const QString& rule_set_version,
                                         const QString& data_source);
    Q_INVOKABLE bool selectCompetition(qint64 id);
    Q_INVOKABLE qint64 createAthlete(const QString& first_name, const QString& last_name,
                                     const QString& code);
    Q_INVOKABLE qint64 addEntry(qint64 athlete_id, int relay, int firing_point,
                                const QString& bib);
    /// Recomputes the ranking (called when any station stores or corrects a shot).
    Q_INVOKABLE void refresh();
    /// Creates the final of the current competition from its qualification ranking.
    Q_INVOKABLE bool createFinal();
    /// Records which tied athlete is eliminated after the shoot-off at the current tie.
    Q_INVOKABLE bool recordFinalDecision(qint64 athlete_id, const QString& referee,
                                         const QString& reason);
    void refreshAthletes() { emit athletesChanged(); }

    [[nodiscard]] QVariantList competitions() const;
    [[nodiscard]] qint64 currentId() const noexcept { return current_; }
    [[nodiscard]] QString currentName() const;
    [[nodiscard]] QString currentRuleSet() const;
    [[nodiscard]] QString currentDataSource() const;
    [[nodiscard]] bool currentVerified() const;
    [[nodiscard]] QVariantList ruleSets() const;
    [[nodiscard]] QVariantList athletes() const;
    [[nodiscard]] QVariantList ranking() const { return ranking_; }
    [[nodiscard]] QString lastError() const { return last_error_; }
    [[nodiscard]] bool hasFinal() const noexcept { return final_id_ != 0; }
    [[nodiscard]] QString finalStatus() const { return final_status_; }
    [[nodiscard]] int finalStageShot() const noexcept { return final_stage_shot_; }
    [[nodiscard]] QString finalFormatText() const { return final_format_text_; }
    [[nodiscard]] QVariantList finalStandings() const { return final_standings_; }
    [[nodiscard]] QString lastExport() const { return last_export_; }
    [[nodiscard]] QString reportsFolderUrl() const;

signals:
    void competitionsChanged();
    void currentChanged();
    void athletesChanged();
    void rankingChanged();
    void lastErrorChanged();
    void finalChanged();
    void lastExportChanged();

private:
    bool fail(const QString& message);
    void clearError();
    [[nodiscard]] QVariantMap currentInfo() const;

    std::shared_ptr<data::Database> db_;
    QString actor_;
    QString reports_directory_;
    QString last_export_;
    qint64 current_ = 0;
    void refreshFinal();

    QVariantList ranking_;
    qint64 final_id_ = 0;
    QString final_status_;
    int final_stage_shot_ = 0;
    QString final_format_text_;
    QVariantList final_standings_;
    QString last_error_;
};

}  // namespace est::app
