#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QTranslator>
#include <QVariantList>
#include <memory>

namespace est::app {

/// Translates by English source text alone (the context is ignored), from a JSON object
/// {"English source": "translation"}. Strings without an entry stay in English.
class JsonTranslator : public QTranslator {
public:
    /// Reads a translation file; false (and empty) if it is missing or not a JSON object
    /// of strings.
    bool loadJson(const QString& path);
    [[nodiscard]] QString translate(const char* context, const char* source_text,
                                    const char* disambiguation, int n) const override;
    [[nodiscard]] bool isEmpty() const override { return table_.isEmpty(); }
    [[nodiscard]] const QHash<QString, QString>& table() const noexcept { return table_; }

private:
    QHash<QString, QString> table_;
};

/// The interface language. English is built in; Arabic comes from the translation file
/// :/i18n/ar.json and is written right to left. Changing the language installs the
/// translator on the application and emits `changed`; the window then retranslates
/// (QQmlEngine::retranslate) and mirrors its layout.
///
/// Stored values never change with the language: session states, shot statuses and data
/// sources stay the English identifiers in the database, in the controllers and in
/// reports. Only the screen shows them translated.
class Language : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString code READ code WRITE setCode NOTIFY changed)
    Q_PROPERTY(bool rightToLeft READ rightToLeft NOTIFY changed)
    Q_PROPERTY(QVariantList available READ available CONSTANT)

public:
    explicit Language(QObject* parent = nullptr);
    ~Language() override;

    [[nodiscard]] QString code() const { return code_; }
    [[nodiscard]] bool rightToLeft() const { return code_ == QStringLiteral("ar"); }
    /// [{code, name}] in each language's own name.
    [[nodiscard]] QVariantList available() const;
    /// "en" or "ar"; any other code is ignored and returns false.
    Q_INVOKABLE bool setCode(const QString& code);

    /// Codes this build can show.
    [[nodiscard]] static bool supported(const QString& code);

signals:
    void changed();

private:
    QString code_ = QStringLiteral("en");
    std::unique_ptr<JsonTranslator> translator_;
};

}  // namespace est::app
