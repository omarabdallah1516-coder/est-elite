#pragma once

#include <QString>

#include <vector>

#include "est/reports/report_data.hpp"
#include "est/scoring/target_spec.hpp"

namespace est::reports {

/// A4 PDF of one session: header (data source and rule-set status in red when not
/// real or not verified), the target with every counted shot, totals, series and
/// statistics, then the shot list. Returns false and sets `error` on failure.
bool write_session_pdf(const SessionReport& report, const scoring::TargetSpec& target,
                       const QString& path, QString* error = nullptr);

/// A4 PDF of result tables (qualification or final) under one header.
bool write_tables_pdf(const ReportHeader& header, const std::vector<Table>& tables,
                      const QString& path, QString* error = nullptr);

}  // namespace est::reports
