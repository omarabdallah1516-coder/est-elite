#pragma once

#include <QString>

#include <functional>
#include <vector>

#include "est/reports/table.hpp"

namespace est::app::detail {

/// Writes a report in one format into `directory` (created if needed), named
/// `<stem>-<UTC date and time>`:
///   PDF  -> one .pdf through `write_pdf(path, error)`,
///   XLSX -> one workbook with a sheet per table,
///   CSV  -> one .csv per table (`<name>-<table>.csv`); the first file is returned.
/// Returns the written path, or an empty string with `error` set.
QString export_report(const QString& directory, const QString& stem, const QString& format,
                      const std::vector<reports::Table>& tables,
                      const std::function<bool(const QString&, QString*)>& write_pdf,
                      QString* error);

}  // namespace est::app::detail
