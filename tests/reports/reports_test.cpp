// Reports: CSV, Excel and PDF built from one table model; numbers checked against
// independent database queries (TEST_FIXTURE data).

#include <QFile>
#include <QGuiApplication>

#include <gtest/gtest.h>

#include <algorithm>
#include <clocale>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "../data/test_support.hpp"
#include "est/proto/crc32.hpp"
#include "est/reports/csv.hpp"
#include "est/reports/pdf.hpp"
#include "est/reports/report_data.hpp"
#include "est/reports/xlsx.hpp"
#include "est/rules/rule_set.hpp"
#include "est/scoring/score.hpp"
#include "est/session/athletes.hpp"
#include "est/session/competition.hpp"
#include "est/session/corrections.hpp"
#include "est/session/final.hpp"
#include "est/session/session.hpp"

using est::reports::Cell;
using est::reports::Number;
using est::reports::Table;

namespace {

constexpr const char* kPistol = "ISSF_10M_AIR_PISTOL";
constexpr const char* kVersion = "2023.3";

const est::scoring::TargetSpec& pistol() {
    return est::rules::find_builtin(kPistol, kVersion).target;
}

double x_for_tenths(int tenths) {
    for (double x = 0.0; x < 80.0; x += 0.001) {
        if (est::scoring::score_shot(pistol(), x, 0.0).decimal_tenths == tenths) {
            return x + 0.0005;
        }
    }
    throw std::runtime_error("no position for score");
}

/// A stored ZIP entry read back from the archive's central directory.
struct ZipEntry {
    std::string name;
    std::string data;
    std::uint32_t crc = 0;
};

std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::uint32_t>(b.at(at)) | static_cast<std::uint32_t>(b.at(at + 1)) << 8 |
           static_cast<std::uint32_t>(b.at(at + 2)) << 16 |
           static_cast<std::uint32_t>(b.at(at + 3)) << 24;
}
std::uint16_t le16(const std::vector<std::uint8_t>& b, std::size_t at) {
    return static_cast<std::uint16_t>(b.at(at) | b.at(at + 1) << 8);
}

/// Independent reader: end record -> central directory -> local headers.
std::map<std::string, ZipEntry> read_zip(const std::vector<std::uint8_t>& b) {
    std::map<std::string, ZipEntry> out;
    const std::size_t end = b.size() - 22;
    EXPECT_EQ(le32(b, end), 0x06054b50u);
    const std::uint16_t count = le16(b, end + 10);
    std::size_t at = le32(b, end + 16);
    for (std::uint16_t i = 0; i < count; ++i) {
        EXPECT_EQ(le32(b, at), 0x02014b50u);
        EXPECT_EQ(le16(b, at + 10), 0) << "stored";
        ZipEntry e;
        e.crc = le32(b, at + 16);
        const std::uint32_t size = le32(b, at + 20);
        const std::uint16_t name_len = le16(b, at + 28);
        const std::uint32_t local = le32(b, at + 42);
        e.name.assign(reinterpret_cast<const char*>(&b[at + 46]), name_len);
        EXPECT_EQ(le32(b, local), 0x04034b50u);
        const std::size_t data_at = local + 30 + le16(b, local + 26) + le16(b, local + 28);
        e.data.assign(reinterpret_cast<const char*>(&b[data_at]), size);
        out[e.name] = e;
        at += 46u + std::size_t{name_len} + std::size_t{le16(b, at + 30)} + std::size_t{le16(b, at + 32)};
    }
    return out;
}

class ReportTest : public ::testing::Test {
protected:
    void SetUp() override {
        db_.emplace(est::data::Database::open((dir_.path() / "est.db").string()));
        est::session::Athlete a;
        a.first_name = "Mona";
        a.last_name = "Hassan";
        athlete_ = est::session::create_athlete(*db_, a, "d");
    }

