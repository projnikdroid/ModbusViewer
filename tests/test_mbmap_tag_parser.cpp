#include <QBuffer>
#include <QTest>

#include "importer/MbmapTagParser.h"

using namespace ModbusViewer::Core;

namespace {
TagParseResult parseText(const QByteArray &text)
{
    QByteArray data = text;
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    return MbmapTagParser().parse(buffer);
}

TagParseResult parseRegisters(const QByteArray &fileKeys, const QByteArray &registers)
{
    return parseText("{ \"mbmap\": 2, " + fileKeys + " \"registers\": [" + registers + "] }");
}
} // namespace

class MbmapTagParserTest : public QObject
{
    Q_OBJECT

private slots:
    void mapsAreaAddressTypeScaleOffsetAndUnit();
    void bitAreasTakeNameAndDescriptionOnly();
    void addressBaseOneBecomesThePduAddress();
    void fileByteAndWordOrderPickTheByteOrder();
    void aRegisterOverridesTheFileOrder();
    void unsupportedRegistersAreSkippedWithAnError();
    void aLittleByteOrderOnA16BitValueIsSkipped();
    void aBadRegisterDoesNotAbortTheRest();
    void otherVersionsAndBadFilesProduceFileLevelErrors();
};

void MbmapTagParserTest::mapsAreaAddressTypeScaleOffsetAndUnit()
{
    const TagParseResult result = parseRegisters("", R"(
        { "name": "Voltage", "area": "input", "address": 0, "type": "float32", "unit": "V",
          "description": "RMS voltage" },
        { "name": "Frequency", "area": "input", "address": 70, "type": "uint16", "scale": 0.01,
          "offset": 1.5, "unit": "Hz" },
        { "name": "Temperature", "area": "holding", "address": 8, "type": "int16" },
        { "name": "Energy", "area": "holding", "address": 256, "type": "uint32" },
        { "name": "Offset", "area": "holding", "address": 300, "type": "int32" })");

    QCOMPARE(result.errors.size(), 0);
    QCOMPARE(result.tags.size(), 5);
    QCOMPARE(result.tags.at(0).label, QStringLiteral("Voltage"));
    QCOMPARE(result.tags.at(0).registerType, RegisterType::InputRegister);
    QCOMPARE(result.tags.at(0).format.format, DisplayFormat::Float32);
    QCOMPARE(result.tags.at(0).format.unit, QStringLiteral("V"));
    QCOMPARE(result.tags.at(0).description, QStringLiteral("RMS voltage"));
    QCOMPARE(result.tags.at(1).address, 70);
    QCOMPARE(result.tags.at(1).format.format, DisplayFormat::UnsignedDecimal);
    QCOMPARE(result.tags.at(1).format.scale, 0.01);
    QCOMPARE(result.tags.at(1).format.offset, 1.5);
    QCOMPARE(result.tags.at(2).registerType, RegisterType::HoldingRegister);
    QCOMPARE(result.tags.at(2).format.format, DisplayFormat::SignedDecimal);
    QCOMPARE(result.tags.at(3).format.format, DisplayFormat::Int32Unsigned);
    QCOMPARE(result.tags.at(4).format.format, DisplayFormat::Int32Signed);
}

void MbmapTagParserTest::bitAreasTakeNameAndDescriptionOnly()
{
    const TagParseResult result = parseRegisters("", R"(
        { "name": "Reset", "area": "coil", "address": 0, "type": "bool", "description": "Write 1" },
        { "name": "Alarm", "area": "discrete", "address": 3, "type": "bool" })");

    QCOMPARE(result.errors.size(), 0);
    QCOMPARE(result.tags.size(), 2);
    QCOMPARE(result.tags.at(0).registerType, RegisterType::Coil);
    QCOMPARE(result.tags.at(0).description, QStringLiteral("Write 1"));
    QCOMPARE(result.tags.at(1).registerType, RegisterType::DiscreteInput);
    QCOMPARE(result.tags.at(1).address, 3);
}

