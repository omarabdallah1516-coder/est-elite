#include "est/reports/pdf.hpp"

#include <QCoreApplication>
#include <QFont>
#include <QGuiApplication>
#include <QFontMetricsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

namespace est::reports {
namespace {

constexpr int kDpi = 300;

double px(double mm) { return mm / 25.4 * kDpi; }

QString qs(const std::string& s) { return QString::fromStdString(s); }

/// Paginating writer: a cursor that moves down the page and starts a new one when
/// the next block does not fit.
class Document {
public:
    explicit Document(QPdfWriter& writer) : writer_(writer), painter_(&writer) {
        width_ = writer_.width();
        height_ = writer_.height();
    }

    [[nodiscard]] bool ok() const { return painter_.isActive(); }
    QPainter& painter() { return painter_; }
    [[nodiscard]] double width() const { return width_; }
    [[nodiscard]] double y() const { return y_; }
    void advance(double dy) { y_ += dy; }

    void ensure(double needed) {
        if (y_ + needed > height_ - px(8)) {
            newPage();
        }
    }

    void newPage() {
        writer_.newPage();
        ++page_;
        y_ = 0;
        footer();
    }

    void footer() {
        QFont f = font(7);
        painter_.setFont(f);
        painter_.setPen(Qt::gray);
        painter_.drawText(QRectF(0, height_ - px(5), width_, px(5)), Qt::AlignRight,
                          QStringLiteral("EST ELITE · page %1").arg(page_));
        painter_.setPen(Qt::black);
    }

    static QFont font(double points, bool bold = false) {
        QFont f(QStringLiteral("Helvetica"));
        f.setPointSizeF(points);
        f.setBold(bold);
        return f;
    }

    void text(const QString& s, double points, bool bold = false, QColor color = Qt::black) {
        const QFont f = font(points, bold);
        painter_.setFont(f);
        const QFontMetricsF m(f, &writer_);
        const QRectF bounds =
            m.boundingRect(QRectF(0, 0, width_, 1e6), Qt::TextWordWrap, s);
        ensure(bounds.height());
        painter_.setPen(color);
        painter_.drawText(QRectF(0, y_, width_, bounds.height()), Qt::TextWordWrap, s);
        painter_.setPen(Qt::black);
        y_ += bounds.height() + px(1);
    }

    void banner(const QString& s, QColor fill) {
        const QFont f = font(10, true);
        const double h = px(7);
        ensure(h);
        painter_.fillRect(QRectF(0, y_, width_, h), fill);
        painter_.setFont(f);
        painter_.drawText(QRectF(0, y_, width_, h), Qt::AlignCenter, s);
        y_ += h + px(1.5);
    }