    std::int64_t insert_shot(std::int64_t session, int number, bool sighter, int tenths,
                             const char* status = "VALID") {
        const double x = x_for_tenths(tenths);
        const auto sc = est::scoring::score_shot(pistol(), x, 0.0);
        est::data::Statement s(db_->connection(),
                               "INSERT INTO shots(session_id, is_sighter, shot_number, "
                               "series_number, x_mm, y_mm, decimal_tenths, integer_score, "
                               "inner_ten, shot_at, data_source, validation_status) VALUES "
                               "(?, ?, ?, ?, ?, 1.5, ?, ?, ?, '2026-12-08T10:00:00.000000Z', "
                               "'TEST_FIXTURE', ?)");
        s.bind(1, session)
            .bind(2, static_cast<std::int64_t>(sighter))
            .bind(3, static_cast<std::int64_t>(number))
            .bind(4, static_cast<std::int64_t>((number - 1) / 10 + 1))
            .bind(5, x)
            .bind(6, static_cast<std::int64_t>(sc.decimal_tenths))
            .bind(7, static_cast<std::int64_t>(sc.integer_score))
            .bind(8, static_cast<std::int64_t>(sc.inner_ten))
            .bind(9, std::string(status))
            .run();
        return db_->connection().last_insert_rowid();
    }

    /// A training session: 1 sighter, 12 match shots (one INVALID), one correction.
    std::int64_t training_session() {
        est::session::NewSession n;
        n.athlete_id = athlete_;
        n.kind = est::session::SessionKind::Training;
        n.data_source = est::core::DataSource::TestFixture;
        n.rule_set_code = kPistol;
        n.rule_set_version = kVersion;
        const auto id = est::session::create_session(*db_, n, "d");
        (void)est::session::apply_event(*db_, id, est::session::SessionEvent::Start, "d");
        insert_shot(id, 1, true, 95);
        const int values[] = {104, 99, 87, 109, 100, 93, 101, 78, 102, 106, 97, 90};
        std::int64_t last = 0;
        for (int i = 0; i < 12; ++i) {
            last = insert_shot(id, i + 1, false, values[i], i == 7 ? "INVALID" : "VALID");
        }
        est::session::CorrectionRequest r;
        r.shot_id = last;  // 9.0 rescored at the centre by the referee
        r.action = est::session::CorrectionAction::RescoreAtPosition;
        r.x_mm = 0.0;
        r.y_mm = 0.0;
        r.operator_name = "Ref";
        r.reason = "gauge";
        (void)est::session::correct_shot(*db_, r);
        return id;
    }

    est::test::TempDir dir_;
    std::optional<est::data::Database> db_;
    std::int64_t athlete_ = 0;
};

std::string find_value(const Table& t, const std::string& key) {
    for (const auto& row : t.rows) {
        if (est::reports::cell_text(row.at(0)) == key) {
            return est::reports::cell_text(row.at(1));
        }
    }
    return "<missing " + key + ">";
}

}  // namespace

TEST(CellText, UsesADotAndFixedDecimalsInEveryLocale) {
    // A decimal-comma C locale (set by Qt from the environment) must not leak into reports.
    const char* old = std::setlocale(LC_NUMERIC, nullptr);
    const std::string saved = old ? old : "C";
    (void)std::setlocale(LC_NUMERIC, "de_DE.UTF-8");
    EXPECT_EQ(est::reports::cell_text(Number{10.4, 1}), "10.4");
    EXPECT_EQ(est::reports::cell_text(Number{571, 0}), "571");
    EXPECT_EQ(est::reports::cell_text(Number{1.0 / 3.0, 2}), "0.33");
    EXPECT_EQ(est::reports::cell_text(Number{-0.0001, 1}), "0.0");
    EXPECT_EQ(est::reports::cell_text(Number{-1.25, 1}), "-1.2");
    EXPECT_EQ(est::reports::cell_text(Cell{}), "");
    EXPECT_EQ(est::reports::cell_text(Cell{std::string("x")}), "x");
    (void)std::setlocale(LC_NUMERIC, saved.c_str());
}

TEST(Csv, QuotesSpecialFieldsAndDefusesFormulas) {
    Table t;
    t.columns = {"Name", "Score"};
    t.rows.push_back({std::string("Hassan, Mona"), Number{10.4, 1}});
    t.rows.push_back({std::string("say \"hi\""), Number{-1, 0}});
    t.rows.push_back({std::string("=HYPERLINK(\"x\")"), Cell{}});
    t.rows.push_back({std::string("محمد"), Number{9, 0}});
    const std::string csv = est::reports::to_csv(t);
    EXPECT_EQ(csv,
              "\xEF\xBB\xBF"
              "Name,Score\r\n"
              "\"Hassan, Mona\",10.4\r\n"
              "\"say \"\"hi\"\"\",-1\r\n"  // a negative number is a number, not a formula
              "\"'=HYPERLINK(\"\"x\"\")\",\r\n"
              "محمد,9\r\n");
}

