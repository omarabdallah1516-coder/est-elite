#include "report_export.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QSaveFile>

#include <exception>

#include "est/reports/csv.hpp"
#include "est/reports/xlsx.hpp"

namespace est::app::detail {
namespace {

QString safe(const QString& text) {
    QString out;
    for (const QChar ch : text) {
        out += (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_'))
                   ? ch
                   : QLatin1Char('-');
    }
    return out.isEmpty() ? QStringLiteral("report") : out;
}

bool write_file(const QString& path, const QByteArray& data, QString* error) {
    QSaveFile file(path);  // atomic: no half-written report on failure
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        *error = QCoreApplication::translate("Report", "cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

}  // namespace

QString export_report(const QString& directory, const QString& stem, const QString& format,
                      const std::vector<reports::Table>& tables,
                      const std::function<bool(const QString&, QString*)>& write_pdf,
                      QString* error) {
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        *error = QCoreApplication::translate("Report", "cannot create the reports folder %1").arg(directory);
        return {};
    }
    const QString base =
        QDir(directory).filePath(safe(stem) + QLatin1Char('-') +
                                 QDateTime::currentDateTimeUtc().toString(
                                     QStringLiteral("yyyyMMdd-HHmmss")));
    try {
        if (format == QStringLiteral("PDF")) {
            const QString path = base + QStringLiteral(".pdf");
            return write_pdf(path, error) ? path : QString();
        }
        if (format == QStringLiteral("XLSX")) {
            const auto bytes = reports::to_xlsx(tables);
            const QString path = base + QStringLiteral(".xlsx");
            return write_file(path,
                              QByteArray(reinterpret_cast<const char*>(bytes.data()),
                                         static_cast<qsizetype>(bytes.size())),
                              error)
                       ? path
                       : QString();
        }
        if (format == QStringLiteral("CSV")) {
            QString first;
            for (const auto& t : tables) {
                const QString path = base + QLatin1Char('-') +
                                     safe(QString::fromStdString(t.title)) +
                                     QStringLiteral(".csv");
                if (!write_file(path, QByteArray::fromStdString(reports::to_csv(t)), error)) {
                    return {};
                }
                if (first.isEmpty()) {
                    first = path;
                }
            }
            return first;
        }
    } catch (const std::exception& e) {
        *error = QString::fromUtf8(e.what());
        return {};
    }
    *error = QCoreApplication::translate("Report", "unknown report format %1 (PDF, XLSX or CSV)").arg(format);
    return {};
}

}  // namespace est::app::detail
