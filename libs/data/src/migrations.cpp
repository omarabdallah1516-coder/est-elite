#include "est/data/migrations.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>

#include "est/core/time.hpp"

namespace est::data {
namespace {

struct AppliedMigration {
    std::string name;
    std::string checksum;
};

void ensure_migration_table(Connection& connection) {
    connection.execute(
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "  version    INTEGER PRIMARY KEY,"
        "  name       TEXT NOT NULL,"
        "  checksum   TEXT NOT NULL,"
        "  applied_at TEXT NOT NULL"
        ") STRICT;");
}

std::map<int, AppliedMigration> load_applied(Connection& connection) {
    std::map<int, AppliedMigration> applied;
    Statement stmt(connection, "SELECT version, name, checksum FROM schema_migrations");
    while (stmt.step()) {
        applied.emplace(static_cast<int>(stmt.column_int64(0)),
                        AppliedMigration{stmt.column_text(1), stmt.column_text(2)});
    }
    return applied;
}

void validate_list(const std::vector<Migration>& migrations) {
    for (std::size_t i = 0; i < migrations.size(); ++i) {
        const int expected = static_cast<int>(i) + 1;
        if (migrations[i].version != expected) {
            throw MigrationError("migration list must be contiguous from 1; expected version " +
                                 std::to_string(expected) + " but found " +
                                 std::to_string(migrations[i].version));
        }
    }
}

/// Verifies applied history against the known list and returns pending migrations.
std::vector<const Migration*> verify_and_collect_pending(
    const std::map<int, AppliedMigration>& applied, const std::vector<Migration>& migrations) {
    validate_list(migrations);
    for (const auto& [version, record] : applied) {
        if (version < 1 || version > static_cast<int>(migrations.size())) {
            throw MigrationError(
                "database has schema version " + std::to_string(version) +
                ", which this application does not know. It was probably written by a newer "
                "version of EST ELITE; refusing to open it to avoid data loss.");
        }
        const Migration& known = migrations[static_cast<std::size_t>(version - 1)];
        if (record.checksum != migration_checksum(known.sql)) {
            throw MigrationError("applied migration " + std::to_string(version) + " (" +
                                 record.name +
                                 ") does not match the application's copy. Applied migrations "
                                 "must never be edited.");
        }
    }
    std::vector<const Migration*> pending;
    for (const Migration& migration : migrations) {
        if (!applied.contains(migration.version)) {
            pending.push_back(&migration);
        }
    }
    if (!pending.empty() && !applied.empty() && pending.front()->version < applied.rbegin()->first) {
        throw MigrationError("schema history has a gap before version " +
                             std::to_string(pending.front()->version));
    }
    return pending;
}

}  // namespace

std::string migration_checksum(std::string_view sql) {
    // FNV-1a 64-bit over the text with '\r' removed, so a Windows checkout with CRLF
    // line endings produces the same checksum as the LF original.
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const char c : sql) {
        if (c == '\r') {
            continue;
        }
        hash ^= static_cast<std::uint8_t>(c);
        hash *= 0x100000001b3ULL;
    }
    char buffer[17];
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

int current_schema_version(Connection& connection) {
    ensure_migration_table(connection);
    Statement stmt(connection, "SELECT COALESCE(MAX(version), 0) FROM schema_migrations");
    stmt.step();
    return static_cast<int>(stmt.column_int64(0));
}

int pending_migration_count(Connection& connection, const std::vector<Migration>& migrations) {
    ensure_migration_table(connection);
    return static_cast<int>(
        verify_and_collect_pending(load_applied(connection), migrations).size());
}

MigrationReport migrate(Connection& connection, const std::vector<Migration>& migrations) {
    ensure_migration_table(connection);
    MigrationReport report;
    report.from_version = current_schema_version(connection);
    const auto pending = verify_and_collect_pending(load_applied(connection), migrations);

    for (const Migration* migration : pending) {
        connection.execute("BEGIN IMMEDIATE");
        try {
            connection.execute(migration->sql);
            Statement record(connection,
                             "INSERT INTO schema_migrations(version, name, checksum, applied_at) "
                             "VALUES (?, ?, ?, ?)");
            record.bind(1, static_cast<std::int64_t>(migration->version))
                .bind(2, migration->name)
                .bind(3, migration_checksum(migration->sql))
                .bind(4, core::to_iso8601(core::UtcTimestamp::now()));
            record.run();
            connection.execute("PRAGMA user_version = " + std::to_string(migration->version));
            connection.execute("COMMIT");
        } catch (const std::exception& error) {
            connection.execute("ROLLBACK");
            throw MigrationError("migration " + std::to_string(migration->version) + " (" +
                                 std::string(migration->name) + ") failed and was rolled back: " +
                                 error.what());
        }
        report.applied.push_back(migration->version);
    }
    report.to_version = current_schema_version(connection);
    return report;
}

}  // namespace est::data
