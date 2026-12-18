#include "est/app/language.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

namespace est::app {

bool JsonTranslator::loadJson(const QString& path) {
    table_.clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject object = doc.object();
    QHash<QString, QString> table;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (!it.value().isString()) {
            return false;
        }
        table.insert(it.key(), it.value().toString());
    }
    table_ = std::move(table);
    return true;
}

QString JsonTranslator::translate(const char* /*context*/, const char* source_text,
                                  const char* /*disambiguation*/, int /*n*/) const {
    if (source_text == nullptr) {
        return {};
    }
    return table_.value(QString::fromUtf8(source_text));
}

Language::Language(QObject* parent) : QObject(parent) {}

Language::~Language() {
    if (translator_ && QCoreApplication::instance() != nullptr) {
        QCoreApplication::removeTranslator(translator_.get());
    }
}

bool Language::supported(const QString& code) {
    return code == QStringLiteral("en") || code == QStringLiteral("ar");
}

QVariantList Language::available() const {
    return {QVariantMap{{QStringLiteral("code"), QStringLiteral("en")},
                        {QStringLiteral("name"), QStringLiteral("English")}},
            QVariantMap{
                {QStringLiteral("code"), QStringLiteral("ar")},
                {QStringLiteral("name"), QStringView(u"\u0627\u0644\u0639\u0631\u0628\u064A\u0629")
                                             .toString()}}};  // "Arabic" in Arabic
}

bool Language::setCode(const QString& code) {
    if (!supported(code)) {
        return false;
    }
    if (code == code_) {
        return true;
    }
    if (translator_) {
        QCoreApplication::removeTranslator(translator_.get());
        translator_.reset();
    }
    if (code != QStringLiteral("en")) {
        auto translator = std::make_unique<JsonTranslator>();
        if (!translator->loadJson(QStringLiteral(":/i18n/%1.json").arg(code))) {
            return false;
        }
        QCoreApplication::installTranslator(translator.get());
        translator_ = std::move(translator);
    }
    code_ = code;
    emit changed();
    return true;
}

}  // namespace est::app
