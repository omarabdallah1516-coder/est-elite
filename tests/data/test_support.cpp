#include "test_support.hpp"

#include <atomic>
#include <random>

namespace est::test {

TempDir::TempDir() {
    static std::atomic<int> counter{0};
    std::random_device rd;
    path_ = std::filesystem::temp_directory_path() /
            ("est-elite-test-" + std::to_string(rd()) + "-" + std::to_string(counter++));
    std::filesystem::create_directories(path_);
}

TempDir::~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

std::int64_t insert_athlete(data::Connection& c, std::string_view last_name) {
    data::Statement stmt(c,
                         "INSERT INTO athletes(first_name, last_name, discipline, created_at, "
                         "updated_at) VALUES ('Test', ?, 'AIR_PISTOL_10M', "
                         "'2026-12-08T00:00:00.000000Z', '2026-12-08T00:00:00.000000Z')");
    stmt.bind(1, last_name).run();
    return c.last_insert_rowid();
}

std::int64_t insert_session(data::Connection& c, std::int64_t athlete_id,
                            std::string_view data_source, std::string_view state) {
    data::Statement stmt(c,
                         "INSERT INTO sessions(kind, discipline, athlete_id, data_source, state, "
                         "created_at) VALUES ('TRAINING', 'AIR_PISTOL_10M', ?, ?, ?, "
                         "'2026-12-08T00:00:00.000000Z')");
    stmt.bind(1, athlete_id).bind(2, data_source).bind(3, state).run();
    return c.last_insert_rowid();
}

std::int64_t insert_shot(data::Connection& c, std::int64_t session_id, std::int64_t number,
                         std::string_view data_source) {
    data::Statement stmt(c,
                         "INSERT INTO shots(session_id, shot_number, series_number, x_mm, y_mm, "
                         "decimal_tenths, integer_score, inner_ten, shot_at, data_source, "
                         "validation_status) VALUES (?, ?, 1, 1.5, -2.0, 105, 10, 0, "
                         "'2026-12-08T10:00:00.000000Z', ?, 'VALID')");
    stmt.bind(1, session_id).bind(2, number).bind(3, data_source).run();
    return c.last_insert_rowid();
}

std::int64_t count_rows(data::Connection& c, std::string_view table) {
    data::Statement stmt(c, "SELECT COUNT(*) FROM " + std::string(table));
    stmt.step();
    return stmt.column_int64(0);
}

}  // namespace est::test
