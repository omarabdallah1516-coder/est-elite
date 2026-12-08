#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "est/data/migrations.hpp"
#include "est/data/sqlite.hpp"

namespace est::data {

struct DatabaseOptions {
    /// When set, an existing database is backed up here before any migration is applied.
    std::optional<std::filesystem::path> backup_directory;
    /// Number of automatic backups to keep in backup_directory.
    int backups_to_keep = 20;
};

/// The application's database: one SQLite connection configured for durability
/// (WAL journal, synchronous=FULL, foreign keys enforced) and migrated to the latest schema.
class Database {
public:
    /// Opens or creates the database at the UTF-8 `path` (":memory:" for tests) and migrates it.
    static Database open(const std::string& path, const DatabaseOptions& options = {},
                         const std::vector<Migration>& migrations = builtin_migrations());

    [[nodiscard]] Connection& connection() noexcept { return connection_; }
    [[nodiscard]] int schema_version();
    [[nodiscard]] const MigrationReport& migration_report() const noexcept { return report_; }
    [[nodiscard]] const std::optional<std::filesystem::path>& pre_migration_backup() const noexcept {
        return pre_migration_backup_;
    }

    /// Runs PRAGMA integrity_check and foreign_key_check. Returns problems; empty means healthy.
    [[nodiscard]] std::vector<std::string> check_integrity();

private:
    explicit Database(Connection connection) : connection_(std::move(connection)) {}
    Connection connection_;
    MigrationReport report_;
    std::optional<std::filesystem::path> pre_migration_backup_;
};

/// RAII write transaction (BEGIN IMMEDIATE). Rolls back unless commit() is called,
/// so an exception can never leave half-written data behind.
class Transaction {
public:
    explicit Transaction(Connection& connection);
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit();

private:
    Connection& connection_;
    bool finished_ = false;
};

/// Integrity problems for any open connection (used for backup verification too).
[[nodiscard]] std::vector<std::string> check_integrity(Connection& connection);

}  // namespace est::data
