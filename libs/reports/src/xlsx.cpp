#include "est/reports/xlsx.hpp"

#include <set>
#include <stdexcept>
#include <string>

#include "est/proto/crc32.hpp"

namespace est::reports {
namespace {

std::string xml_escape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char ch : in) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default:
                // XML 1.0 forbids most control characters; drop them.
                if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t' && ch != '\n' &&
                    ch != '\r') {
                    break;
                }
                out += ch;
        }
    }
    return out;
}

std::string column_letters(std::size_t index) {
    std::string out;
    std::size_t n = index + 1;
    while (n > 0) {
        const std::size_t rem = (n - 1) % 26;
        out.insert(out.begin(), static_cast<char>('A' + rem));
        n = (n - 1) / 26;
    }
    return out;
}

std::string cell_xml(const Cell& cell, const std::string& ref, bool header) {
    const std::string style = header ? " s=\"1\"" : "";
    if (std::holds_alternative<std::monostate>(cell)) {
        return {};
    }
    if (const auto* n = std::get_if<Number>(&cell)) {
        return "<c r=\"" + ref + "\"" + style + "><v>" + cell_text(*n) + "</v></c>";
    }
    return "<c r=\"" + ref + "\"" + style + " t=\"inlineStr\"><is><t xml:space=\"preserve\">" +
           xml_escape(std::get<std::string>(cell)) + "</t></is></c>";
}

std::string sheet_xml(const Table& table) {
    std::string out =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetData>";
    std::size_t row_number = 1;
    const auto add_row = [&](const std::vector<Cell>& cells, bool header) {
        out += "<row r=\"" + std::to_string(row_number) + "\">";
        for (std::size_t c = 0; c < cells.size(); ++c) {
            out += cell_xml(cells[c], column_letters(c) + std::to_string(row_number), header);
        }
        out += "</row>";
        ++row_number;
    };
    std::vector<Cell> header;
    for (const auto& c : table.columns) {
        header.emplace_back(c);
    }
    add_row(header, true);
    for (const auto& row : table.rows) {
        add_row(row, false);
    }
    out += "</sheetData></worksheet>";
    return out;
}

/// Minimal ZIP writer (stored entries, no compression, no ZIP64).
class ZipWriter {
public:
    void add(const std::string& name, const std::string& data) {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.data());
        const std::uint32_t crc = proto::crc32({bytes, data.size()});
        if (data.size() > 0xFFFFFFFFu || out_.size() > 0xFFFFFFFFu) {
            throw std::length_error("workbook too large");
        }
        const auto size = static_cast<std::uint32_t>(data.size());
        const auto offset = static_cast<std::uint32_t>(out_.size());
        u32(out_, 0x04034b50);
        u16(out_, 20);  // version needed
        u16(out_, 0x0800);  // UTF-8 names
        u16(out_, 0);  // stored
        u16(out_, 0);  // time
        u16(out_, 0x21);  // date: 1980-01-01
        u32(out_, crc);
        u32(out_, size);
        u32(out_, size);
        u16(out_, static_cast<std::uint16_t>(name.size()));
        u16(out_, 0);
        out_.insert(out_.end(), name.begin(), name.end());
        out_.insert(out_.end(), bytes, bytes + data.size());

        u32(central_, 0x02014b50);
        u16(central_, 20);  // made by
        u16(central_, 20);
        u16(central_, 0x0800);
        u16(central_, 0);
        u16(central_, 0);
        u16(central_, 0x21);
        u32(central_, crc);
        u32(central_, size);
        u32(central_, size);
        u16(central_, static_cast<std::uint16_t>(name.size()));
        u16(central_, 0);  // extra
        u16(central_, 0);  // comment
        u16(central_, 0);  // disk
        u16(central_, 0);  // internal attributes
        u32(central_, 0);  // external attributes
        u32(central_, offset);
        central_.insert(central_.end(), name.begin(), name.end());
        ++entries_;
    }

    std::vector<std::uint8_t> finish() {
        const auto central_offset = static_cast<std::uint32_t>(out_.size());
        out_.insert(out_.end(), central_.begin(), central_.end());
        u32(out_, 0x06054b50);
        u16(out_, 0);
        u16(out_, 0);
        u16(out_, entries_);
        u16(out_, entries_);
        u32(out_, static_cast<std::uint32_t>(central_.size()));
        u32(out_, central_offset);
        u16(out_, 0);
        return std::move(out_);
    }

