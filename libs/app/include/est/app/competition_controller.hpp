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

public:
    CompetitionController(std::shared_ptr<data::Database> db, QString actor,
                          QObject* parent = nullptr);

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

signals:
    void competitionsChanged();
    void currentChanged();
    void athletesChanged();
    void rankingChanged();
    void lastErrorChanged();

private:
    bool fail(const QString& message);
    void clearError();
    [[nodiscard]] QVariantMap currentInfo() const;

    std::shared_ptr<data::Database> db_;
    QString actor_;
    qint64 current_ = 0;
    QVariantList ranking_;
    QString last_error_;
};

}  // namespace est::app
