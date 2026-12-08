#include "est/data/database.hpp"

#include "est/data/backup.hpp"

namespace est::data {
namespace {

std::string query_text(Connection& connection, const std::string& sql) {
    Statement stmt(connection, sql);
    if (!stmt.step()) {
        return {};
    }
    return stmt.column_text(0);
}

void configure(Connection& connection, bool in_memory) {
    connection.execute("PRAGMA foreign_keys = ON");
    if (query_text(connection, "PRAGMA foreign_keys") != "1") {
        throw SqliteError(1, "SQLite build does not support foreign keys");
    }
    connection.execute("PRAGMA busy_timeout = 5000");
    if (!in_memory) {
        const std::string mode = query_text(connection, "PRAGMA journal_mode = WAL");
        if (mode != "wal") {
            throw SqliteError(1, "could not enable WAL journal mode (got '" + mode + "')");
        }
    }
    // FULL: a committed shot survives power loss, at the cost of some write speed.
    connection.execute("PRAGMA synchronous = FULL");
}

}  // namespace

Database Database::open(const std::string& path, const DatabaseOptions& options,
                        const std::vector<Migration>& migrations) {
    const bool in_memory = path == ":memory:" || path.empty();
    // `path` is UTF-8; convert explicitly so non-ASCII Windows paths work.
    const bool existed =
        !in_memory && std::filesystem::exists(std::filesystem::path(
                          std::u8string(path.begin(), path.end())));

    Database db{Connection(in_memory ? ":memory:" : path)};
    configure(db.connection_, in_memory);

    if (existed && options.backup_directory &&
        pending_migration_count(db.connection_, migrations) > 0) {
        BackupManager backups(*options.backup_directory, options.backups_to_keep);
        db.pre_migration_backup_ = backups.create(db.connection_, "pre-migration");
    }
    db.report_ = migrate(db.connection_, migrations);
    return db;
}

int Database::schema_version() { return current_schema_version(connection_); }

std::vector<std::string> Database::check_integrity() { return data::check_integrity(connection_); }

std::vector<std::string> check_integrity(Connection& connection) {
    std::vector<std::string> problems;
    {
        Statement stmt(connection, "PRAGMA integrity_check");
        while (stmt.step()) {
            const std::string line = stmt.column_text(0);
            if (line != "ok") {
                problems.push_back("integrity: " + line);
            }
        }
    }
    {
        Statement stmt(connection, "PRAGMA foreign_key_check");
        while (stmt.step()) {
            problems.push_back("foreign key: table " + stmt.column_text(0) + " rowid " +
                               std::to_string(stmt.column_int64(1)) + " references missing " +
                               stmt.column_text(2));
        }
    }
    return problems;
}

Transaction::Transaction(Connection& connection) : connection_(connection) {
    connection_.execute("BEGIN IMMEDIATE");
}

Transaction::~Transaction() {
    if (!finished_) {
        try {
            connection_.execute("ROLLBACK");
        } catch (...) {
            // Destructors must not throw. SQLite rolls back automatically if the
            // transaction was already aborted by an error.
        }
    }
}

void Transaction::commit() {
    connection_.execute("COMMIT");
    finished_ = true;
}

}  // namespace est::data
