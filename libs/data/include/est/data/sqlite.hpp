#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace est::data {

/// Thrown for every SQLite failure. Carries the SQLite result code so callers can
/// distinguish constraint violations from I/O errors. Errors are never swallowed.
class SqliteError : public std::runtime_error {
public:
    SqliteError(int code, const std::string& message);
    [[nodiscard]] int code() const noexcept { return code_; }
    /// True for SQLITE_CONSTRAINT and its extended codes (also RAISE(ABORT) in triggers).
    [[nodiscard]] bool is_constraint_violation() const noexcept;

private:
    int code_;
};

/// Owning RAII wrapper around one sqlite3 connection.
class Connection {
public:
    /// Opens (creating if needed) a database file. ":memory:" opens an in-memory database.
    explicit Connection(const std::string& path);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&& other) noexcept;
    Connection& operator=(Connection&& other) noexcept;

    /// Runs one or more SQL statements that return no rows we need.
    void execute(std::string_view sql);

    [[nodiscard]] std::int64_t last_insert_rowid() const noexcept;
    [[nodiscard]] int changes() const noexcept;
    [[nodiscard]] sqlite3* handle() const noexcept { return db_; }

private:
    sqlite3* db_ = nullptr;
};

/// Owning RAII wrapper around a prepared statement. Bind indexes are 1-based,
/// column indexes are 0-based, matching SQLite.
class Statement {
public:
    Statement(Connection& connection, std::string_view sql);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(int index, std::int64_t value);
    Statement& bind(int index, double value);
    Statement& bind(int index, std::string_view value);
    Statement& bind_null(int index);
    Statement& bind_blob(int index, const std::vector<std::uint8_t>& bytes);

    /// Advances to the next row. Returns false when the statement is done.
    bool step();
    /// Steps a statement that must not return rows (INSERT/UPDATE/DELETE).
    void run();
    void reset();

    [[nodiscard]] bool is_null(int column) const;
    [[nodiscard]] std::int64_t column_int64(int column) const;
    [[nodiscard]] double column_double(int column) const;
    [[nodiscard]] std::string column_text(int column) const;
    [[nodiscard]] std::vector<std::uint8_t> column_blob(int column) const;

private:
    void check_bind(int rc);
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

}  // namespace est::data
