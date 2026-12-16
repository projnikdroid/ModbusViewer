#include "MbmapTagParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMap>

#include "importer/TagRowParser.h"

namespace ModbusViewer::Core {

namespace {

constexpr int SupportedMbmapVersion = 2;

// Which byte order a register's byte_order/word_order pair means, from the wire
// table in SPEC.md section 6: big/big is ABCD, word-swapped is CDAB, byte-swapped
// is BADC, little/little is DCBA.
QString byteOrderName(bool littleBytes, bool littleWords)
{
    if (littleBytes)
        return littleWords ? QStringLiteral("DCBA") : QStringLiteral("BADC");
    return littleWords ? QStringLiteral("CDAB") : QStringLiteral("ABCD");
}

// The display format for an mbmap type, or an empty string when the app has none.
QString displayFormatName(const QString &type)
{
    if (type == QLatin1String("int16")) return QStringLiteral("SignedDecimal");
    if (type == QLatin1String("uint16")) return QStringLiteral("UnsignedDecimal");
    if (type == QLatin1String("int32")) return QStringLiteral("Int32Signed");
    if (type == QLatin1String("uint32")) return QStringLiteral("Int32Unsigned");
    if (type == QLatin1String("float32")) return QStringLiteral("Float32");
    return {};
}

bool isRegisterPair(const QString &type)
{
    return type == QLatin1String("int32") || type == QLatin1String("uint32")
        || type == QLatin1String("float32");
}

QString registerTypeName(const QString &area)
{
    if (area == QLatin1String("coil")) return QStringLiteral("Coil");
    if (area == QLatin1String("discrete")) return QStringLiteral("DiscreteInput");
    if (area == QLatin1String("input")) return QStringLiteral("InputRegister");
    if (area == QLatin1String("holding")) return QStringLiteral("HoldingRegister");
    return {};
}

bool isWholeNumber(const QJsonValue &value)
{
    return value.isDouble() && value.toDouble() == static_cast<qint64>(value.toDouble());
}

bool isLittle(const QJsonValue &value, bool fallback)
{
    return value.isString() ? value.toString() == QLatin1String("little") : fallback;
}

QString describe(int index, const QJsonObject &object)
{
    const QString name = object.value(QStringLiteral("name")).toString();
    return name.isEmpty() ? QStringLiteral("Register %1").arg(index + 1)
                          : QStringLiteral("Register %1 '%2'").arg(index + 1).arg(name);
}

} // namespace

TagParseResult MbmapTagParser::parse(QIODevice &device) const
{
    TagParseResult result;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(device.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.errors.append(QStringLiteral("Invalid JSON: %1").arg(parseError.errorString()));
        return result;
    }
    if (!doc.isObject()) {
        result.errors.append(QStringLiteral("Expected a JSON object at the root"));
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("mbmap")).toInt(-1) != SupportedMbmapVersion) {
        result.errors.append(QStringLiteral("Only .mbmap version %1 can be imported")
                                 .arg(SupportedMbmapVersion));
        return result;
    }
    if (!root.value(QStringLiteral("registers")).isArray()) {
        result.errors.append(QStringLiteral("Missing 'registers' array"));
        return result;
    }

    const int addressBase = root.value(QStringLiteral("address_base")).toInt(0);
    const bool fileLittleBytes = isLittle(root.value(QStringLiteral("byte_order")), false);
    const bool fileLittleWords = isLittle(root.value(QStringLiteral("word_order")), false);

    const QJsonArray registers = root.value(QStringLiteral("registers")).toArray();
    for (int i = 0; i < registers.size(); ++i) {
        if (!registers.at(i).isObject()) {
            result.errors.append(QStringLiteral("Register %1: not an object").arg(i + 1));
            continue;
        }
        const QJsonObject object = registers.at(i).toObject();
        const QString who = describe(i, object);

        const QString area = object.value(QStringLiteral("area")).toString();
        const QString registerType = registerTypeName(area);
        if (registerType.isEmpty()) {
            result.errors.append(QStringLiteral("%1: unrecognized area '%2'").arg(who, area));
            continue;
        }

        const QJsonValue addressValue = object.value(QStringLiteral("address"));
        if (!isWholeNumber(addressValue)) {
            result.errors.append(QStringLiteral("%1: invalid address").arg(who));
            continue;
        }

        QMap<QString, QString> fields;
        fields[QStringLiteral("label")] = object.value(QStringLiteral("name")).toString();
        fields[QStringLiteral("registertype")] = registerType;
        fields[QStringLiteral("address")] = QString::number(addressValue.toInt() - addressBase);
        fields[QStringLiteral("description")] = object.value(QStringLiteral("description")).toString();

        const bool isBitArea = area == QLatin1String("coil") || area == QLatin1String("discrete");
        if (!isBitArea) {
            const QString type = object.value(QStringLiteral("type")).toString();
            const QString format = displayFormatName(type);
            if (object.contains(QStringLiteral("bit")) || type == QLatin1String("bool")) {
                result.errors.append(QStringLiteral("%1: a single bit of a register is not supported").arg(who));
                continue;
            }
            if (format.isEmpty()) {
                result.errors.append(QStringLiteral("%1: type '%2' is not supported").arg(who, type));
                continue;
            }
            if (object.contains(QStringLiteral("scale_factor"))) {
                result.errors.append(QStringLiteral("%1: a scale_factor register is not supported").arg(who));
                continue;
            }

            const bool littleBytes = isLittle(object.value(QStringLiteral("byte_order")), fileLittleBytes);
            const bool littleWords = isLittle(object.value(QStringLiteral("word_order")), fileLittleWords);
            const bool pair = isRegisterPair(type);
            if (!pair && littleBytes) {
                result.errors.append(QStringLiteral("%1: a little byte_order on a 16-bit value is not supported").arg(who));
                continue;
            }

            fields[QStringLiteral("format")] = format;
            if (pair)
                fields[QStringLiteral("byteorder")] = byteOrderName(littleBytes, littleWords);
            fields[QStringLiteral("scale")] = object.value(QStringLiteral("scale")).toVariant().toString();
            fields[QStringLiteral("offset")] = object.value(QStringLiteral("offset")).toVariant().toString();
            fields[QStringLiteral("unit")] = object.value(QStringLiteral("unit")).toString();
        }

        const TagRowParseOutcome outcome = parseTagRow(fields);
        if (outcome.ok)
            result.tags.append(outcome.tag);
        else
            result.errors.append(QStringLiteral("%1: %2").arg(who, outcome.error));
    }

    return result;
}

} // namespace ModbusViewer::Core