TEST(Xlsx, IsAStoredZipWithOneSheetPerTable) {
    Table a;
    a.title = "Results: qualification / final";
    a.columns = {"Name", "Total"};
    a.rows.push_back({std::string("A & <B>"), Number{571, 0}});
    Table b = a;
    const std::vector<Table> tables = {a, b};
    const auto bytes = est::reports::to_xlsx(tables);
    const auto zip = read_zip(bytes);
    for (const char* part : {"[Content_Types].xml", "_rels/.rels", "xl/workbook.xml",
                             "xl/_rels/workbook.xml.rels", "xl/styles.xml",
                             "xl/worksheets/sheet1.xml", "xl/worksheets/sheet2.xml"}) {
        ASSERT_EQ(zip.count(part), 1u) << part;
        const auto& e = zip.at(part);
        const auto* p = reinterpret_cast<const std::uint8_t*>(e.data.data());
        EXPECT_EQ(e.crc, est::proto::crc32({p, e.data.size()})) << part;
    }
    const std::string& sheet = zip.at("xl/worksheets/sheet1.xml").data;
    EXPECT_NE(sheet.find("<c r=\"B2\"><v>571</v></c>"), std::string::npos) << sheet;
    EXPECT_NE(sheet.find("A &amp; &lt;B&gt;"), std::string::npos);
    const std::string& wb = zip.at("xl/workbook.xml").data;
    EXPECT_NE(wb.find("name=\"Results qualification  final\""), std::string::npos) << wb;
    EXPECT_NE(wb.find("name=\"Results qualification  final 2\""), std::string::npos) << wb;
    EXPECT_THROW((void)est::reports::to_xlsx(std::vector<Table>{}), std::invalid_argument);
    EXPECT_LE(est::reports::sheet_name(std::string(60, 'x'), 0).size(), 31u);
}

TEST_F(ReportTest, SessionReportNumbersMatchTheDatabase) {
    const auto id = training_session();
    const auto report = est::reports::session_report(*db_, id);

    // Independent query: valid match shots, the corrected shot replaced by its correction.
    est::data::Statement q(db_->connection(),
                           "SELECT COALESCE(SUM(COALESCE((SELECT c.new_decimal_tenths FROM "
                           "shot_corrections c WHERE c.shot_id = s.id ORDER BY c.id DESC "
                           "LIMIT 1), s.decimal_tenths)), 0), COUNT(*) FROM shots s WHERE "
                           "s.session_id = ? AND s.is_sighter = 0 AND s.validation_status "
                           "!= 'INVALID'");
    q.bind(1, id);
    ASSERT_TRUE(q.step());
    const auto expected_tenths = q.column_int64(0);
    const auto expected_count = q.column_int64(1);
    EXPECT_EQ(report.summary.decimal_tenths, expected_tenths);
    EXPECT_EQ(report.summary.scored_shots, expected_count);
    EXPECT_EQ(expected_count, 11);  // 12 match shots, one INVALID
    ASSERT_TRUE(report.statistics.has_value());
    EXPECT_EQ(report.statistics->count, 11);
    EXPECT_EQ(report.statistics->total_decimal_tenths, expected_tenths);
    EXPECT_EQ(report.header.data_source, "TEST_FIXTURE");
    EXPECT_FALSE(report.header.rule_set_verified);
    EXPECT_EQ(report.athlete, "Hassan, Mona");

    const auto tables = est::reports::session_tables(report);
    ASSERT_EQ(tables.size(), 3u);
    EXPECT_EQ(find_value(tables[0], "Total (decimal)"),
              est::reports::cell_text(Number{static_cast<double>(expected_tenths) / 10.0, 1}));
    EXPECT_EQ(find_value(tables[0], "Scored match shots"), "11");
    EXPECT_EQ(find_value(tables[0], "Data source"), "TEST_FIXTURE");
    EXPECT_EQ(find_value(tables[0], "Calibration"), "none - nominal sensor layout");
    EXPECT_NE(find_value(tables[0], "Rule set verified").find("no"), std::string::npos);
    EXPECT_EQ(tables[2].rows.size(), 13u);  // sighter + 12 match shots
    // The corrected shot shows the referee's value and its correction count.
    const auto& last = tables[2].rows.back();
    EXPECT_EQ(est::reports::cell_text(last[3]), "10.9");
    EXPECT_EQ(est::reports::cell_text(last[9]), "1");
    // Series totals add up to the session total.
    long long series_sum = 0;
    for (const auto& s : report.summary.series) {
        series_sum += s.decimal_tenths;
    }
    EXPECT_EQ(series_sum, expected_tenths);

    // CSV and Excel carry the same text for the same cells.
    const std::string csv = est::reports::to_csv(tables[0]);
    EXPECT_NE(csv.find("Total (decimal)," + find_value(tables[0], "Total (decimal)")),
              std::string::npos);
    const auto zip = read_zip(est::reports::to_xlsx(tables));
    EXPECT_NE(zip.at("xl/worksheets/sheet1.xml")
                  .data.find("<v>" + find_value(tables[0], "Total (decimal)") + "</v>"),
              std::string::npos);
}

