#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "est/data/sqlite.hpp"

namespace est::test {

/// A unique temporary directory, removed when the object is destroyed.
class TempDir {
public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

std::int64_t insert_athlete(data::Connection& c, std::string_view last_name = "Tester");
std::int64_t insert_session(data::Connection& c, std::int64_t athlete_id,
                            std::string_view data_source, std::string_view state = "RUNNING");
/// Inserts a valid shot; returns its id.
std::int64_t insert_shot(data::Connection& c, std::int64_t session_id, std::int64_t number,
                         std::string_view data_source);
std::int64_t count_rows(data::Connection& c, std::string_view table);

}  // namespace est::test
