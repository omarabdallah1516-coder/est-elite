#include "est/data/database.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

#include "test_support.hpp"

using est::data::Database;
using est::data::Statement;
using est::data::Transaction;

namespace {

std::string pragma(est::data::Connection& c, const std::string& name) {
    Statement stmt(c, "PRAGMA " + name);
    stmt.step();
    return stmt.column_text(0);
}

}  // namespace

TEST(Database, NewFileIsMigratedToLatest) {
    est::test::TempDir dir;
    auto db = Database::open((dir.path() / "est.db").string());
    const int latest = static_cast<int>(est::data::builtin_migrations().size());
    EXPECT_EQ(db.schema_version(), latest);
    EXPECT_EQ(db.migration_report().from_version, 0);
    EXPECT_EQ(db.migration_report().to_version, latest);
    EXPECT_EQ(pragma(db.connection(), "user_version"), std::to_string(latest));
}

TEST(Database, DurabilityPragmasAreSet) {
    est::test::TempDir dir;
    auto db = Database::open((dir.path() / "est.db").string());
    EXPECT_EQ(pragma(db.connection(), "journal_mode"), "wal");
    EXPECT_EQ(pragma(db.connection(), "foreign_keys"), "1");
    EXPECT_EQ(pragma(db.connection(), "synchronous"), "2");  // FULL
}

TEST(Database, ReopeningAppliesNothing) {
    est::test::TempDir dir;
    const auto path = (dir.path() / "est.db").string();
    { auto first = Database::open(path); }
    auto second = Database::open(path);
    EXPECT_TRUE(second.migration_report().applied.empty());
    EXPECT_FALSE(second.pre_migration_backup().has_value());
}

TEST(Database, FreshDatabaseIsHealthy) {
    auto db = Database::open(":memory:");
    EXPECT_TRUE(db.check_integrity().empty());
}

TEST(Database, ForeignKeysAreEnforced) {
    auto db = Database::open(":memory:");
    try {
        est::test::insert_session(db.connection(), 999, "TEST_FIXTURE");
        FAIL() << "session for a missing athlete was accepted";
    } catch (const est::data::SqliteError& e) {
        EXPECT_TRUE(e.is_constraint_violation());
    }
}

TEST(Transaction, RollsBackWhenNotCommitted) {
    auto db = Database::open(":memory:");
    auto& c = db.connection();
    try {
        Transaction tx(c);
        est::test::insert_athlete(c);
        throw std::runtime_error("simulated failure mid-transaction");
    } catch (const std::runtime_error&) {
    }
    EXPECT_EQ(est::test::count_rows(c, "athletes"), 0);
}

TEST(Transaction, CommitPersists) {
    auto db = Database::open(":memory:");
    auto& c = db.connection();
    {
        Transaction tx(c);
        est::test::insert_athlete(c);
        tx.commit();
    }
    EXPECT_EQ(est::test::count_rows(c, "athletes"), 1);
}

TEST(Transaction, CommittedDataSurvivesReopen) {
    est::test::TempDir dir;
    const auto path = (dir.path() / "est.db").string();
    {
        auto db = Database::open(path);
        Transaction tx(db.connection());
        const auto athlete = est::test::insert_athlete(db.connection());
        const auto session = est::test::insert_session(db.connection(), athlete, "TEST_FIXTURE");
        est::test::insert_shot(db.connection(), session, 1, "TEST_FIXTURE");
        tx.commit();
    }
    auto reopened = Database::open(path);
    EXPECT_EQ(est::test::count_rows(reopened.connection(), "shots"), 1);
}
