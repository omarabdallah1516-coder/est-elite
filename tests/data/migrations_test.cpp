#include "est/data/migrations.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "est/data/database.hpp"
#include "test_support.hpp"

using est::data::Connection;
using est::data::Migration;
using est::data::MigrationError;

namespace {

const std::vector<Migration> kTwo = {
    {1, "create_a", "CREATE TABLE a (id INTEGER PRIMARY KEY);"},
    {2, "create_b", "CREATE TABLE b (id INTEGER PRIMARY KEY);"},
};

bool table_exists(Connection& c, const std::string& name) {
    est::data::Statement stmt(c, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
    stmt.bind(1, name);
    return stmt.step();
}

}  // namespace

TEST(Migrations, BuiltinListIsContiguousAndNamed) {
    const auto& list = est::data::builtin_migrations();
    ASSERT_FALSE(list.empty());
    for (std::size_t i = 0; i < list.size(); ++i) {
        EXPECT_EQ(list[i].version, static_cast<int>(i) + 1);
        EXPECT_FALSE(list[i].name.empty());
        EXPECT_FALSE(list[i].sql.empty());
    }
}

TEST(Migrations, AppliesInOrderAndRecordsHistory) {
    Connection c(":memory:");
    const auto report = est::data::migrate(c, kTwo);
    EXPECT_EQ(report.from_version, 0);
    EXPECT_EQ(report.to_version, 2);
    EXPECT_EQ(report.applied, (std::vector<int>{1, 2}));
    EXPECT_TRUE(table_exists(c, "a"));
    EXPECT_TRUE(table_exists(c, "b"));
}

TEST(Migrations, IncrementalUpgradeAppliesOnlyNewOnes) {
    Connection c(":memory:");
    est::data::migrate(c, {kTwo[0]});
    const auto report = est::data::migrate(c, kTwo);
    EXPECT_EQ(report.from_version, 1);
    EXPECT_EQ(report.applied, (std::vector<int>{2}));
}

TEST(Migrations, FailedMigrationIsRolledBackCompletely) {
    Connection c(":memory:");
    const std::vector<Migration> broken = {
        kTwo[0],
        {2, "half_broken", "CREATE TABLE c (id INTEGER); THIS IS NOT SQL;"},
    };
    EXPECT_THROW(est::data::migrate(c, broken), MigrationError);
    EXPECT_EQ(est::data::current_schema_version(c), 1);
    EXPECT_FALSE(table_exists(c, "c"));  // the partial statement did not survive
}

TEST(Migrations, EditedAppliedMigrationIsRefused) {
    Connection c(":memory:");
    est::data::migrate(c, kTwo);
    const std::vector<Migration> edited = {
        {1, "create_a", "CREATE TABLE a (id INTEGER PRIMARY KEY, extra TEXT);"},
        kTwo[1],
    };
    EXPECT_THROW(est::data::migrate(c, edited), MigrationError);
}

TEST(Migrations, DatabaseFromNewerVersionIsRefused) {
    Connection c(":memory:");
    est::data::migrate(c, kTwo);
    EXPECT_THROW(est::data::migrate(c, {kTwo[0]}), MigrationError);
}

TEST(Migrations, NonContiguousListIsRejected) {
    Connection c(":memory:");
    const std::vector<Migration> gap = {kTwo[0], {3, "skip", "SELECT 1;"}};
    EXPECT_THROW(est::data::migrate(c, gap), MigrationError);
}

TEST(Migrations, ChecksumIgnoresLineEndings) {
    EXPECT_EQ(est::data::migration_checksum("A;\nB;\n"),
              est::data::migration_checksum("A;\r\nB;\r\n"));
    EXPECT_NE(est::data::migration_checksum("A;"), est::data::migration_checksum("B;"));
}

TEST(Migrations, ExistingDatabaseIsBackedUpBeforeUpgrade) {
    est::test::TempDir dir;
    const auto db_path = (dir.path() / "est.db").string();
    est::data::DatabaseOptions options;
    options.backup_directory = dir.path() / "backups";
    {
        auto v1 = est::data::Database::open(db_path, options, {kTwo[0]});
        EXPECT_FALSE(v1.pre_migration_backup().has_value());  // new file: nothing to protect
    }
    auto v2 = est::data::Database::open(db_path, options, kTwo);
    ASSERT_TRUE(v2.pre_migration_backup().has_value());
    Connection backup(v2.pre_migration_backup()->string());
    EXPECT_EQ(est::data::current_schema_version(backup), 1);
}
