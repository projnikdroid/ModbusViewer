#pragma once

#include "importer/ITagFileParser.h"

namespace ModbusViewer::Core {

// Reads a `.mbmap` register map (version 2 of the open format at
// https://github.com/nobrega8/mbmap-library, SPEC.md): one JSON object per device
// model, with a "registers" array. Each register is turned into the field map
// parseTagRow() takes, so validation is shared with CsvTagParser/JsonTagParser.
//
// A register the app cannot show correctly is skipped with an error, never
// imported wrong: 64-bit and string types, a single bit of a register, a
// scale_factor register, and a little byte_order on a 16-bit value. Connection
// settings and translation tables in the file are not read.
class MbmapTagParser : public ITagFileParser
{
public:
    TagParseResult parse(QIODevice &device) const override;
};

} // namespace ModbusViewer::Core
