#include "est/data/backup.hpp"

#include <gtest/gtest.h>

#include "est/data/database.hpp"
#include "test_support.hpp"

using est::data::BackupManager;
using est::data::Database;

TEST(Backup, CopyContainsCommittedDataAndPassesIntegrityCheck) {
    est::test::TempDir dir;
    auto db = Database::open((dir.path() / "live.db").string());
    const auto athlete = est::test::insert_athlete(db.connection());
    const auto session = est::test::insert_session(db.connection(), athlete, "TEST_FIXTURE");
    est::test::insert_shot(db.connection(), session, 1, "TEST_FIXTURE");

    const auto copy_path = dir.path() / "copy.db";
    est::data::backup_database(db.connection(), copy_path);

    ASSERT_TRUE(std::filesystem::exists(copy_path));
    EXPECT_FALSE(std::filesystem::exists(copy_path.string() + ".partial"));
    est::data::Connection copy(copy_path.string());
    EXPECT_EQ(est::test::count_rows(copy, "shots"), 1);
    EXPECT_TRUE(est::data::check_integrity(copy).empty());
}

TEST(Backup, WorksFromInMemoryDatabase) {
    est::test::TempDir dir;
    auto db = Database::open(":memory:");
    est::test::insert_athlete(db.connection());
    est::data::backup_database(db.connection(), dir.path() / "nested" / "mem.db");
    est::data::Connection copy((dir.path() / "nested" / "mem.db").string());
    EXPECT_EQ(est::test::count_rows(copy, "athletes"), 1);
}

TEST(Backup, ManagerRotatesOldestBeyondKeepCount) {
    est::test::TempDir dir;
    auto db = Database::open(":memory:");
    BackupManager manager(dir.path(), 3);
    std::filesystem::path newest;
    for (int i = 0; i < 5; ++i) {
        newest = manager.create(db.connection(), "test run");
    }
    const auto files = manager.list();
    ASSERT_EQ(files.size(), 3U);
    EXPECT_EQ(files.back(), newest);
    EXPECT_NE(newest.filename().string().find("_test-run.db"), std::string::npos);
}

TEST(Backup, ManagerIgnoresUnrelatedFiles) {
    est::test::TempDir dir;
    { std::FILE* f = std::fopen((dir.path() / "notes.txt").string().c_str(), "w"); std::fclose(f); }
    auto db = Database::open(":memory:");
    BackupManager manager(dir.path(), 1);
    manager.create(db.connection(), "a");
    manager.create(db.connection(), "b");
    EXPECT_EQ(manager.list().size(), 1U);
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "notes.txt"));
}
