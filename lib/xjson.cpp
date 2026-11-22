// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "xjson.h"

namespace ATProto {

static QString& removeBidiControlChars(QString& s)
{
    static const std::unordered_set<QChar> bidiControls = {
        QChar(0x200E), QChar(0x200F), // LRM, RLM
        QChar(0x202A), QChar(0x202B), QChar(0x202C), QChar(0x202D), QChar(0x202E), // LRE,RLE,PDF,LRO,RLO
        QChar(0x2066), QChar(0x2067), QChar(0x2068), QChar(0x2069), // LRI,RLI,FSI,PDI
        QChar(0x061C) // ALM
    };

    return s.removeIf([](QChar c){
        return bidiControls.contains(c);
    });
}

InvalidJsonException::InvalidJsonException(const QString& msg) :
    mMsg(msg)
{
}

const QString& InvalidJsonException::msg() const
{
    return mMsg;
}

void InvalidJsonException::raise() const
{
    throw *this;
}

InvalidJsonException *InvalidJsonException::clone() const
{
    return new InvalidJsonException(*this);
}

QJsonArray XJsonObject::toJsonArray(const std::vector<QString>& list)
{
    QJsonArray jsonArray;

    for (const auto& s : list)
        jsonArray.append(s);

    return jsonArray;
}

void XJsonObject::insertOptionalArray(QJsonObject& json, const QString& key, const std::vector<QString>& list)
{
    if (list.empty())
        json.remove(key);
    else
        json.insert(key, toJsonArray(list));
}

void XJsonObject::insertOptionalDateTime(QJsonObject& json, const QString& key, const std::optional<QDateTime>& value)
{
    if (!value)
        json.remove(key);
    else
        json.insert(key, value->toUTC().toString(Qt::ISODateWithMs));
}

XJsonObject::XJsonObject(const QJsonObject& obj) :
    mObject(obj)
{
}

QString XJsonObject::getRequiredString(const QString& key) const
{
    checkField(key, QJsonValue::String);
    QString s = mObject[key].toString();
    return removeBidiControlChars(s);
}

QByteArray XJsonObject::getRequiredBytes(const QString& key) const
{
    const auto bytesJson = getRequiredJsonObject(key);
    XJsonObject xjson(bytesJson);
    const QString base64 = xjson.getRequiredString("$bytes");
    return QByteArray::fromBase64(base64.toLatin1(), QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals);
}

int XJsonObject::getRequiredInt(const QString& key) const
{
    checkField(key, QJsonValue::Double);
    return mObject[key].toInt();
}

int XJsonObject::getRequiredDouble(const QString& key) const
{
    checkField(key, QJsonValue::Double);
    return mObject[key].toDouble();
}

bool XJsonObject::getRequiredBool(const QString& key) const
{
    checkField(key, QJsonValue::Bool);
    return mObject[key].toBool();
}

QDateTime XJsonObject::getRequiredDateTime(const QString& key) const
{
    checkField(key, QJsonValue::String);
    const QString value = mObject[key].toString();
    const QDateTime dateTime = QDateTime::fromString(value, Qt::ISODateWithMs);

    if (!dateTime.isValid())
        throw InvalidJsonException(QString("Invalid datetime: %1").arg(value));

    return dateTime;
}

QDate XJsonObject::getRequiredDate(const QString& key) const
{
    checkField(key, QJsonValue::String);
    const QString value = mObject[key].toString();
    const QDate date = QDate::fromString(value, Qt::ISODate);

    if (!date.isValid())
        throw InvalidJsonException(QString("Invalid date: %1").arg(value));

    return date;
}

QJsonObject XJsonObject::getRequiredJsonObject(const QString& key) const
{
    checkField(key, QJsonValue::Object);
    return mObject[key].toObject();
}

QJsonArray XJsonObject::getRequiredArray(const QString& key) const
{
    checkField(key, QJsonValue::Array);
    return mObject[key].toArray();
}

std::vector<QString> XJsonObject::getRequiredStringVector(const QString& key) const
{
    std::vector<QString> result;
    const auto jsonArray = getRequiredArray(key);
    result.reserve(jsonArray.size());

    for (const auto& strJson : jsonArray)
    {
        if (!strJson.isString())
        {
            qWarning() << "Invalid string vector:" << key << "in json:" << mObject;
            throw InvalidJsonException("Invalid string vector: " + key);
        }

        result.push_back(strJson.toString());
    }

    return result;
}

std::vector<QString> XJsonObject::getOptionalStringVector(const QString& key) const
{
    if (!mObject.contains(key))
        return {};

    return getRequiredStringVector(key);
}

QStringList XJsonObject::getRequiredStringList(const QString& key) const
{
    QStringList result;
    const auto jsonArray = getRequiredArray(key);
    result.reserve(jsonArray.size());

    for (const auto& strJson : jsonArray)
    {
        if (!strJson.isString())
        {
            qWarning() << "Invalid string list:" << key << "in json:" << mObject;
            throw InvalidJsonException("Invalid string list: " + key);
        }

        result.push_back(strJson.toString());
    }

    return result;
}

QStringList XJsonObject::getOptionalStringList(const QString& key) const
{
    if (!mObject.contains(key))
        return {};

    return getRequiredStringList(key);
}

std::optional<QString> XJsonObject::getOptionalString(const QString& key) const
{
    if (mObject.contains(key))
    {
        QString s = mObject[key].toString();
        return removeBidiControlChars(s);
    }

    return {};
}

QString XJsonObject::getOptionalString(const QString& key, const QString& dflt) const
{
    if (mObject.contains(key))
        return mObject[key].toString(dflt);

    return dflt;
}

std::optional<QByteArray> XJsonObject::getOptionalBytes(const QString& key) const
{
    if (mObject.contains(key))
        return getRequiredBytes(key);

    return {};
}

std::optional<int> XJsonObject::getOptionalInt(const QString& key) const
{
    if (mObject.contains(key))
        return mObject[key].toInt();

    return {};
}

int XJsonObject::getOptionalInt(const QString& key, int dflt) const
{
    if (mObject.contains(key))
        return mObject[key].toInt(dflt);

    return dflt;
}

std::optional<qint64> XJsonObject::getOptionalInt64(const QString& key) const
{
    if (mObject.contains(key))
        return mObject[key].toInteger();

    return {};
}

qint64 XJsonObject::getOptionalInt64(const QString& key, qint64 dflt) const
{
    if (mObject.contains(key))
        return mObject[key].toInteger(dflt);

    return dflt;
}

std::optional<bool> XJsonObject::getOptionalBool(const QString& key) const
{
    if (mObject.contains(key))
        return mObject[key].toBool();

    return {};
}

bool XJsonObject::getOptionalBool(const QString& key, bool dflt) const
{
    if (mObject.contains(key))
        return mObject[key].toBool(dflt);

    return dflt;
}

std::optional<QDateTime> XJsonObject::getOptionalDateTime(const QString& key) const
{
    if (mObject.contains(key))
        return getRequiredDateTime(key);

    return {};
}

QDateTime XJsonObject::getOptionalDateTime(const QString& key, QDateTime dflt) const
{
    if (mObject.contains(key))
        return getRequiredDateTime(key);

    return dflt;
}

QUrl XJsonObject::getOptionalUrl(const QString& key) const
{
    const QString value = mObject[key].toString();
    const QUrl url(value);

    if (!url.isValid())
        return {};

    return url;
}

std::optional<QJsonObject> XJsonObject::getOptionalJsonObject(const QString& key) const
{
    if (mObject.contains(key))
        return mObject[key].toObject();

    return {};
}

std::optional<QJsonArray> XJsonObject::getOptionalArray(const QString& key) const
{
    if (mObject.contains(key))
        return mObject[key].toArray();

    return {};
}

void XJsonObject::checkField(const QString& key, QJsonValue::Type type) const
{
    if (!mObject.contains(key))
    {
        qWarning() << "Field missing:" << key << mObject;
        throw InvalidJsonException(QString("JSON field missing: %1").arg(key));
    }

    if (mObject.value(key).type() != type)
    {
        qWarning() << "Field:" << key << "has wrong type:" << mObject;
        throw InvalidJsonException(QString("JSON field %1 does not have type: %2").arg(key).arg(type));
    }
}

}
