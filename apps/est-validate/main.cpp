// est-validate: accuracy validation.
//
//   est-validate study [--shots N] [--seed S]
//       Monte Carlo through the physical model and the production solver. SIMULATION:
//       says what the software can do with given hardware errors, not what a target does.
//   est-validate reference --database FILE --session ID --reference FILE.csv
//       Compares a recorded session with independently measured positions
//       ("shot,x_mm,y_mm"). Only a REAL_HARDWARE session validates hardware.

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

#include "est/data/database.hpp"
#include "est/rules/rule_set.hpp"
#include "est/validation/accuracy.hpp"
#include "est/validation/reference.hpp"

namespace {

using est::validation::AccuracyReport;
using est::validation::percent;

std::string mm(double v) {
    std::ostringstream s;
    s.setf(std::ios::fixed);
    s.precision(3);
    s << v;
    return s.str();
}

void print_header_row() {
    std::cout << "| Scenario | Located | p50 error | p95 error | max error | 95 % radius "
                 "covers truth | Decimal agrees | Integer agrees | Flagged near a line | Wrong "
                 "and not flagged | p95 within ISSF |\n"
              << "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
}

void print_row(const std::string& name, const AccuracyReport& r) {
    std::cout << "| " << name << " | " << r.located << " / " << r.shots << " | "
              << mm(r.error_p50_mm) << " | " << mm(r.error_p95_mm) << " | " << mm(r.error_max_mm)
              << " | " << percent(r.uncertainty_coverage) << " | " << percent(r.decimal_agreement)
              << " | " << percent(r.integer_agreement) << " | " << percent(r.flagged_near_line)
              << " | " << percent(r.wrong_and_unflagged) << " | "
              << (r.p95_within_requirement ? "yes" : "no") << " |\n";
}

int study(int shots, std::uint64_t seed) {
    est::locate::SensorLayout layout;
    layout.positions = {{-100, 100}, {100, 100}, {100, -100}, {-100, -100}};
    layout.channel_delay_us = {0, 0, 0, 0};
    std::cout << "# SIMULATION accuracy study\n\n"
                 "Physical model and production solver; 4 sensors on a 200 mm square; impacts "
                 "uniform within 30 mm of the centre; "
              << shots << " shots per scenario; seed " << seed
              << ". Errors in mm. This is not a measurement of any real target.\n";
    for (const char* code : {"ISSF_10M_AIR_PISTOL", "ISSF_10M_AIR_RIFLE"}) {
        const auto& target = est::rules::find_builtin(code, "2023.3").target;
        std::cout << "\n## " << code << " (ISSF requirement "
                  << mm(est::validation::issf_accuracy_requirement_mm(target)) << " mm)\n\n";
        print_header_row();
        struct Scenario {
            std::string name;
            double sigma;
            double calib;
            double temp_error;
            double model_sigma = 0.0;  ///< calibration uncertainty given to the solver
        };
        const std::vector<Scenario> scenarios = {
            {"timing 0.05 µs", 0.05, 0.0, 0.0},
            {"timing 0.1 µs", 0.1, 0.0, 0.0},
            {"timing 0.25 µs", 0.25, 0.0, 0.0},
            {"timing 0.5 µs", 0.5, 0.0, 0.0},
            {"timing 1 µs", 1.0, 0.0, 0.0},
            {"timing 0.1 µs + sensors ±0.2 mm", 0.1, 0.2, 0.0},
            {"timing 0.1 µs + sensors ±0.5 mm", 0.1, 0.5, 0.0},
            {"timing 0.1 µs + temperature off by 1 °C", 0.1, 0.0, 1.0},
            {"timing 0.1 µs + sensors ±0.2 mm, solver told 0.15 mm", 0.1, 0.2, 0.0, 0.15},
            {"timing 0.1 µs + sensors ±0.5 mm, solver told 0.4 mm", 0.1, 0.5, 0.0, 0.4},
            {"timing 0.1 µs + temperature off by 1 °C, solver told 0.05 mm", 0.1, 0.0, 1.0, 0.05},
        };
        for (const auto& s : scenarios) {
            est::validation::StudyConfig c;
            c.true_layout = layout;
            c.timing_sigma_us = s.sigma;
            c.sensor_position_error_mm = s.calib;
            c.assumed_temperature_c = c.true_temperature_c + s.temp_error;
            c.shots = shots;
            c.seed = seed;
            c.assumed_model_sigma_mm = s.model_sigma;
            print_row(s.name, est::validation::evaluate(target, est::validation::simulate_study(c)));
        }
    }
    return 0;
}

int reference(const std::string& database, std::int64_t session, const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "cannot read " << path << '\n';
        return 2;
    }
    std::stringstream text;
    text << in.rdbuf();
    const auto refs = est::validation::parse_reference_csv(text.str());
    auto db = est::data::Database::open(database);
    const auto cmp = est::validation::compare_session(db, session, refs);
    std::cout << "# Reference comparison, session " << session << "\n\n"
              << "Data source: " << cmp.data_source << " · rule set " << cmp.rule_set << "\n\n";
    if (cmp.data_source != "REAL_HARDWARE") {
        std::cout << "**This session is " << cmp.data_source
                  << " data: the result does not validate any hardware.**\n\n";
    }
    if (!cmp.missing_shots.empty()) {
        std::cout << "Shots in the reference but not recorded:";
        for (int n : cmp.missing_shots) {
            std::cout << ' ' << n;
        }
        std::cout << "\n\n";
    }
    print_header_row();
    print_row("reference", est::validation::evaluate(*cmp.target, cmp.shots));
    return 0;
}

int usage() {
    std::cerr << "usage: est-validate study [--shots N] [--seed S]\n"
                 "       est-validate reference --database FILE --session ID --reference FILE\n";
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // the reports print µ and σ
#endif
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.empty()) {
            return usage();
        }
        const auto value = [&](const std::string& flag) -> std::string {
            for (std::size_t i = 1; i + 1 < args.size(); ++i) {
                if (args[i] == flag) {
                    return args[i + 1];
                }
            }
            return {};
        };
        if (args[0] == "study") {
            const std::string n = value("--shots");
            const std::string s = value("--seed");
            return study(n.empty() ? 5000 : std::stoi(n), s.empty() ? 1 : std::stoull(s));
        }
        if (args[0] == "reference") {
            const std::string db = value("--database");
            const std::string session = value("--session");
            const std::string ref = value("--reference");
            if (db.empty() || session.empty() || ref.empty()) {
                return usage();
            }
            return reference(db, std::stoll(session), ref);
        }
        return usage();
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
