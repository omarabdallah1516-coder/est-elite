// The interface language: the Arabic translation covers every string the window and the
// controllers mark for translation, and switching language changes texts but never the
// stored values.

#include "est/app/language.hpp"

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

#include "../data/test_support.hpp"
#include "est/app/range_controller.hpp"

namespace {

/// The C-style string literals at the start of `text` from `pos`, joined (adjacent
/// literals, as in "a" "b"); advances pos past them. Handles \" and \\ escapes.
QString read_literals(const QString& text, qsizetype& pos) {
    QString out;
    for (;;) {
        while (pos < text.size() && text[pos].isSpace()) {
            ++pos;
        }
        if (pos >= text.size() || text[pos] != QLatin1Char('"')) {
            return out;
        }
        ++pos;
        while (pos < text.size() && text[pos] != QLatin1Char('"')) {
            if (text[pos] == QLatin1Char('\\') && pos + 1 < text.size()) {
                ++pos;
            }
            out += text[pos++];
        }
        ++pos;  // closing quote
    }
}

/// Every string marked for translation in the window (qsTr) and the application layer
/// (tr, QCoreApplication::translate).
QSet<QString> marked_strings() {
    const QDir root(QStringLiteral(EST_SOURCE_DIR));
    QStringList files;
    for (const QString& f :
         QDir(root.filePath(QStringLiteral("apps/est-desktop/qml")))
             .entryList({QStringLiteral("*.qml"), QStringLiteral("*.js")}, QDir::Files)) {
        files << root.filePath(QStringLiteral("apps/est-desktop/qml/") + f);
    }
    for (const QString& f : QDir(root.filePath(QStringLiteral("libs/app/src")))
                                .entryList({QStringLiteral("*.cpp")}, QDir::Files)) {
        files << root.filePath(QStringLiteral("libs/app/src/") + f);
    }
    EXPECT_GE(files.size(), 10);

    // tr( and qsTr( not preceded by a name character; translate("context", ...
    static const QRegularExpression call(
        QStringLiteral(R"((?<![\w.:])(qsTr|tr)\(|translate\(\s*"[^"]*"\s*,)"));
    QSet<QString> out;
    for (const QString& path : files) {
        QFile file(path);
        EXPECT_TRUE(file.open(QIODevice::ReadOnly)) << path.toStdString();
        const QString text = QString::fromUtf8(file.readAll());
        auto it = call.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            qsizetype pos = m.capturedEnd();
            const QString s = read_literals(text, pos);
            EXPECT_FALSE(s.isEmpty()) << "a translated text that is not a plain literal in "
                                      << path.toStdString() << " at " << m.capturedStart();
            out.insert(s);
        }
    }
    return out;
}

QStringList placeholders(const QString& s) {
    static const QRegularExpression re(QStringLiteral("%\\d"));
    QStringList out;
    auto it = re.globalMatch(s);
    while (it.hasNext()) {
        out << it.next().captured();
    }
    out.sort();
    return out;
}

bool has_arabic(const QString& text) {
    return std::any_of(text.begin(), text.end(),
                       [](QChar c) { return c.unicode() >= 0x0600 && c.unicode() <= 0x06FF; });
}

}  // namespace

TEST(Language, ArabicTranslatesEveryMarkedStringAndNothingElse) {
    est::app::JsonTranslator arabic;
    ASSERT_TRUE(arabic.loadJson(QStringLiteral(":/i18n/ar.json")));
    const QSet<QString> marked = marked_strings();
    ASSERT_GT(marked.size(), 100);

    for (const QString& s : marked) {
        ASSERT_TRUE(arabic.table().contains(s)) << "no Arabic for: " << s.toStdString();
    }
    for (auto it = arabic.table().begin(); it != arabic.table().end(); ++it) {
        EXPECT_TRUE(marked.contains(it.key()))
            << "translation no longer used: " << it.key().toStdString();
        EXPECT_TRUE(has_arabic(it.value())) << it.key().toStdString();
        EXPECT_EQ(placeholders(it.key()), placeholders(it.value()))
            << "placeholders differ: " << it.key().toStdString();
    }
}

TEST(Language, SwitchesTheApplicationTranslator) {
    est::app::Language language;
    int changed = 0;
    QObject::connect(&language, &est::app::Language::changed, [&changed] { ++changed; });
    EXPECT_EQ(language.code(), QStringLiteral("en"));
    EXPECT_FALSE(language.rightToLeft());
    EXPECT_EQ(QCoreApplication::translate("any", "Connect"), QStringLiteral("Connect"));

    ASSERT_TRUE(language.setCode(QStringLiteral("ar")));
    EXPECT_TRUE(language.rightToLeft());
    EXPECT_TRUE(has_arabic(QCoreApplication::translate("any", "Connect")));
    // Not in the file: stays English.
    EXPECT_EQ(QCoreApplication::translate("any", "not a known text"),
              QStringLiteral("not a known text"));

    EXPECT_FALSE(language.setCode(QStringLiteral("fr")));
    EXPECT_EQ(language.code(), QStringLiteral("ar"));

    ASSERT_TRUE(language.setCode(QStringLiteral("en")));
    EXPECT_EQ(QCoreApplication::translate("any", "Connect"), QStringLiteral("Connect"));
    EXPECT_EQ(changed, 2);
    EXPECT_EQ(language.available().size(), 2);
}

TEST(Language, TheRangeRetranslatesItsTextsButNotItsValues) {
    est::test::TempDir dir;
    est::app::RangeController::Options o;
    o.database_path = QString::fromStdString((dir.path() / "est.db").string());
    o.discovery_port = 0;
    o.language = QStringLiteral("ar");
    est::app::RangeController range(o);
    est::app::StationController& station = *range.station(0);
    EXPECT_TRUE(has_arabic(station.stationName()));
    EXPECT_TRUE(has_arabic(station.calibrationText()));
    EXPECT_EQ(station.connectionState(), QStringLiteral("Disconnected"));  // a value
    EXPECT_EQ(station.sessionState(), QStringLiteral("NONE"));

    EXPECT_FALSE(range.removeStation(0));
    EXPECT_TRUE(has_arabic(range.lastError())) << range.lastError().toStdString();

    int renamed = 0;
    QObject::connect(&station, &est::app::StationController::nameChanged,
                     [&renamed] { ++renamed; });
    ASSERT_TRUE(range.language()->setCode(QStringLiteral("en")));
    EXPECT_EQ(renamed, 1);
    EXPECT_EQ(station.stationName(), QStringLiteral("Station 1"));
    EXPECT_EQ(station.calibrationText(), QStringLiteral("Not calibrated: nominal sensor layout"));
}