TEST_F(ReportTest, QualificationAndFinalTablesFollowTheRanking) {
    est::session::NewCompetition n;
    n.name = "Cup";
    n.rule_set_code = kPistol;
    n.rule_set_version = kVersion;
    n.data_source = est::core::DataSource::TestFixture;
    const auto comp = est::session::create_competition(*db_, n, "d");
    for (int k = 1; k <= 8; ++k) {
        est::session::Athlete a;
        a.first_name = "A";
        a.last_name = "S" + std::to_string(k);
        const auto id = est::session::create_athlete(*db_, a, "d");
        const auto entry = est::session::add_entry(*db_, comp, id, 1, k, std::nullopt, "d");
        const auto s = est::session::create_qualification_session(*db_, entry, "d");
        (void)est::session::apply_event(*db_, s, est::session::SessionEvent::Start, "d");
        insert_shot(s, 1, false, 109 - 10 * (k - 1) / 2);
        (void)est::session::apply_event(*db_, s, est::session::SessionEvent::Complete, "d");
    }
    const auto q = est::reports::qualification_report(*db_, comp);
    EXPECT_FALSE(q.decimal);
    const Table t = est::reports::qualification_table(q);
    ASSERT_EQ(t.rows.size(), 8u);
    const auto ranking = est::session::qualification_ranking(*db_, comp);
    for (std::size_t i = 0; i < ranking.size(); ++i) {
        EXPECT_EQ(est::reports::cell_text(t.rows[i][2]), ranking[i].athlete_name);
        EXPECT_EQ(est::reports::cell_text(t.rows[i][t.columns.size() - 2]),
                  ranking[i].total_text);
    }
    EXPECT_THROW((void)est::reports::final_report(*db_, comp), est::session::SessionError);
    (void)est::session::create_final(*db_, comp, "d");
    const auto f = est::reports::final_report(*db_, comp);
    const Table ft = est::reports::final_table(f);
    EXPECT_EQ(ft.rows.size(), 8u);
    EXPECT_EQ(est::reports::cell_text(ft.rows[0][4]), "0");
    EXPECT_EQ(est::reports::cell_text(ft.rows[0][8]), "PREPARATION");
}

TEST_F(ReportTest, PdfFilesAreWrittenAndFailuresReported) {
    const auto id = training_session();
    const auto report = est::reports::session_report(*db_, id);
    const QString path = QString::fromStdString((dir_.path() / "session.pdf").string());
    QString error;
    ASSERT_TRUE(est::reports::write_session_pdf(report, pistol(), path, &error))
        << error.toStdString();
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    EXPECT_TRUE(pdf.startsWith("%PDF-"));
    EXPECT_GT(pdf.size(), 2000);
    EXPECT_TRUE(pdf.contains("/Type /Page") || pdf.contains("/Type/Page"));

    const QString tables_path = QString::fromStdString((dir_.path() / "tables.pdf").string());
    ASSERT_TRUE(est::reports::write_tables_pdf(report.header, est::reports::session_tables(report),
                                               tables_path, &error));
    EXPECT_TRUE(QFile::exists(tables_path));

    const QString bad =
        QString::fromStdString((dir_.path() / "missing-folder" / "x.pdf").string());
    EXPECT_FALSE(est::reports::write_session_pdf(report, pistol(), bad, &error));
    EXPECT_FALSE(error.isEmpty());

    if (const QString keep = qEnvironmentVariable("EST_REPORT_SAMPLE_DIR"); !keep.isEmpty()) {
        QFile::copy(path, keep + QStringLiteral("/session-report-sample.pdf"));
        QFile out(keep + QStringLiteral("/session-report-sample.xlsx"));
        if (out.open(QIODevice::WriteOnly)) {
            const auto bytes = est::reports::to_xlsx(est::reports::session_tables(report));
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<qint64>(bytes.size()));
        }
    }
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