private:
    static void u16(std::vector<std::uint8_t>& v, std::uint16_t x) {
        v.push_back(static_cast<std::uint8_t>(x & 0xFF));
        v.push_back(static_cast<std::uint8_t>(x >> 8));
    }
    static void u32(std::vector<std::uint8_t>& v, std::uint32_t x) {
        for (int i = 0; i < 4; ++i) {
            v.push_back(static_cast<std::uint8_t>((x >> (8 * i)) & 0xFF));
        }
    }

    std::vector<std::uint8_t> out_;
    std::vector<std::uint8_t> central_;
    std::uint16_t entries_ = 0;
};

}  // namespace

std::string sheet_name(const std::string& title, int index) {
    std::string out;
    for (char ch : title) {
        if (std::string_view(":\\/?*[]").find(ch) == std::string_view::npos) {
            out += ch;
        }
    }
    // Cut at 28 bytes on a UTF-8 character boundary, leaving room for a suffix.
    std::size_t cut = std::min<std::size_t>(out.size(), 28);
    while (cut > 0 && cut < out.size() && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) {
        --cut;
    }
    out.resize(cut);
    if (out.empty()) {
        out = "Sheet";
    }
    return out + (index > 0 ? " " + std::to_string(index + 1) : "");
}

std::vector<std::uint8_t> to_xlsx(std::span<const Table> tables) {
    if (tables.empty()) {
        throw std::invalid_argument("a workbook needs at least one table");
    }
    if (tables.size() > 200) {
        throw std::invalid_argument("too many tables for one workbook");
    }
    std::string content_types =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" "
        "ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>";
    std::string workbook =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets>";
    std::string workbook_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    std::set<std::string> used;
    for (std::size_t i = 0; i < tables.size(); ++i) {
        const std::string n = std::to_string(i + 1);
        std::string name = sheet_name(tables[i].title, 0);
        for (int k = 1; used.count(name) > 0; ++k) {
            name = sheet_name(tables[i].title, k);
        }
        used.insert(name);
        content_types += "<Override PartName=\"/xl/worksheets/sheet" + n +
                         ".xml\" ContentType=\"application/"
                         "vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
        workbook += "<sheet name=\"" + xml_escape(name) + "\" sheetId=\"" + n + "\" r:id=\"rId" +
                    n + "\"/>";
        workbook_rels += "<Relationship Id=\"rId" + n +
                         "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                         "relationships/worksheet\" Target=\"worksheets/sheet" + n + ".xml\"/>";
    }
    const std::string styles_id = std::to_string(tables.size() + 1);
    content_types += "</Types>";
    workbook += "</sheets></workbook>";
    workbook_rels += "<Relationship Id=\"rId" + styles_id +
                     "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                     "relationships/styles\" Target=\"styles.xml\"/></Relationships>";
    const std::string root_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
        "relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>";
    const std::string styles =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/>"
        "</cellStyleXfs>"
        "<cellXfs count=\"2\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
        "</cellXfs><cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/>"
        "</cellStyles></styleSheet>";

    ZipWriter zip;
    zip.add("[Content_Types].xml", content_types);
    zip.add("_rels/.rels", root_rels);
    zip.add("xl/workbook.xml", workbook);
    zip.add("xl/_rels/workbook.xml.rels", workbook_rels);
    zip.add("xl/styles.xml", styles);
    for (std::size_t i = 0; i < tables.size(); ++i) {
        zip.add("xl/worksheets/sheet" + std::to_string(i + 1) + ".xml", sheet_xml(tables[i]));
    }
    return zip.finish();
}

}  // namespace est::reports