void MbmapTagParserTest::addressBaseOneBecomesThePduAddress()
{
    const TagParseResult result = parseRegisters(R"("address_base": 1,)", R"(
        { "name": "First", "area": "holding", "address": 1, "type": "uint16" })");

    QCOMPARE(result.errors.size(), 0);
    QCOMPARE(result.tags.at(0).address, 0);
}

void MbmapTagParserTest::fileByteAndWordOrderPickTheByteOrder()
{
    const QByteArray register32 =
        R"({ "name": "X", "area": "holding", "address": 0, "type": "int32" })";

    QCOMPARE(parseRegisters("", register32).tags.at(0).format.byteOrder, ByteOrder::ABCD);
    QCOMPARE(parseRegisters(R"("word_order": "little",)", register32).tags.at(0).format.byteOrder,
             ByteOrder::CDAB);
    QCOMPARE(parseRegisters(R"("byte_order": "little",)", register32).tags.at(0).format.byteOrder,
             ByteOrder::BADC);
    QCOMPARE(parseRegisters(R"("byte_order": "little", "word_order": "little",)", register32)
                 .tags.at(0).format.byteOrder,
             ByteOrder::DCBA);
}

void MbmapTagParserTest::aRegisterOverridesTheFileOrder()
{
    const TagParseResult result = parseRegisters(R"("word_order": "little",)", R"(
        { "name": "X", "area": "holding", "address": 0, "type": "float32", "word_order": "big" })");

    QCOMPARE(result.errors.size(), 0);
    QCOMPARE(result.tags.at(0).format.byteOrder, ByteOrder::ABCD);
}

void MbmapTagParserTest::unsupportedRegistersAreSkippedWithAnError()
{
    const TagParseResult result = parseRegisters("", R"(
        { "name": "Wide", "area": "holding", "address": 0, "type": "float64" },
        { "name": "Serial", "area": "holding", "address": 4, "type": "string", "length": 8 },
        { "name": "Relay", "area": "holding", "address": 12, "type": "bool", "bit": 3 },
        { "name": "Field", "area": "holding", "address": 13, "type": "uint16", "bit": 4, "bits": 4 },
        { "name": "Power", "area": "holding", "address": 14, "type": "int16", "scale_factor": "W_SF" })");

    QCOMPARE(result.tags.size(), 0);
    QCOMPARE(result.errors.size(), 5);
}

void MbmapTagParserTest::aLittleByteOrderOnA16BitValueIsSkipped()
{
    const TagParseResult result = parseRegisters(R"("byte_order": "little",)", R"(
        { "name": "Swapped", "area": "holding", "address": 0, "type": "uint16" })");

    QCOMPARE(result.tags.size(), 0);
    QCOMPARE(result.errors.size(), 1);
}

void MbmapTagParserTest::aBadRegisterDoesNotAbortTheRest()
{
    const TagParseResult result = parseRegisters("", R"(
        { "name": "Nowhere", "area": "nowhere", "address": 0, "type": "uint16" },
        { "area": "holding", "address": 1, "type": "uint16" },
        "not an object",
        { "name": "Good", "area": "holding", "address": 2, "type": "uint16" })");

    QCOMPARE(result.tags.size(), 1);
    QCOMPARE(result.tags.at(0).label, QStringLiteral("Good"));
    QCOMPARE(result.errors.size(), 3);
}

void MbmapTagParserTest::otherVersionsAndBadFilesProduceFileLevelErrors()
{
    QCOMPARE(parseText(R"({ "mbmap": 1, "registers": [] })").errors.size(), 1);
    QCOMPARE(parseText(R"([1, 2])").errors.size(), 1);
    QCOMPARE(parseText("{ not json").errors.size(), 1);
    QCOMPARE(parseText(R"({ "mbmap": 2 })").errors.size(), 1);
}

QTEST_APPLESS_MAIN(MbmapTagParserTest)
#include "test_mbmap_tag_parser.moc"