    void table(const Table& t) {
        const QFont body = font(7.5);
        const QFont head = font(7.5, true);
        const QFontMetricsF m(body, &writer_);
        const QFontMetricsF hm(head, &writer_);
        const std::size_t n = t.columns.size();
        if (n == 0) {
            return;
        }
        std::vector<double> want(n, 0.0);
        for (std::size_t c = 0; c < n; ++c) {
            want[c] = hm.horizontalAdvance(qs(t.columns[c])) + px(2);
            for (const auto& row : t.rows) {
                if (c < row.size()) {
                    want[c] = std::max(want[c],
                                       m.horizontalAdvance(qs(cell_text(row[c]))) + px(2));
                }
            }
        }
        double total = 0;
        for (double w : want) {
            total += w;
        }
        const double scale = total > width_ ? width_ / total : 1.0;
        for (double& w : want) {
            w *= scale;
        }
        const double row_h = m.height() + px(1.2);
        text(qs(t.title), 10, true);
        const auto draw_header = [&] {
            ensure(row_h * 2);
            painter_.setFont(head);
            painter_.fillRect(QRectF(0, y_, std::min(total * scale, width_), row_h),
                              QColor(230, 230, 230));
            double x = 0;
            for (std::size_t c = 0; c < n; ++c) {
                painter_.drawText(QRectF(x + px(0.5), y_, want[c] - px(1), row_h),
                                  Qt::AlignVCenter | Qt::AlignLeft,
                                  hm.elidedText(qs(t.columns[c]), Qt::ElideRight, want[c] - px(1)));
                x += want[c];
            }
            y_ += row_h;
        };
        draw_header();
        painter_.setFont(body);
        for (const auto& row : t.rows) {
            if (y_ + row_h > height_ - px(8)) {
                newPage();
                draw_header();
                painter_.setFont(body);
            }
            double x = 0;
            for (std::size_t c = 0; c < n && c < row.size(); ++c) {
                const bool number = std::holds_alternative<Number>(row[c]);
                painter_.drawText(QRectF(x + px(0.5), y_, want[c] - px(1), row_h),
                                  static_cast<int>(Qt::AlignVCenter) |
                                      static_cast<int>(number ? Qt::AlignRight : Qt::AlignLeft),
                                  m.elidedText(qs(cell_text(row[c])), Qt::ElideRight,
                                               want[c] - px(1)));
                x += want[c];
            }
            painter_.setPen(QColor(220, 220, 220));
            painter_.drawLine(QPointF(0, y_ + row_h), QPointF(std::min(total * scale, width_), y_ + row_h));
            painter_.setPen(Qt::black);
            y_ += row_h;
        }
        y_ += px(4);
    }

private:
    QPdfWriter& writer_;
    QPainter painter_;
    double width_ = 0;
    double height_ = 0;
    double y_ = 0;
    int page_ = 1;
};

std::unique_ptr<QPdfWriter> make_writer(const QString& path, const QString& title) {
    auto w = std::make_unique<QPdfWriter>(path);
    w->setResolution(kDpi);
    w->setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait,
                                 QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    w->setTitle(title);
    w->setCreator(QStringLiteral("EST ELITE"));
    return w;
}

void report_header(Document& doc, const ReportHeader& h, const QString& subtitle) {
    doc.footer();
    doc.text(qs(h.title), 16, true);
    if (!subtitle.isEmpty()) {
        doc.text(subtitle, 11);
    }
    if (h.data_source != "REAL_HARDWARE") {
        doc.banner(QStringLiteral("%1 DATA - NOT FROM A REAL TARGET").arg(qs(h.data_source)),
                   QColor(255, 152, 0));
    }
    if (!h.rule_set_verified) {
        doc.banner(QStringLiteral("Rule set %1 not verified against the current ISSF edition - "
                                  "not for official results")
                       .arg(qs(h.rule_set)),
                   QColor(255, 243, 205));
    }
    doc.text(QStringLiteral("Rule set %1 · data source %2 · generated %3 UTC · EST ELITE is "
                            "not ISSF-certified")
                 .arg(qs(h.rule_set), qs(h.data_source), qs(h.generated_at)),
             7.5, false, Qt::darkGray);
}

void draw_target(Document& doc, const scoring::TargetSpec& target,
                 const std::vector<session::EffectiveShot>& shots) {
    std::vector<double> diameters;
    for (const auto& r : target.rings) {
        diameters.push_back(r.diameter_mm);
    }
    std::sort(diameters.begin(), diameters.end(), std::greater<>());
    if (diameters.empty()) {
        return;
    }
    const double size = px(85);
    doc.ensure(size + px(4));
    QPainter& p = doc.painter();
    const double span = diameters.front() + 10.0;
    const double scale = size / span;
    const QPointF c(doc.width() / 2, doc.y() + size / 2);
    p.save();
    p.fillRect(QRectF(c.x() - size / 2, c.y() - size / 2, size, size), QColor(244, 239, 225));
    p.setBrush(Qt::black);
    p.setPen(Qt::NoPen);
    const double black = target.black_diameter_mm * scale / 2;
    p.drawEllipse(c, black, black);
    p.setBrush(Qt::NoBrush);
    for (double d : diameters) {
        const double r = d * scale / 2;
        p.setPen(QPen(r <= black ? Qt::white : Qt::black, px(0.15)));
        p.drawEllipse(c, r, r);
    }
    const double pellet = target.projectile_diameter_mm * scale / 2;
    for (const auto& s : shots) {
        if (!s.x_mm || !s.y_mm) {
            continue;
        }
        const QPointF at(c.x() + *s.x_mm * scale, c.y() - *s.y_mm * scale);
        QColor fill = s.sighter ? QColor(120, 120, 255) : QColor(40, 170, 80);
        if (s.validation_status == "INVALID") {
            fill = QColor(200, 200, 200);
        }
        p.setBrush(fill);
        p.setPen(QPen(Qt::white, px(0.1)));
        p.drawEllipse(at, pellet, pellet);
    }
    p.restore();
    doc.advance(size + px(2));
    doc.text(QStringLiteral("Green: counted match shots · blue: sighters · grey: invalid. "
                            "Positions as measured by the target, or by the referee where "
                            "corrected."),
             7, false, Qt::darkGray);
}

/// QPdfWriter needs fonts, which need a QGuiApplication; refuse instead of aborting.
bool gui_available(QString* error) {
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr) {
        return true;
    }
    if (error) {
        *error = QStringLiteral("PDF reports need the desktop application (QGuiApplication)");
    }
    return false;
}

bool finish(QString* error) {
    if (error) {
        error->clear();
    }
    return true;
}

}  // namespace

bool write_session_pdf(const SessionReport& report, const scoring::TargetSpec& target,
                       const QString& path, QString* error) {
    if (!gui_available(error)) {
        return false;
    }
    auto writer = make_writer(path, QStringLiteral("Session %1").arg(report.session_id));
    {
        Document doc(*writer);
        if (!doc.ok()) {
            if (error) {
                *error = QStringLiteral("cannot write %1").arg(path);
            }
            return false;
        }
        report_header(doc, report.header,
                      QStringLiteral("%1 · %2 · %3").arg(qs(report.athlete), qs(report.kind),
                                                         qs(report.state)));
        draw_target(doc, target, report.shots);
        for (const Table& t : session_tables(report)) {
            doc.table(t);
        }
    }
    return finish(error);
}

bool write_tables_pdf(const ReportHeader& header, const std::vector<Table>& tables,
                      const QString& path, QString* error) {
    if (!gui_available(error)) {
        return false;
    }
    auto writer = make_writer(path, qs(header.title));
    {
        Document doc(*writer);
        if (!doc.ok()) {
            if (error) {
                *error = QStringLiteral("cannot write %1").arg(path);
            }
            return false;
        }
        report_header(doc, header, {});
        for (const Table& t : tables) {
            doc.table(t);
        }
    }
    return finish(error);
}

}  // namespace est::reports
