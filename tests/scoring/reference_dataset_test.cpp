// Checks the engine against tests/reference/scoring_reference.csv, generated with exact
// rational arithmetic by tools/reference/generate_scoring_reference.py.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "est/scoring/score.hpp"
#include "test_specs.hpp"

namespace {

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream stream(line);
    std::string field;
    while (std::getline(stream, field, ',')) {
        fields.push_back(field);
    }
    return fields;
}

}  // namespace

TEST(ReferenceDataset, EveryCaseMatches) {
    std::ifstream file(EST_REFERENCE_DIR "/scoring_reference.csv");
    ASSERT_TRUE(file.is_open()) << "reference dataset not found";
    std::string line;
    std::getline(file, line);  // header
    int cases = 0;
    int failures = 0;
    while (std::getline(file, line)) {
        if (line.empty()) {
            continue;
        }
        const auto f = split(line);
        ASSERT_GE(f.size(), 6U) << line;
        const auto& spec = f[0] == "ISSF_10M_AIR_PISTOL" ? est::test::pistol() : est::test::rifle();
        const auto s = est::scoring::score_shot(spec, std::stod(f[1]), std::stod(f[2]));
        const bool ok = s.decimal_tenths == std::stoi(f[3]) &&
                        s.integer_score == std::stoi(f[4]) &&
                        static_cast<int>(s.inner_ten) == std::stoi(f[5]);
        if (!ok && ++failures <= 20) {
            ADD_FAILURE() << line << " -> got " << s.decimal_tenths << "," << s.integer_score
                          << "," << s.inner_ten;
        }
        ++cases;
    }
    EXPECT_GT(cases, 1000);
    EXPECT_EQ(failures, 0) << failures << " of " << cases << " reference cases failed";
}
