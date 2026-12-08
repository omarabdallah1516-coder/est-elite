#include "est/data/backup.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <stdexcept>
#include <string>

#include "est/core/time.hpp"
#include "est/data/database.hpp"

namespace est::data {
namespace {

constexpr std::string_view kPrefix = "est-elite_";

std::string sanitize(std::string_view label) {
    std::string out;
    for (const char c : label) {
        const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9') || c == '-';
        out.push_back(safe ? c : '-');
    }
    return out.empty() ? "manual" : out;
}

std::string compact_timestamp() {
    // 2026-12-08T15:27:39.123456Z -> 20261208T152739123456Z (sorts chronologically).
    std::string iso = core::to_iso8601(core::UtcTimestamp::now());
    std::erase_if(iso, [](char c) { return c == '-' || c == ':' || c == '.'; });
    return iso;
}

/// SQLite expects UTF-8 file names; path::string() is the ANSI code page on Windows.
std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

}  // namespace

void backup_database(Connection& source, const std::filesystem::path& destination) {
    if (destination.has_parent_path()) {
        std::filesystem::create_directories(destination.parent_path());
    }
    std::filesystem::path partial = destination;
    partial += ".partial";
    std::filesystem::remove(partial);
    {
        Connection target(utf8(partial));
        sqlite3_backup* backup =
            sqlite3_backup_init(target.handle(), "main", source.handle(), "main");
        if (backup == nullptr) {
            throw SqliteError(sqlite3_errcode(target.handle()),
                              std::string("backup init failed: ") +
                                  sqlite3_errmsg(target.handle()));
        }
        const int step_rc = sqlite3_backup_step(backup, -1);
        const int finish_rc = sqlite3_backup_finish(backup);
        if (step_rc != SQLITE_DONE || finish_rc != SQLITE_OK) {
            throw SqliteError(step_rc != SQLITE_DONE ? step_rc : finish_rc,
                              std::string("backup failed: ") + sqlite3_errstr(step_rc));
        }
        // A backup is a single self-contained file, never a WAL database.
        target.execute("PRAGMA journal_mode = DELETE");
        const auto problems = check_integrity(target);
        if (!problems.empty()) {
            throw std::runtime_error("backup failed verification: " + problems.front());
        }
    }
    std::filesystem::rename(partial, destination);
}

BackupManager::BackupManager(std::filesystem::path directory, int keep_count)
    : directory_(std::move(directory)), keep_count_(std::max(1, keep_count)) {}

std::filesystem::path BackupManager::create(Connection& source, std::string_view label) {
    const auto path =
        directory_ / (std::string(kPrefix) + compact_timestamp() + "_" + sanitize(label) + ".db");
    backup_database(source, path);
    rotate();
    return path;
}

std::vector<std::filesystem::path> BackupManager::list() const {
    std::vector<std::filesystem::path> files;
    if (!std::filesystem::exists(directory_)) {
        return files;
    }
    for (const auto& entry : std::filesystem::directory_iterator(directory_)) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && name.starts_with(kPrefix) && name.ends_with(".db")) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

void BackupManager::rotate() {
    auto files = list();
    const auto keep = static_cast<std::size_t>(keep_count_);
    if (files.size() <= keep) {
        return;
    }
    for (std::size_t i = 0; i < files.size() - keep; ++i) {
        std::filesystem::remove(files[i]);
    }
}

}  // namespace est::data
