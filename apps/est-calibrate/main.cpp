// est-calibrate: target calibration from reference shots.
//
//   est-calibrate fit --session ID --reference FILE.csv [--database FILE]
//                     [--timing-sigma US] [--half-side MM] [--store --actor NAME]
//                     [--notes TEXT]
//       Fits the sensor positions and channel delays of the target that recorded the
//       session, from its raw arrival times and independently measured positions
//       ("shot,x_mm,y_mm"). Prints the result; stores it only with --store and only when
//       it has no problems. Exit code 3 when the calibration is not acceptable.
//   est-calibrate list [--database FILE]
//       Lists stored profiles, newest first.
//
// Without --database the desktop application's own database is used.

#include <QCoreApplication>
#include <QStandardPaths>

#include <cmath>
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <exception>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "est/calibration/profile.hpp"
#include "est/rules/rule_set.hpp"
#include "est/validation/accuracy.hpp"

namespace {

std::string num(double v, int decimals = 3) {
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(decimals);
    s << v;
    return s.str();
}

std::string default_database() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return (dir + QStringLiteral("/est-elite.db")).toStdString();
}

int usage() {
    std::cerr << "usage: est-calibrate fit --session ID --reference FILE.csv [--database FILE]\n"
                 "                         [--timing-sigma US] [--half-side MM]\n"
                 "                         [--store --actor NAME] [--notes TEXT]\n"
                 "       est-calibrate list [--database FILE]\n";
    return 2;
}

void print_report(const est::calibration::FitReport& r, const est::locate::SensorLayout& nominal) {
    const auto& p = r.profile;
    std::cout << "# Calibration of target " << p.device_name << " from session "
              << p.source_session_id << "\n\n"
              << "Data source: " << p.data_source << "\n\n";
    if (p.data_source != "REAL_HARDWARE") {
        std::cout << "**This session is " << p.data_source
                  << " data: the profile describes no real target.**\n\n";
    }
    std::cout << "Reference shots used: " << p.reference_shots << '\n';
    if (!r.missing_shots.empty()) {
        std::cout << "In the reference but not recorded:";
        for (int n : r.missing_shots) {
            std::cout << ' ' << n;
        }
        std::cout << '\n';
    }
    if (!p.layout.positions.empty()) {
        std::cout << "\n| Sensor | Nominal x, y (mm) | Fitted x, y (mm) | Shift (mm) | "
                     "Position 1σ (mm) | Delay (µs) | Delay 1σ (µs) |\n"
                     "| --- | --- | --- | --- | --- | --- | --- |\n";
        for (std::size_t i = 0; i < p.layout.positions.size(); ++i) {
            const auto& n = nominal.positions[i];
            const auto& f = p.layout.positions[i];
            std::cout << "| " << i + 1 << " | " << num(n.x_mm, 2) << ", " << num(n.y_mm, 2)
                      << " | " << num(f.x_mm) << ", " << num(f.y_mm) << " | "
                      << num(std::hypot(f.x_mm - n.x_mm, f.y_mm - n.y_mm)) << " | "
                      << (i < p.position_sigma_mm.size() ? num(p.position_sigma_mm[i]) : "-")
                      << " | " << num(p.layout.channel_delay_us[i]) << " | "
                      << (i < p.delay_sigma_us.size() ? num(p.delay_sigma_us[i]) : "-")
                      << " |\n";
        }
        std::cout << "\nFit residual: " << num(p.residual_rms_us) << " µs RMS (assumed timing "
                  << "noise " << num(p.timing_sigma_us) << " µs)\n";
    }
    if (!r.shots.empty()) {
        std::cout << "\nLeave-one-out check (each shot located with a fit made without it):\n"
                  << "RMS " << num(p.holdout_error_rms_mm) << " mm, p95 "
                  << num(p.holdout_error_p95_mm) << " mm, max " << num(p.holdout_error_max_mm)
                  << " mm\n"
                  << "Uncertainty added to every shot: " << num(p.model_sigma_mm) << " mm (1σ)\n\n";
        for (const char* code : {"ISSF_10M_AIR_PISTOL", "ISSF_10M_AIR_RIFLE"}) {
            const auto& target = est::rules::find_builtin(code, "2023.3").target;
            const double need = est::validation::issf_accuracy_requirement_mm(target);
            std::cout << "- " << code << ": requirement " << num(need) << " mm -> p95 "
                      << (p.holdout_error_p95_mm <= need ? "within" : "NOT within")
                      << " (only " << p.reference_shots
                      << " shots; repeat with more for a firm figure)\n";
        }
    }
    if (r.problems.empty()) {
        std::cout << "\nNo problems found.\n";
    } else {
        std::cout << "\n## Problems (the profile must not be used)\n\n";
        for (const auto& problem : r.problems) {
            std::cout << "- " << problem << '\n';
        }
    }
}

