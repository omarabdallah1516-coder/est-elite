// Verifies the integrity rules that the database enforces on its own.
#include <gtest/gtest.h>

#include "est/data/database.hpp"
#include "test_support.hpp"

using est::data::Database;
using est::data::SqliteError;
using est::data::Statement;

namespace {

class Schema : public ::testing::Test {
protected:
    Database db = Database::open(":memory:");
    est::data::Connection& c = db.connection();

    void expect_rejected(const std::string& sql) {
        try {
            c.execute(sql);
            FAIL() << "statement was accepted: " << sql;
        } catch (const SqliteError& e) {
            EXPECT_TRUE(e.is_constraint_violation()) << e.what();
        }
    }
};

}  // namespace

TEST_F(Schema, ShotMustHaveSameDataSourceAsSession) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "REAL_HARDWARE");
    EXPECT_THROW(est::test::insert_shot(c, session, 1, "SIMULATION"), SqliteError);
    EXPECT_NO_THROW(est::test::insert_shot(c, session, 1, "REAL_HARDWARE"));
}

TEST_F(Schema, UnknownDataSourceIsRejected) {
    const auto athlete = est::test::insert_athlete(c);
    EXPECT_THROW(est::test::insert_session(c, athlete, "MADE_UP"), SqliteError);
}

TEST_F(Schema, ShotsAreImmutableAndCannotBeDeleted) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE");
    const auto shot = est::test::insert_shot(c, session, 1, "TEST_FIXTURE");
    expect_rejected("UPDATE shots SET decimal_tenths = 109 WHERE id = " + std::to_string(shot));
    expect_rejected("DELETE FROM shots WHERE id = " + std::to_string(shot));
}

TEST_F(Schema, CompletedSessionAcceptsNoShotsAndCannotReopen) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE", "COMPLETED");
    EXPECT_THROW(est::test::insert_shot(c, session, 1, "TEST_FIXTURE"), SqliteError);
    expect_rejected("UPDATE sessions SET state = 'RUNNING' WHERE id = " + std::to_string(session));
}

TEST_F(Schema, SessionDataSourceCannotChange) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "SIMULATION");
    expect_rejected("UPDATE sessions SET data_source = 'REAL_HARDWARE' WHERE id = " +
                    std::to_string(session));
}

TEST_F(Schema, DuplicateShotNumberInSessionIsRejected) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE");
    est::test::insert_shot(c, session, 1, "TEST_FIXTURE");
    EXPECT_THROW(est::test::insert_shot(c, session, 1, "TEST_FIXTURE"), SqliteError);
}

TEST_F(Schema, ScoreRangesAreChecked) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE");
    const std::string prefix =
        "INSERT INTO shots(session_id, shot_number, series_number, x_mm, y_mm, decimal_tenths, "
        "integer_score, shot_at, data_source, validation_status) VALUES (" +
        std::to_string(session) + ", ";
    expect_rejected(prefix + "1, 1, 0, 0, 110, 10, 't', 'TEST_FIXTURE', 'VALID')");  // > 10.9
    expect_rejected(prefix + "2, 1, 0, 0, 105, 11, 't', 'TEST_FIXTURE', 'VALID')");  // int > 10
    expect_rejected(prefix + "3, 1, 0, NULL, 105, 10, 't', 'TEST_FIXTURE', 'VALID')");  // half xy
    expect_rejected(prefix + "4, 1, NULL, NULL, NULL, NULL, 't', 'TEST_FIXTURE', 'VALID')");
}

TEST_F(Schema, InvalidShotMayLackCoordinatesButIsKept) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE");
    c.execute("INSERT INTO shots(session_id, shot_number, series_number, shot_at, data_source, "
              "validation_status) VALUES (" + std::to_string(session) +
              ", 1, 1, 't', 'TEST_FIXTURE', 'INVALID')");
    EXPECT_EQ(est::test::count_rows(c, "shots"), 1);
}

TEST_F(Schema, RawEventsAreUniquePerDeviceSequenceAndImmutable) {
    c.execute("INSERT INTO devices(hardware_id, kind, first_seen_at, last_seen_at) "
              "VALUES ('esp32-aa', 'ACOUSTIC_TARGET', 't', 't')");
    const std::string insert =
        "INSERT INTO raw_shot_events(device_id, device_seq, received_at, payload_format, payload) "
        "VALUES (1, 42, 't', 'test', x'00ff')";
    c.execute(insert);
    expect_rejected(insert);  // duplicate delivery of the same packet
    expect_rejected("UPDATE raw_shot_events SET payload = x'01'");
    expect_rejected("DELETE FROM raw_shot_events");
}

TEST_F(Schema, CorrectionsAndAuditAreAppendOnly) {
    const auto athlete = est::test::insert_athlete(c);
    const auto session = est::test::insert_session(c, athlete, "TEST_FIXTURE");
    const auto shot = est::test::insert_shot(c, session, 1, "TEST_FIXTURE");
    c.execute("INSERT INTO shot_corrections(shot_id, corrected_at, operator, reason, "
              "new_decimal_tenths) VALUES (" + std::to_string(shot) +
              ", 't', 'range officer', 'scoring review', 104)");
    expect_rejected("UPDATE shot_corrections SET reason = 'x'");
    expect_rejected("DELETE FROM shot_corrections");
    expect_rejected("INSERT INTO shot_corrections(shot_id, corrected_at, operator, reason) "
                    "VALUES (" + std::to_string(shot) + ", 't', 'ro', '')");  // reason required

    c.execute("INSERT INTO audit_log(at, actor, action, entity) VALUES ('t', 'u', 'a', 'e')");
    expect_rejected("UPDATE audit_log SET actor = 'x'");
    expect_rejected("DELETE FROM audit_log");
}

TEST_F(Schema, RuleSetsRequireCitationAndValidJson) {
    expect_rejected("INSERT INTO rule_sets(code, version, discipline, source_citation, "
                    "content_json, created_at) VALUES ('ap', '1', 'AIR_PISTOL_10M', '', '{}', 't')");
    expect_rejected("INSERT INTO rule_sets(code, version, discipline, source_citation, "
                    "content_json, created_at) VALUES ('ap', '1', 'AIR_PISTOL_10M', 'ISSF', "
                    "'not json', 't')");
}
