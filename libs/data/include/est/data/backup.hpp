#pragma once

#include <filesystem>
#include <string_view>
#include <vector>

#include "est/data/sqlite.hpp"

namespace est::data {

/// Copies a live database to `destination` with the SQLite online backup API, then
/// re-opens the copy and runs an integrity check. The copy is written to a temporary
/// name first and renamed only after verification, so a failed backup never leaves a
/// file that looks valid. Throws on any failure.
void backup_database(Connection& source, const std::filesystem::path& destination);

/// Timestamped, verified, rotated backups in one directory.
class BackupManager {
public:
    BackupManager(std::filesystem::path directory, int keep_count);

    /// Creates est-elite_<UTC timestamp>_<label>.db and removes the oldest backups
    /// beyond keep_count. Returns the new file's path.
    std::filesystem::path create(Connection& source, std::string_view label);

    /// Backups in this directory, oldest first.
    [[nodiscard]] std::vector<std::filesystem::path> list() const;

private:
    void rotate();
    std::filesystem::path directory_;
    int keep_count_;
};

}  // namespace est::data