int fit(const std::vector<std::string>& args) {
    const auto value = [&](const std::string& flag) -> std::string {
        for (std::size_t i = 1; i + 1 < args.size(); ++i) {
            if (args[i] == flag) {
                return args[i + 1];
            }
        }
        return {};
    };
    const auto has = [&](const std::string& flag) {
        for (std::size_t i = 1; i < args.size(); ++i) {
            if (args[i] == flag) {
                return true;
            }
        }
        return false;
    };
    const std::string session = value("--session");
    const std::string ref_path = value("--reference");
    if (session.empty() || ref_path.empty()) {
        return usage();
    }
    const bool store = has("--store");
    const std::string actor = value("--actor");
    if (store && actor.empty()) {
        std::cerr << "--store needs --actor NAME (recorded in the audit log)\n";
        return 2;
    }
    std::ifstream in(ref_path, std::ios::binary);
    if (!in) {
        std::cerr << "cannot read " << ref_path << '\n';
        return 2;
    }
    std::stringstream text;
    text << in.rdbuf();
    const auto reference = est::validation::parse_reference_csv(text.str());

    est::calibration::FitOptions options;
    const std::string half = value("--half-side");
    const double h = half.empty() ? 100.0 : std::stod(half);
    options.initial = {{{-h, h}, {h, h}, {h, -h}, {-h, -h}}, {0.0, 0.0, 0.0, 0.0}};
    const std::string sigma = value("--timing-sigma");
    if (!sigma.empty()) {
        options.timing_sigma_us = std::stod(sigma);
    }
    const std::string db_path = value("--database").empty() ? default_database()
                                                            : value("--database");
    auto db = est::data::Database::open(db_path);
    auto report = est::calibration::fit_from_session(db, std::stoll(session), reference, options);
    report.profile.notes = value("--notes");
    print_report(report, options.initial);
    if (!report.acceptable()) {
        std::cout << "\nNot stored.\n";
        return 3;
    }
    if (store) {
        const auto id = est::calibration::store_profile(db, report, actor);
        std::cout << "\nStored as calibration profile " << id << " for target "
                  << report.profile.device_name
                  << ". Sessions started on this target from now on use it.\n";
    } else {
        std::cout << "\nNot stored (add --store --actor NAME to store it).\n";
    }
    return 0;
}

int list(const std::vector<std::string>& args) {
    std::string db_path = default_database();
    for (std::size_t i = 1; i + 1 < args.size(); ++i) {
        if (args[i] == "--database") {
            db_path = args[i + 1];
        }
    }
    auto db = est::data::Database::open(db_path);
    const auto profiles = est::calibration::list_profiles(db);
    if (profiles.empty()) {
        std::cout << "No calibration profiles in " << db_path << '\n';
        return 0;
    }
    std::cout << "| Profile | Target | Created (UTC) | Source session | Data source | Shots | "
                 "Leave-one-out p95 (mm) | Added 1σ (mm) |\n"
                 "| --- | --- | --- | --- | --- | --- | --- | --- |\n";
    for (const auto& p : profiles) {
        std::cout << "| " << p.id << " | " << p.device_name << " | " << p.created_at << " | "
                  << p.source_session_id << " | " << p.data_source << " | " << p.reference_shots
                  << " | " << num(p.holdout_error_p95_mm) << " | " << num(p.model_sigma_mm)
                  << " |\n";
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // the reports print µ and σ
#endif
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("EST ELITE"));
    QCoreApplication::setApplicationName(QStringLiteral("EST ELITE"));
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.empty()) {
            return usage();
        }
        if (args[0] == "fit") {
            return fit(args);
        }
        if (args[0] == "list") {
            return list(args);
        }
        return usage();
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
