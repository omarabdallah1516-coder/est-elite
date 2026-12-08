#pragma once

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "est/data/sqlite.hpp"

namespace est::data {

/// One forward-only schema migration. Applied migrations must never be edited:
/// their checksum is stored and verified on every start.
struct Migration {
    int version;
    std::string_view name;
    std::string_view sql;
};

/// Migrations compiled into the application from libs/data/migrations/*.sql.
const std::vector<Migration>& builtin_migrations();

class MigrationError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct MigrationReport {
    int from_version = 0;
    int to_version = 0;
    std::vector<int> applied;
};

/// Checksum of a migration's SQL, independent of CRLF/LF line endings.
[[nodiscard]] std::string migration_checksum(std::string_view sql);

/// Highest version recorded in schema_migrations (0 for a new database).
[[nodiscard]] int current_schema_version(Connection& connection);

/// Number of known migrations not yet applied. Throws MigrationError if the database
/// is inconsistent with the known list (edited, unknown or newer migrations).
[[nodiscard]] int pending_migration_count(Connection& connection,
                                          const std::vector<Migration>& migrations);

/// Applies every pending migration, each in its own transaction.
/// Refuses to run if an applied migration was edited, or if the database was written by a
/// newer application version. On failure the failing migration is rolled back completely.
MigrationReport migrate(Connection& connection, const std::vector<Migration>& migrations);

}  // namespace est::data
