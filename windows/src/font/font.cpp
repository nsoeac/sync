#include "font.hpp"

#include "../lib/lib.hpp"

#include <common/log/log.hpp>

namespace otf {

bool Font::Glyf::on_curve(uint16_t point_index) const {
    assert(!endPtsOfContours.empty());
    assert(point_index <= endPtsOfContours.back());

    bool result = flags[point_index] & std::to_underlying(Simple_Flags::On_Curve_Point);
    return result;
}

std::vector<int16_t> Font::read_coords(lib::reader &reader, const std::vector<uint8_t> &flags, int16_t min, int16_t max, Glyf::Simple_Flags short_flag, Glyf::Simple_Flags same_flag) {
    std::vector<int16_t> coords;
    coords.reserve(flags.size());
    for (size_t i = 0; i < flags.size(); i++) {
        int16_t delta = 0;
        uint8_t flag = flags[i];
        if (flag & std::to_underlying(short_flag)) {
            uint8_t value = reader.get<uint8_t>();
            bool is_positive = flag & std::to_underlying(same_flag);
            delta = (int16_t)value * (is_positive ? 1 : -1);
        } else if (!(flag & std::to_underlying(same_flag))) {
            delta = reader.get_bs<int16_t>();
        }

        int16_t coordinate = ((i == 0) ? 0 : coords[i - 1]) + delta;
        assert(coordinate >= min);
        assert(coordinate <= max);

        coords.push_back(coordinate);
    }

    return coords;
}

bool Font::go_to(lib::reader &reader, Tag tag, size_t offset) {
    for (const auto &record : directory) {
        if (record.tableTag == tag) {
            reader.set_position(record.offset + offset);
            return true;
        }
    }

    std::println("Tag not found: {:4s}", (char *)&tag);
    return false;
}

bool Font::parse_table_directory(lib::reader &reader) {
    uint32_t sfntVersion = reader.get<uint32_t>();

    if (sfntVersion != std::byteswap(0x00010000u)) {
        std::println("Invalid sfntVersion");
        return false;
    }

    uint16_t numTables = reader.get_bs<uint16_t>();
    {
        uint16_t searchRange = reader.get_bs<uint16_t>();
        uint16_t entrySelector = reader.get_bs<uint16_t>();
        uint16_t rangeShift = reader.get_bs<uint16_t>();
        std::ignore = searchRange;
        std::ignore = entrySelector;
        std::ignore = rangeShift;
    }

    directory.reserve(numTables);
    for (uint16_t i = 0; i < numTables; i++) {
        Table_Record record = {};
        record.tableTag = (Tag)reader.get<uint32_t>();
        record.checksum = reader.get_bs<uint32_t>();
        record.offset = reader.get_bs<uint32_t>();
        record.length = reader.get_bs<uint32_t>();
        directory.push_back(record);
    }

    return true;
}

bool Font::parse_cmap(lib::reader &reader) {
    if (!go_to(reader, Tag::cmap)) {
        return false;
    }

    uint16_t version = reader.get_bs<uint16_t>();

    if (version != 0) {
        std::println("Invalid cmap version");
        return false;
    }

    uint16_t numTables = reader.get_bs<uint16_t>();

    std::vector<Cmap::Encoding_Record> encoding_records;
    encoding_records.reserve(numTables);
    for (uint16_t i = 0; i < numTables; i++) {
        Cmap::Encoding_Record record;
        record.platformID = (Cmap::Platform_ID)reader.get_bs<uint16_t>();
        record.encodingID = reader.get_bs<uint16_t>();
        record.subtableOffset = reader.get_bs<uint32_t>();
        encoding_records.push_back(record);
    }

    for (const Cmap::Encoding_Record &record : encoding_records) {
        go_to(reader, Tag::cmap, record.subtableOffset);
        size_t cmap_subtable_start_position = reader.position();

        Cmap::Format format = (Cmap::Format)reader.get_bs<uint16_t>();

        using enum Cmap::Format;
        switch (format) {
        case Byte_Encoding_Table: {
            Cmap::Byte_Encoding_Table byte_encoding_table;
            byte_encoding_table.glyphIdArray.reserve(256);

            {
                uint16_t length = reader.get_bs<uint16_t>();
                uint16_t language = reader.get_bs<uint16_t>();

                std::ignore = length;
                std::ignore = language;
            }

            for (int i = 0; i < 256; i++) {
                uint8_t glyph_index = reader.get<uint8_t>();
                byte_encoding_table.glyphIdArray.push_back(glyph_index);
            }

            cmap.byte_encoding_tables.push_back(std::move(byte_encoding_table));
            break;
        }
        case Segment_Mapping_To_Delta_Values: {
            Cmap::Segment_Mapping_To_Delta_Values segment_mapping_to_delta_values;

            uint16_t length = reader.get_bs<uint16_t>();

            {
                uint16_t language = reader.get_bs<uint16_t>();
                std::ignore = language;
            }

            uint16_t segCountX2 = reader.get_bs<uint16_t>();

            if ((segCountX2 % 2) != 0) {
                std::println("segCountX2 is invalid");
                return false;
            }

            uint16_t segCount = segCountX2 / 2;

            {
                uint16_t searchRange = reader.get_bs<uint16_t>();
                uint16_t entrySelector = reader.get_bs<uint16_t>();
                uint16_t rangeShift = reader.get_bs<uint16_t>();
                std::ignore = searchRange;
                std::ignore = entrySelector;
                std::ignore = rangeShift;
            }

            segment_mapping_to_delta_values.endCode.reserve(segCount);
            segment_mapping_to_delta_values.startCode.reserve(segCount);
            segment_mapping_to_delta_values.idDelta.reserve(segCount);
            segment_mapping_to_delta_values.idRangeOffset.reserve(segCount);
            segment_mapping_to_delta_values.glyphIdArray.reserve(segCount);

            for (uint16_t i = 0; i < segCount; i++) {
                uint16_t end_code = reader.get_bs<uint16_t>();
                segment_mapping_to_delta_values.endCode.push_back(end_code);
            }

            if (segment_mapping_to_delta_values.endCode.back() != 0xFFFF) {
                std::println("Last endCode of segment mapping to delta values is invalid");
                return false;
            }

            uint16_t reservedPad = reader.get<uint16_t>();

            if (reservedPad != 0) {
                std::println("reservedPad is invalid");
                return false;
            }

            for (uint16_t i = 0; i < segCount; i++) {
                uint16_t start_code = reader.get_bs<uint16_t>();
                segment_mapping_to_delta_values.startCode.push_back(start_code);
            }
            for (uint16_t i = 0; i < segCount; i++) {
                int16_t id_delta = reader.get_bs<int16_t>();
                segment_mapping_to_delta_values.idDelta.push_back(id_delta);
            }
            for (uint16_t i = 0; i < segCount; i++) {
                uint16_t id_range_offset = reader.get_bs<uint16_t>();
                segment_mapping_to_delta_values.idRangeOffset.push_back(id_range_offset);
            }

            size_t end_offset = cmap_subtable_start_position + length;

            while (reader.position() < end_offset) {
                uint16_t glyph_id = reader.get_bs<uint16_t>();
                segment_mapping_to_delta_values.glyphIdArray.push_back(glyph_id);
            }

            cmap.segment_mappings_to_delta_values.push_back(std::move(segment_mapping_to_delta_values));
            break;
        }
        case Trimmed_Table_Mapping: {
            Cmap::Trimmed_Table_Mapping trimmed_table_mapping;

            {
                uint16_t length = reader.get_bs<uint16_t>();
                uint16_t language = reader.get_bs<uint16_t>();

                std::ignore = length;
                std::ignore = language;
            }

            trimmed_table_mapping.firstCode = reader.get_bs<uint16_t>();
            uint16_t entryCount = reader.get_bs<uint16_t>();
            trimmed_table_mapping.glyphIdArray.reserve(entryCount);

            for (uint16_t i = 0; i < entryCount; i++) {
                uint16_t glyph_id = reader.get_bs<uint16_t>();
                trimmed_table_mapping.glyphIdArray.push_back(glyph_id);
            }

            cmap.trimmed_table_mappings.push_back(std::move(trimmed_table_mapping));
            break;
        }
        case Segmented_Coverage: {
            Cmap::Segmented_Coverage segmented_coverage;
            uint16_t reserved = reader.get<uint16_t>();
            uint32_t length = reader.get_bs<uint32_t>();
            uint32_t language = reader.get<uint32_t>();
            std::ignore = reserved;
            std::ignore = length;
            std::ignore = language;
            uint32_t numGroups = reader.get_bs<uint32_t>();
            segmented_coverage.sequential_map_groups.reserve(numGroups);
            for (size_t i = 0; i < numGroups; i++) {
                Cmap::Sequential_Map_Group group;
                group.startCharCode = reader.get_bs<uint32_t>();
                group.endCharCode = reader.get_bs<uint32_t>();
                group.startGlyphID = reader.get_bs<uint32_t>();
                segmented_coverage.sequential_map_groups.push_back(group);
            }

            cmap.segmented_coverages.push_back(std::move(segmented_coverage));
            break;
        }
        case Unicode_Variation_Sequences: {
            assert(record.platformID == Cmap::Platform_ID::Unicode);
            assert(record.encodingID == std::to_underlying(Cmap::Unicode_Encoding_ID::Unicode_Variation_Sequences));

            Cmap::Unicode_Variation_Sequences unicode_variation_sequences;

            uint32_t length = reader.get_bs<uint32_t>();
            std::ignore = length;

            uint32_t numVarSelectorRecords = reader.get_bs<uint32_t>();
            std::vector<Cmap::Variation_Selector> variation_selectors;
            variation_selectors.reserve(numVarSelectorRecords);
            unicode_variation_sequences.variation_sequences.reserve(numVarSelectorRecords);

            for (uint32_t i = 0; i < numVarSelectorRecords; i++) {
                Cmap::Variation_Selector variation_selector;
                variation_selector.varSelector = reader.read_3_bs<uint32_t>();
                variation_selector.defaultUVSOffset = reader.get_bs<uint32_t>();
                variation_selector.nonDefaultUVSOffset = reader.get_bs<uint32_t>();

                if (!variation_selectors.empty()) {
                    uint32_t last_var_selector = variation_selectors.back().varSelector;
                    assert(variation_selector.varSelector > last_var_selector);
                }

                variation_selectors.push_back(variation_selector);
            }

            for (uint32_t i = 0; i < numVarSelectorRecords; i++) {
                const Cmap::Variation_Selector &vs = variation_selectors[i];

                Cmap::Unicode_Variation_Sequence sequence;
                sequence.varSelector = vs.varSelector;

                if (vs.defaultUVSOffset != 0) {
                    reader.set_position(cmap_subtable_start_position + vs.defaultUVSOffset);
                    uint32_t numUnicodeValueRanges = reader.get_bs<uint32_t>();
                    sequence.ranges.reserve(numUnicodeValueRanges);

                    for (uint32_t j = 0; j < numUnicodeValueRanges; j++) {
                        Cmap::Unicode_Range range;
                        range.startUnicodeValue = reader.read_3_bs<uint32_t>();
                        range.additionalCount = reader.get<uint8_t>();

                        if (!sequence.ranges.empty()) {
                            uint32_t previous_final_value = sequence.ranges.back().startUnicodeValue + sequence.ranges.back().additionalCount;
                            assert(range.startUnicodeValue > previous_final_value);
                        }

                        sequence.ranges.push_back(range);
                    }
                }

                if (vs.nonDefaultUVSOffset != 0) {
                    reader.set_position(cmap_subtable_start_position + vs.nonDefaultUVSOffset);
                    uint32_t numUVSMappings = reader.get_bs<uint32_t>();
                    sequence.uvsMappings.reserve(numUVSMappings);
                    for (uint32_t j = 0; j < numUVSMappings; j++) {
                        Cmap::UVS_Mapping_Record uvs_mapping;
                        uvs_mapping.unicodeValue = reader.read_3_bs<uint32_t>();
                        uvs_mapping.glyphID = reader.get_bs<uint16_t>();

                        if (!sequence.uvsMappings.empty()) {
                            uint32_t previous_unicode_value = sequence.uvsMappings.back().unicodeValue;
                            assert(uvs_mapping.unicodeValue > previous_unicode_value);
                        }

                        sequence.uvsMappings.push_back(uvs_mapping);
                    }
                }
            }

            cmap.unicode_variation_sequences.push_back(std::move(unicode_variation_sequences));
            break;
        }
        default:
            std::println("Unidentified cmap format: {}", std::to_underlying(format));
            return false;
        }
    }

    return true;
}

bool Font::parse_head(lib::reader &reader) {
    if (!go_to(reader, Tag::head)) {
        return false;
    }

    head.majorVersion = reader.get<uint16_t>();
    head.minorVersion = reader.get<uint16_t>();
    head.fontRevision = reader.get<uint32_t>();
    head.checksumAdjustment = reader.get<uint32_t>();
    head.magicNumber = reader.get_bs<uint32_t>();

    if (head.magicNumber != 0x5F0F3CF5) {
        std::println("Invalid magicNumber");
        return false;
    }

    head.flags = reader.get<uint16_t>();
    head.unitsPerEm = reader.get_bs<uint16_t>();
    head.created = reader.get<uint64_t>();
    head.modified = reader.get<uint64_t>();
    head.xMin = reader.get_bs<int16_t>();
    head.yMin = reader.get_bs<int16_t>();
    head.xMax = reader.get_bs<int16_t>();
    head.yMax = reader.get_bs<int16_t>();
    head.macStyle = reader.get<uint16_t>();
    head.lowestRecPPEM = reader.get<uint16_t>();
    head.fontDirectionHint = reader.get<int16_t>();
    head.indexToLocFormat = reader.get_bs<int16_t>();

    if (!((head.indexToLocFormat == 0) || (head.indexToLocFormat == 1))) {
        std::println("Invalid indexToLocFormat");
        return false;
    }

    head.glyphDataFormat = reader.get<int16_t>();

    if (head.glyphDataFormat != 0) {
        std::println("Invalid glyphDataFormat");
        return false;
    }

    return true;
}

bool Font::parse_hhea(lib::reader &reader) {
    if (!go_to(reader, Tag::hhea)) {
        return false;
    }

    hhea.majorVersion = reader.get_bs<uint16_t>();
    hhea.minorVersion = reader.get_bs<uint16_t>();
    hhea.ascender = reader.get_bs<FWORD>();
    hhea.descender = reader.get_bs<FWORD>();
    hhea.lineGap = reader.get_bs<FWORD>();
    hhea.advanceWidthMax = reader.get_bs<UFWORD>();
    hhea.minLeftSideBearing = reader.get_bs<FWORD>();
    hhea.minRightSideBearing = reader.get_bs<FWORD>();
    hhea.xMaxExtent = reader.get_bs<FWORD>();
    hhea.caretSlopeRise = reader.get_bs<int16_t>();
    hhea.caretSlopeRun = reader.get_bs<int16_t>();
    hhea.caretOffset = reader.get_bs<int16_t>();

    if (reader.get<int64_t>() != 0) {
        std::println("Invalid hhea reserved fields");
        return false;
    }

    hhea.metricDataFormat = reader.get_bs<int16_t>();
    hhea.numberOfHMetrics = reader.get_bs<uint16_t>();

    return true;
}

bool Font::parse_maxp(lib::reader &reader) {
    if (!go_to(reader, Tag::maxp)) {
        return false;
    }

    maxp.version = reader.get_bs<uint32_t>();
    if (maxp.version > 0) {
        maxp.numGlyphs = reader.get_bs<uint16_t>();
        maxp.maxPoints = reader.get_bs<uint16_t>();
        maxp.maxContours = reader.get_bs<uint16_t>();
        maxp.maxCompositePoints = reader.get_bs<uint16_t>();
        maxp.maxCompositeContours = reader.get_bs<uint16_t>();
        maxp.maxZones = reader.get_bs<uint16_t>();
        maxp.maxTwilightPoints = reader.get_bs<uint16_t>();
        maxp.maxStorage = reader.get_bs<uint16_t>();
        maxp.maxFunctionDefs = reader.get_bs<uint16_t>();
        maxp.maxInstructionDefs = reader.get_bs<uint16_t>();
        maxp.maxStackElements = reader.get_bs<uint16_t>();
        maxp.maxSizeOfInstructions = reader.get_bs<uint16_t>();
        maxp.maxComponentElements = reader.get_bs<uint16_t>();
        maxp.maxComponentDepth = reader.get_bs<uint16_t>();
    }

    return true;
}

bool Font::parse_hmtx(lib::reader &reader) {
    if (!go_to(reader, Tag::hmtx)) {
        return false;
    }

    hmtx.reserve(maxp.numGlyphs);
    for (uint16_t i = 0; i < hhea.numberOfHMetrics; i++) {
        Long_Hor_Metric long_hor_metric = {};
        long_hor_metric.advanceWidth = reader.get_bs<uint16_t>();
        long_hor_metric.lsb = reader.get_bs<int16_t>();
        hmtx.push_back(long_hor_metric);
    }

    for (uint16_t i = hhea.numberOfHMetrics; i < maxp.numGlyphs; i++) {
        Long_Hor_Metric long_hor_metric = {};
        long_hor_metric.advanceWidth = hmtx.back().advanceWidth;
        long_hor_metric.lsb = reader.get_bs<int16_t>();
        hmtx.push_back(long_hor_metric);
    }

    return true;
}

bool Font::parse_os_2(lib::reader &reader) {
    if (!go_to(reader, Tag::OS_2)) {
        return false;
    }

    os_2.version = reader.get_bs<uint16_t>();
    os_2.xAvgCharWidth = reader.get_bs<FWORD>();
    os_2.usWeightClass = reader.get_bs<uint16_t>();
    os_2.usWidthClass = reader.get_bs<uint16_t>();
    os_2.fsType = reader.get_bs<uint16_t>();
    os_2.ySubscriptXSize = reader.get_bs<FWORD>();
    os_2.ySubscriptYSize = reader.get_bs<FWORD>();
    os_2.ySubscriptXOffset = reader.get_bs<FWORD>();
    os_2.ySubscriptYOffset = reader.get_bs<FWORD>();
    os_2.ySuperscriptXSize = reader.get_bs<FWORD>();
    os_2.ySuperscriptYSize = reader.get_bs<FWORD>();
    os_2.ySuperscriptXOffset = reader.get_bs<FWORD>();
    os_2.ySuperscriptYOffset = reader.get_bs<FWORD>();
    os_2.yStrikeoutSize = reader.get_bs<FWORD>();
    os_2.yStrikeoutPosition = reader.get_bs<FWORD>();
    os_2.sFamilyClass = reader.get_bs<int16_t>();
    for (uint8_t &panose_entry : os_2.panose) {
        panose_entry = reader.get<uint8_t>();
    }
    os_2.ulUnicodeRange1 = reader.get_bs<uint32_t>();
    os_2.ulUnicodeRange2 = reader.get_bs<uint32_t>();
    os_2.ulUnicodeRange3 = reader.get_bs<uint32_t>();
    os_2.ulUnicodeRange4 = reader.get_bs<uint32_t>();
    *(uint32_t *)os_2.achVendID = reader.get<uint32_t>();
    os_2.fsSelection = reader.get_bs<uint16_t>();
    os_2.usFirstCharIndex = reader.get_bs<uint16_t>();
    os_2.usLastCharIndex = reader.get_bs<uint16_t>();
    os_2.sTypoAscender = reader.get_bs<FWORD>();
    os_2.sTypoDescender = reader.get_bs<FWORD>();
    os_2.sTypoLineGap = reader.get_bs<FWORD>();
    os_2.usWinAscent = reader.get_bs<UFWORD>();
    os_2.usWinDescent = reader.get_bs<UFWORD>();
    if (os_2.version > 0) {
        os_2.ulCodePageRange1 = reader.get_bs<uint32_t>();
        os_2.ulCodePageRange2 = reader.get_bs<uint32_t>();
        if (os_2.version > 1) {
            os_2.sxHeight = reader.get_bs<FWORD>();
            os_2.sCapHeight = reader.get_bs<FWORD>();
            os_2.usDefaultChar = reader.get_bs<uint16_t>();
            os_2.usBreakChar = reader.get_bs<uint16_t>();
            os_2.usMaxContext = reader.get_bs<uint16_t>();
            if (os_2.version > 4) {
                os_2.usLowerOpticalPointSize = reader.get_bs<uint16_t>();
                os_2.usUpperOpticalPointSize = reader.get_bs<uint16_t>();
            }
        }
    }

    return true;
}

bool Font::parse_name(lib::reader &reader) {
    if (!go_to(reader, Tag::name)) {
        return false;
    }

    size_t table_offset = reader.position();

    uint16_t version = reader.get_bs<uint16_t>();

    if (version > 1) {
        std::println("Invalid name version");
        return false;
    }

    uint16_t count = reader.get_bs<uint16_t>();
    name.nameRecords.reserve(count);
    uint16_t storageOffset = reader.get_bs<uint16_t>();

    for (size_t i = 0; i < count; i++) {
        Name::Name_Record name_record = {};
        name_record.platformID = reader.get_bs<uint16_t>();
        name_record.encodingID = reader.get_bs<uint16_t>();
        name_record.languageID = reader.get_bs<uint16_t>();
        name_record.nameID = reader.get_bs<uint16_t>();
        name_record.length = reader.get_bs<uint16_t>();
        name_record.stringOffset = reader.get_bs<uint16_t>();
        name.nameRecords.push_back(name_record);
    }

    if (version == 1) {
        uint16_t langTagCount = reader.get_bs<uint16_t>();
        name.langTagRecords.reserve(langTagCount);

        for (size_t i = 0; i < langTagCount; i++) {
            Name::Lang_Tag_Record lang_tag_record = {};
            lang_tag_record.length = reader.get_bs<uint16_t>();
            lang_tag_record.langTagOffset = reader.get_bs<uint16_t>();
            name.langTagRecords.push_back(lang_tag_record);
        }
    }

    for (size_t i = 0; i < count; i++) {
        Name::Name_Record &record = name.nameRecords[i];
        reader.set_position(table_offset + storageOffset + record.stringOffset);

        switch ((Cmap::Platform_ID)record.platformID) {
        case Cmap::Platform_ID::Unicode:
        case Cmap::Platform_ID::Windows:
            record.string = reader.read_utf16be_string(record.length);
            break;
        case Cmap::Platform_ID::Macintosh:
            break;
        default:
            std::println("Unidentified platform ID in name table: {}", record.platformID);
            return false;
        }
    }

    for (Name::Lang_Tag_Record &record : name.langTagRecords) {
        reader.set_position(storageOffset + record.langTagOffset);
        record.string = reader.read_utf16be_string(record.length);
    }

    return true;
}

bool Font::parse_loca(lib::reader &reader) {
    if (!go_to(reader, Tag::loca)) {
        return false;
    }

    loca.reserve(maxp.numGlyphs + 1);
    for (uint32_t i = 0; i < (uint32_t)(maxp.numGlyphs + 1); i++) {
        uint32_t index = 0;
        if (head.indexToLocFormat == 0) {
            index = reader.get_bs<uint16_t>() * 2;
        } else {
            index = reader.get_bs<uint32_t>();
        }
        loca.push_back(index);
    }

    return true;
}

bool Font::parse_glyf(lib::reader &reader) {
    glyf.reserve(maxp.numGlyphs);
    for (uint32_t glyph_index = 0; glyph_index < maxp.numGlyphs; glyph_index++) {
        if (!go_to(reader, Tag::glyf, loca[glyph_index])) {
            return false;
        }

        struct Glyf glyph;
        glyph.numberOfContours = reader.get_bs<int16_t>();
        if (glyph.numberOfContours == 0) {
            glyf.push_back(glyph);
            continue;
        }

        glyph.xMin = reader.get_bs<int16_t>();
        glyph.yMin = reader.get_bs<int16_t>();
        glyph.xMax = reader.get_bs<int16_t>();
        glyph.yMax = reader.get_bs<int16_t>();
        if (glyph.numberOfContours > 0) {
            using enum Glyf::Simple_Flags;
            glyph.endPtsOfContours.reserve(glyph.numberOfContours);
            for (int16_t i = 0; i < glyph.numberOfContours; i++) {
                uint16_t end_point = reader.get_bs<uint16_t>();
                glyph.endPtsOfContours.push_back(end_point);
            }

            uint16_t instructionLength = reader.get_bs<uint16_t>();
            glyph.instructions.reserve(instructionLength);
            for (uint16_t i = 0; i < instructionLength; i++) {
                uint8_t instruction = reader.get<uint8_t>();
                glyph.instructions.push_back(instruction);
            }

            uint16_t point_count = glyph.endPtsOfContours.back() + 1;
            glyph.flags.reserve(point_count);

            while (glyph.flags.size() < point_count) {
                uint8_t flag = reader.get<uint8_t>();

                if (flag & std::to_underlying(Reserved)) {
                    std::println("Reserved simple glyph flag detected");
                    return false;
                }

                glyph.flags.push_back(flag);
                if (flag & std::to_underlying(Repeat_Flag)) {
                    uint8_t repeat_count = reader.get<uint8_t>();
                    for (uint8_t i = 0; i < repeat_count; i++) {
                        glyph.flags.push_back(flag);
                    }
                }
            }

            glyph.xCoordinates = read_coords(reader, glyph.flags, glyph.xMin, glyph.xMax, X_Short_Vector, X_Is_Same_Or_Positive_X_Short_Vector);
            glyph.yCoordinates = read_coords(reader, glyph.flags, glyph.yMin, glyph.yMax, Y_Short_Vector, Y_Is_Same_Or_Positive_Y_Short_Vector);
        } else if (glyph.numberOfContours == -1) {
            using enum Glyf::Component_Flags;
            do {
                Glyf::Component_Glyph_Record record = {};
                record.flags = (uint16_t)reader.get_bs<uint16_t>();
                // assert(!(record.flags & std::to_underlying(Reserved)));
                record.glyphIndex = reader.get_bs<uint16_t>();
                if (record.flags & std::to_underlying(Args_1_And_2_Are_Words)) {
                    if (record.flags & std::to_underlying(Args_Are_Xy_Values)) {
                        record.argument1 = reader.get_bs<int16_t>();
                        record.argument2 = reader.get_bs<int16_t>();
                    } else {
                        record.argument1 = reader.get_bs<uint16_t>();
                        record.argument2 = reader.get_bs<uint16_t>();
                    }
                } else {
                    if (record.flags & std::to_underlying(Args_Are_Xy_Values)) {
                        record.argument1 = reader.get<int8_t>();
                        record.argument2 = reader.get<int8_t>();
                    } else {
                        record.argument1 = reader.get<uint8_t>();
                        record.argument2 = reader.get<uint8_t>();
                    }
                }

                if (record.flags & std::to_underlying(We_Have_A_Scale)) {
                    int16_t scale = reader.get_bs<int16_t>();
                    record.xscale = scale;
                    record.yscale = scale;
                } else if (record.flags & std::to_underlying(We_Have_An_X_And_Y_Scale)) {
                    int16_t yscale = reader.get_bs<int16_t>();
                    int16_t xscale = reader.get_bs<int16_t>();
                    record.xscale = xscale;
                    record.yscale = yscale;
                } else if (record.flags & std::to_underlying(We_Have_A_Two_By_Two)) {
                    int16_t yscale = reader.get_bs<int16_t>();
                    int16_t scale01 = reader.get_bs<int16_t>();
                    int16_t scale10 = reader.get_bs<int16_t>();
                    int16_t xscale = reader.get_bs<int16_t>();
                    record.xscale = xscale;
                    record.scale01 = scale01;
                    record.scale10 = scale10;
                    record.yscale = yscale;
                }

                glyph.components.push_back(record);
            } while (glyph.components.back().flags & std::to_underlying(More_Components));

            if (glyph.components.back().flags & std::to_underlying(We_Have_Instructions)) {
                uint16_t numInstr = reader.get_bs<uint16_t>();
                glyph.instructions.resize(numInstr);
                for (uint16_t i = 0; i < numInstr; i++) {
                    uint8_t instruction = reader.get<uint8_t>();
                    glyph.instructions.push_back(instruction);
                }
            }
        } else {
            std::println("Invalid numberOfContours");
            return false;
        }

        glyf.push_back(std::move(glyph));
    }

    return true;
}

void Font::parse(lib::reader &reader) {
    if (!parse_table_directory(reader)) throw std::runtime_error("Failed to parse table directory");
    if (!parse_cmap(reader)) throw std::runtime_error("Failed to parse cmap");
    if (!parse_head(reader)) throw std::runtime_error("Failed to parse head");
    if (!parse_hhea(reader)) throw std::runtime_error("Failed to parse hhea");
    if (!parse_maxp(reader)) throw std::runtime_error("Failed to parse maxp");
    if (!parse_hmtx(reader)) throw std::runtime_error("Failed to parse hmtx");
    if (!parse_os_2(reader)) throw std::runtime_error("Failed to parse OS/2");
    if (!parse_name(reader)) throw std::runtime_error("Failed to parse name");
    if (!parse_loca(reader)) throw std::runtime_error("Failed to parse loca");
    if (!parse_glyf(reader)) throw std::runtime_error("Failed to parse glyf");
}

Font::Font(std::span<const std::byte> buffer) {
    lib::reader reader{ buffer };
    parse(reader);
}

uint32_t Font::get_glyph_index(uint32_t code_point) const {
    using enum Cmap::Format;

    for (const Cmap::Segmented_Coverage &sc : cmap.segmented_coverages) {
        const std::vector<Cmap::Sequential_Map_Group> &smgs = sc.sequential_map_groups;
        for (uint32_t i = 0; i < (uint32_t)smgs.size(); i++) {
            if ((code_point >= smgs[i].startCharCode) && (code_point <= smgs[i].endCharCode)) {
                uint32_t glyph_index = code_point - smgs[i].startCharCode + smgs[i].startGlyphID;
                return glyph_index;
            }
        }
    }

    for (const Cmap::Segment_Mapping_To_Delta_Values &smdv : cmap.segment_mappings_to_delta_values) {
        for (uint16_t i = 0; i < (uint16_t)smdv.endCode.size(); i++) {
            if ((code_point >= smdv.startCode[i]) && (code_point <= smdv.endCode[i])) {
                uint16_t id_range_offset = smdv.idRangeOffset[i];
                int16_t id_delta = smdv.idDelta[i];
                if (id_range_offset == 0) {
                    uint32_t glyph_index = (uint16_t)(code_point + id_delta); // The idDelta arithmetic is modulo 65536.
                    return glyph_index;
                } else {
                    size_t code_point_offset = code_point - smdv.startCode[i];
                    size_t bytes_remaining_in_id_range_offset = (smdv.idRangeOffset.size() - i) * 2;
                    size_t index = (id_range_offset + code_point_offset * 2 - bytes_remaining_in_id_range_offset) / 2;
                    uint32_t glyph_index = smdv.glyphIdArray[index];
                    return glyph_index;
                }
            }
        }
    }

    print_warn("Code point {} not mapped; returning .notdef", code_point); // TODO: Fallback fonts.
    return 0;
}

bool is_font_collection(lib::reader &reader) {
    Font::Tag tag = (Font::Tag)reader.get<uint32_t>();
    bool is_font_collection = tag == Font::Tag::ttcf;

    reader.set_position(0);
    return is_font_collection;
}

Collection parse_font_collection(std::span<const std::byte> buffer) {
    std::vector<Font> fonts;
    std::span<const std::byte> dsig;
    lib::reader reader{ buffer };

    Font::Tag tag = (Font::Tag)reader.get<uint32_t>();
    assert(tag == Font::Tag::ttcf);
    uint16_t majorVersion = reader.get_bs<uint16_t>();
    uint16_t minorVersion = reader.get_bs<uint16_t>();

    assert(minorVersion == 0);
    assert(majorVersion <= 2);

    uint32_t numFonts = reader.get_bs<uint32_t>();
    fonts.reserve(numFonts);

    std::println("\tCollection with {} fonts", numFonts);

    std::vector<uint32_t> tableDirectoryOffsets;
    tableDirectoryOffsets.reserve(numFonts);
    for (uint32_t i = 0; i < numFonts; i++) {
        uint32_t table_directory_offset = reader.get_bs<uint32_t>();
        tableDirectoryOffsets.push_back(table_directory_offset);
    }

    std::span<const std::byte> span = reader.get_span();

    if (majorVersion == 2) {
        Font::Tag dsigTag = (Font::Tag)reader.get<uint32_t>();
        if (dsigTag != Font::Tag::DSIG) {
            assert(std::to_underlying(dsigTag) == 0);
        }

        uint32_t dsigLength = reader.get_bs<uint32_t>();
        uint32_t dsigOffset = reader.get_bs<uint32_t>();

        if (dsigTag == Font::Tag::DSIG) {
            dsig = { span.begin() + dsigOffset, span.begin() + dsigOffset + dsigLength };
        }
    }

    for (uint32_t i = 0; i < numFonts; i++) {
        uint32_t table_directory_offset = tableDirectoryOffsets[i];
        reader.set_position(table_directory_offset);
        Font font{ reader.remaining_span() };
        fonts.push_back(std::move(font));
    }

    return Collection{ std::move(fonts) };
}

Vector_2D<int16_t> Font::Font::Glyf::get_point_position(uint16_t point_index) const {
    if (point_index >= xCoordinates.size()) {
        throw std::runtime_error("Invalid point index");
    }

    Vector_2D<int16_t> position;
    position.x = xCoordinates[point_index];
    position.y = yCoordinates[point_index];
    return position;
}

Point Font::Font::Glyf::get_point(uint16_t point_index) const {
    Vector_2D<int16_t> position = get_point_position(point_index);
    bool is_on_curve = on_curve(point_index);
    Point point{ position, is_on_curve };
    return point;
}

Collection::Collection(std::vector<Font> &&fonts) : fonts(std::move(fonts)) {}

std::variant<Collection, Font> parse(std::span<const std::byte> buffer) {
    lib::reader reader(buffer);
    if (is_font_collection(reader)) {
        return parse_font_collection(buffer);
    } else {
        return Font{ buffer };
    }
}

[[nodiscard]] std::variant<Collection, Font> parse_system_font(std::string_view name) {
    std::println("Parsing system font: {}", name);
    std::string path = std::format("C:\\WINDOWS\\FONTS\\{}", name);
    std::vector<std::byte> font_data = read_file(path);
    lib::reader reader(font_data);
    if (is_font_collection(reader)) {
        Collection collection = parse_font_collection(font_data);
        return collection;
    } else {
        Font font{ font_data };
        return font;
    }
}

void parse_system_fonts() {
    WIN32_FIND_DATAW find_data = {};
    HANDLE find_handle = FindFirstFileW(L"C:\\WINDOWS\\FONTS\\*", &find_data);
    if (find_handle == INVALID_HANDLE_VALUE) {
        w32::error("FindFirstFileW");
    }

    while (true) {
        std::string filename = utf::convert(find_data.cFileName);
        if (find_data.dwFileAttributes & FILE_ATTRIBUTE_ARCHIVE) {
            std::string_view extension = get_extension(filename);
            bool is_opentype_file = (extension == "ttf") || (extension == "otc") || (extension == "otf") || (extension == "ttc");
            if (is_opentype_file) {
                std::ignore = parse_system_font(filename);
            } else {
                std::println("Not an OpenType file: {}", filename);
            }
        } else {
            std::println("Not a file: {}", filename);
        }

        if (FindNextFileW(find_handle, &find_data) == 0) {
            DWORD error = GetLastError();
            if (error == ERROR_NO_MORE_FILES) {
                break;
            } else {
                w32::error_code("FindNextFileW", error);
            }
        }
    }
}

bool is_whitespace(uint32_t code_point) {
    switch (code_point) {
    case ' ':
    case '\r':
    case '\t':
    case '\n':
        return true;
    default:
        return false;
    }
}

}