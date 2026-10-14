#include "font.hpp"

#include "lib/lib.hpp"

namespace otf {

Reader::Reader(std::span<const char> buffer) : buffer(buffer) {}

Reader::operator bool() const {
    return offset_ < buffer.size();
}

void Reader::set_offset(size_t new_offset) {
    assert(new_offset <= buffer.size());
    offset_ = new_offset;
}

size_t Reader::offset() const {
    return offset_;
}

std::string Reader::read_utf16be_string(size_t size) {
    assert((size % sizeof(wchar_t)) == 0);

    size_t new_offset = offset_ + size;
    assert(new_offset <= buffer.size());

    size_t count = size / sizeof(wchar_t);

    std::wstring utf16;
    utf16.reserve(count);
    const uint16_t *buffer_start = (uint16_t *)(buffer.data() + offset_);
    for (size_t i = 0; i < count; i++) {
        uint16_t big_endian = buffer_start[i];
        wchar_t unit = std::byteswap(big_endian);
        utf16.push_back(unit);
    }

    std::string utf8 = utf::convert(utf16);
    offset_ = new_offset;
    return utf8;
}

std::span<const char> Reader::get_span() const {
    std::span<const char> span(buffer.begin(), buffer.end());
    return span;
}

bool Font::Glyf::on_curve(uint16_t point_index) const {
    assert(!endPtsOfContours.empty());
    assert(point_index <= endPtsOfContours.back());

    bool result = flags[point_index] & std::to_underlying(Simple_Flags::On_Curve_Point);
    return result;
}

std::vector<int16_t> Font::read_coords(Reader &reader, const std::vector<uint8_t> &flags, int16_t min, int16_t max, Glyf::Simple_Flags short_flag, Glyf::Simple_Flags same_flag) {
    std::vector<int16_t> coords;
    coords.reserve(flags.size());
    for (size_t i = 0; i < flags.size(); i++) {
        int16_t delta = 0;
        uint8_t flag = flags[i];
        if (flag & std::to_underlying(short_flag)) {
            uint8_t value = reader.read<uint8_t>();
            bool is_positive = flag & std::to_underlying(same_flag);
            delta = (int16_t)value * (is_positive ? 1 : -1);
        } else if (!(flag & std::to_underlying(same_flag))) {
            delta = reader.read_bs<int16_t>();
        }

        int16_t coordinate = ((i == 0) ? 0 : coords[i - 1]) + delta;
        assert(coordinate >= min);
        assert(coordinate <= max);

        coords.push_back(coordinate);
    }

    return coords;
}

bool Font::go_to(Reader &reader, Tag tag, size_t offset) {
    for (const auto &record : directory) {
        if (record.tableTag == tag) {
            reader.set_offset(record.offset + offset);
            return true;
        }
    }

    std::println("Tag not found: {:4s}", (char *)&tag);
    return false;
}

bool Font::parse_table_directory(Reader &reader) {
    uint32_t sfntVersion = reader.read<uint32_t>();

    if (sfntVersion != std::byteswap(0x00010000u)) {
        std::println("Invalid sfntVersion");
        return false;
    }

    uint16_t numTables = reader.read_bs<uint16_t>();
    {
        uint16_t searchRange = reader.read_bs<uint16_t>();
        uint16_t entrySelector = reader.read_bs<uint16_t>();
        uint16_t rangeShift = reader.read_bs<uint16_t>();
        std::ignore = searchRange;
        std::ignore = entrySelector;
        std::ignore = rangeShift;
    }

    directory.reserve(numTables);
    for (uint16_t i = 0; i < numTables; i++) {
        Table_Record record = {};
        record.tableTag = (Tag)reader.read<uint32_t>();
        record.checksum = reader.read_bs<uint32_t>();
        record.offset = reader.read_bs<uint32_t>();
        record.length = reader.read_bs<uint32_t>();
        directory.push_back(record);
    }

    return true;
}

bool Font::parse_cmap(Reader &reader) {
    if (!go_to(reader, Tag::cmap)) {
        return false;
    }

    uint16_t version = reader.read_bs<uint16_t>();

    if (version != 0) {
        std::println("Invalid cmap version");
        return false;
    }

    uint16_t numTables = reader.read_bs<uint16_t>();

    std::vector<Cmap::Encoding_Record> encoding_records;
    encoding_records.reserve(numTables);
    for (uint16_t i = 0; i < numTables; i++) {
        Cmap::Encoding_Record record;
        record.platformID = (Cmap::Platform_ID)reader.read_bs<uint16_t>();
        record.encodingID = reader.read_bs<uint16_t>();
        record.subtableOffset = reader.read_bs<uint32_t>();
        encoding_records.push_back(record);
    }

    for (const Cmap::Encoding_Record &record : encoding_records) {
        go_to(reader, Tag::cmap, record.subtableOffset);
        size_t cmap_subtable_start_position = reader.offset();

        Cmap::Format format = (Cmap::Format)reader.read_bs<uint16_t>();

        using enum Cmap::Format;
        switch (format) {
        case Byte_Encoding_Table: {
            Cmap::Byte_Encoding_Table byte_encoding_table;
            byte_encoding_table.glyphIdArray.reserve(256);

            {
                uint16_t length = reader.read_bs<uint16_t>();
                uint16_t language = reader.read_bs<uint16_t>();

                std::ignore = length;
                std::ignore = language;
            }

            for (int i = 0; i < 256; i++) {
                uint8_t glyph_index = reader.read<uint8_t>();
                byte_encoding_table.glyphIdArray.push_back(glyph_index);
            }

            cmap.byte_encoding_tables.push_back(std::move(byte_encoding_table));
            break;
        }
        case Segment_Mapping_To_Delta_Values: {
            Cmap::Segment_Mapping_To_Delta_Values segment_mapping_to_delta_values;

            uint16_t length = reader.read_bs<uint16_t>();

            {
                uint16_t language = reader.read_bs<uint16_t>();
                std::ignore = language;
            }

            uint16_t segCountX2 = reader.read_bs<uint16_t>();

            if ((segCountX2 % 2) != 0) {
                std::println("segCountX2 is invalid");
                return false;
            }

            uint16_t segCount = segCountX2 / 2;

            {
                uint16_t searchRange = reader.read_bs<uint16_t>();
                uint16_t entrySelector = reader.read_bs<uint16_t>();
                uint16_t rangeShift = reader.read_bs<uint16_t>();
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
                uint16_t end_code = reader.read_bs<uint16_t>();
                segment_mapping_to_delta_values.endCode.push_back(end_code);
            }

            if (segment_mapping_to_delta_values.endCode.back() != 0xFFFF) {
                std::println("Last endCode of segment mapping to delta values is invalid");
                return false;
            }

            uint16_t reservedPad = reader.read<uint16_t>();

            if (reservedPad != 0) {
                std::println("reservedPad is invalid");
                return false;
            }

            for (uint16_t i = 0; i < segCount; i++) {
                uint16_t start_code = reader.read_bs<uint16_t>();
                segment_mapping_to_delta_values.startCode.push_back(start_code);
            }
            for (uint16_t i = 0; i < segCount; i++) {
                int16_t id_delta = reader.read_bs<int16_t>();
                segment_mapping_to_delta_values.idDelta.push_back(id_delta);
            }
            for (uint16_t i = 0; i < segCount; i++) {
                uint16_t id_range_offset = reader.read_bs<uint16_t>();
                segment_mapping_to_delta_values.idRangeOffset.push_back(id_range_offset);
            }

            size_t end_offset = cmap_subtable_start_position + length;

            while (reader.offset() < end_offset) {
                uint16_t glyph_id = reader.read_bs<uint16_t>();
                segment_mapping_to_delta_values.glyphIdArray.push_back(glyph_id);
            }

            cmap.segment_mappings_to_delta_values.push_back(std::move(segment_mapping_to_delta_values));
            break;
        }
        case Trimmed_Table_Mapping: {
            Cmap::Trimmed_Table_Mapping trimmed_table_mapping;

            {
                uint16_t length = reader.read_bs<uint16_t>();
                uint16_t language = reader.read_bs<uint16_t>();

                std::ignore = length;
                std::ignore = language;
            }

            trimmed_table_mapping.firstCode = reader.read_bs<uint16_t>();
            uint16_t entryCount = reader.read_bs<uint16_t>();
            trimmed_table_mapping.glyphIdArray.reserve(entryCount);

            for (uint16_t i = 0; i < entryCount; i++) {
                uint16_t glyph_id = reader.read_bs<uint16_t>();
                trimmed_table_mapping.glyphIdArray.push_back(glyph_id);
            }

            cmap.trimmed_table_mappings.push_back(std::move(trimmed_table_mapping));
            break;
        }
        case Segmented_Coverage: {
            Cmap::Segmented_Coverage segmented_coverage;
            uint16_t reserved = reader.read<uint16_t>();
            uint32_t length = reader.read_bs<uint32_t>();
            uint32_t language = reader.read<uint32_t>();
            std::ignore = reserved;
            std::ignore = length;
            std::ignore = language;
            uint32_t numGroups = reader.read_bs<uint32_t>();
            segmented_coverage.sequential_map_groups.reserve(numGroups);
            for (size_t i = 0; i < numGroups; i++) {
                Cmap::Sequential_Map_Group group;
                group.startCharCode = reader.read_bs<uint32_t>();
                group.endCharCode = reader.read_bs<uint32_t>();
                group.startGlyphID = reader.read_bs<uint32_t>();
                segmented_coverage.sequential_map_groups.push_back(group);
            }

            cmap.segmented_coverages.push_back(std::move(segmented_coverage));
            break;
        }
        case Unicode_Variation_Sequences: {
            assert(record.platformID == Cmap::Platform_ID::Unicode);
            assert(record.encodingID == std::to_underlying(Cmap::Unicode_Encoding_ID::Unicode_Variation_Sequences));

            Cmap::Unicode_Variation_Sequences unicode_variation_sequences;

            uint32_t length = reader.read_bs<uint32_t>();
            std::ignore = length;

            uint32_t numVarSelectorRecords = reader.read_bs<uint32_t>();
            std::vector<Cmap::Variation_Selector> variation_selectors;
            variation_selectors.reserve(numVarSelectorRecords);
            unicode_variation_sequences.variation_sequences.reserve(numVarSelectorRecords);

            for (uint32_t i = 0; i < numVarSelectorRecords; i++) {
                Cmap::Variation_Selector variation_selector;
                variation_selector.varSelector = reader.read_3_bs<uint32_t>();
                variation_selector.defaultUVSOffset = reader.read_bs<uint32_t>();
                variation_selector.nonDefaultUVSOffset = reader.read_bs<uint32_t>();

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
                    reader.set_offset(cmap_subtable_start_position + vs.defaultUVSOffset);
                    uint32_t numUnicodeValueRanges = reader.read_bs<uint32_t>();
                    sequence.ranges.reserve(numUnicodeValueRanges);

                    for (uint32_t j = 0; j < numUnicodeValueRanges; j++) {
                        Cmap::Unicode_Range range;
                        range.startUnicodeValue = reader.read_3_bs<uint32_t>();
                        range.additionalCount = reader.read<uint8_t>();

                        if (!sequence.ranges.empty()) {
                            uint32_t previous_final_value = sequence.ranges.back().startUnicodeValue + sequence.ranges.back().additionalCount;
                            assert(range.startUnicodeValue > previous_final_value);
                        }

                        sequence.ranges.push_back(range);
                    }
                }

                if (vs.nonDefaultUVSOffset != 0) {
                    reader.set_offset(cmap_subtable_start_position + vs.nonDefaultUVSOffset);
                    uint32_t numUVSMappings = reader.read_bs<uint32_t>();
                    sequence.uvsMappings.reserve(numUVSMappings);
                    for (uint32_t j = 0; j < numUVSMappings; j++) {
                        Cmap::UVS_Mapping_Record uvs_mapping;
                        uvs_mapping.unicodeValue = reader.read_3_bs<uint32_t>();
                        uvs_mapping.glyphID = reader.read_bs<uint16_t>();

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

bool Font::parse_head(Reader &reader) {
    if (!go_to(reader, Tag::head)) {
        return false;
    }

    head.majorVersion = reader.read<uint16_t>();
    head.minorVersion = reader.read<uint16_t>();
    head.fontRevision = reader.read<uint32_t>();
    head.checksumAdjustment = reader.read<uint32_t>();
    head.magicNumber = reader.read_bs<uint32_t>();

    if (head.magicNumber != 0x5F0F3CF5) {
        std::println("Invalid magicNumber");
        return false;
    }

    head.flags = reader.read<uint16_t>();
    head.unitsPerEm = reader.read_bs<uint16_t>();
    head.created = reader.read<uint64_t>();
    head.modified = reader.read<uint64_t>();
    head.xMin = reader.read_bs<int16_t>();
    head.yMin = reader.read_bs<int16_t>();
    head.xMax = reader.read_bs<int16_t>();
    head.yMax = reader.read_bs<int16_t>();
    head.macStyle = reader.read<uint16_t>();
    head.lowestRecPPEM = reader.read<uint16_t>();
    head.fontDirectionHint = reader.read<int16_t>();
    head.indexToLocFormat = reader.read_bs<int16_t>();

    if (!((head.indexToLocFormat == 0) || (head.indexToLocFormat == 1))) {
        std::println("Invalid indexToLocFormat");
        return false;
    }

    head.glyphDataFormat = reader.read<int16_t>();

    if (head.glyphDataFormat != 0) {
        std::println("Invalid glyphDataFormat");
        return false;
    }

    return true;
}

bool Font::parse_hhea(Reader &reader) {
    if (!go_to(reader, Tag::hhea)) {
        return false;
    }

    hhea.majorVersion = reader.read_bs<uint16_t>();
    hhea.minorVersion = reader.read_bs<uint16_t>();
    hhea.ascender = reader.read_bs<FWORD>();
    hhea.descender = reader.read_bs<FWORD>();
    hhea.lineGap = reader.read_bs<FWORD>();
    hhea.advanceWidthMax = reader.read_bs<UFWORD>();
    hhea.minLeftSideBearing = reader.read_bs<FWORD>();
    hhea.minRightSideBearing = reader.read_bs<FWORD>();
    hhea.xMaxExtent = reader.read_bs<FWORD>();
    hhea.caretSlopeRise = reader.read_bs<int16_t>();
    hhea.caretSlopeRun = reader.read_bs<int16_t>();
    hhea.caretOffset = reader.read_bs<int16_t>();

    if (reader.read<int64_t>() != 0) {
        std::println("Invalid hhea reserved fields");
        return false;
    }

    hhea.metricDataFormat = reader.read_bs<int16_t>();
    hhea.numberOfHMetrics = reader.read_bs<uint16_t>();

    return true;
}

bool Font::parse_maxp(Reader &reader) {
    if (!go_to(reader, Tag::maxp)) {
        return false;
    }

    maxp.version = reader.read_bs<uint32_t>();
    if (maxp.version > 0) {
        maxp.numGlyphs = reader.read_bs<uint16_t>();
        maxp.maxPoints = reader.read_bs<uint16_t>();
        maxp.maxContours = reader.read_bs<uint16_t>();
        maxp.maxCompositePoints = reader.read_bs<uint16_t>();
        maxp.maxCompositeContours = reader.read_bs<uint16_t>();
        maxp.maxZones = reader.read_bs<uint16_t>();
        maxp.maxTwilightPoints = reader.read_bs<uint16_t>();
        maxp.maxStorage = reader.read_bs<uint16_t>();
        maxp.maxFunctionDefs = reader.read_bs<uint16_t>();
        maxp.maxInstructionDefs = reader.read_bs<uint16_t>();
        maxp.maxStackElements = reader.read_bs<uint16_t>();
        maxp.maxSizeOfInstructions = reader.read_bs<uint16_t>();
        maxp.maxComponentElements = reader.read_bs<uint16_t>();
        maxp.maxComponentDepth = reader.read_bs<uint16_t>();
    }

    return true;
}

bool Font::parse_hmtx(Reader &reader) {
    if (!go_to(reader, Tag::hmtx)) {
        return false;
    }

    hmtx.reserve(maxp.numGlyphs);
    for (uint16_t i = 0; i < hhea.numberOfHMetrics; i++) {
        Long_Hor_Metric long_hor_metric = {};
        long_hor_metric.advanceWidth = reader.read_bs<uint16_t>();
        long_hor_metric.lsb = reader.read_bs<int16_t>();
        hmtx.push_back(long_hor_metric);
    }

    for (uint16_t i = hhea.numberOfHMetrics; i < maxp.numGlyphs; i++) {
        Long_Hor_Metric long_hor_metric = {};
        long_hor_metric.advanceWidth = hmtx.back().advanceWidth;
        long_hor_metric.lsb = reader.read_bs<int16_t>();
        hmtx.push_back(long_hor_metric);
    }

    return true;
}

bool Font::parse_os_2(Reader &reader) {
    if (!go_to(reader, Tag::OS_2)) {
        return false;
    }

    os_2.version = reader.read_bs<uint16_t>();
    os_2.xAvgCharWidth = reader.read_bs<FWORD>();
    os_2.usWeightClass = reader.read_bs<uint16_t>();
    os_2.usWidthClass = reader.read_bs<uint16_t>();
    os_2.fsType = reader.read_bs<uint16_t>();
    os_2.ySubscriptXSize = reader.read_bs<FWORD>();
    os_2.ySubscriptYSize = reader.read_bs<FWORD>();
    os_2.ySubscriptXOffset = reader.read_bs<FWORD>();
    os_2.ySubscriptYOffset = reader.read_bs<FWORD>();
    os_2.ySuperscriptXSize = reader.read_bs<FWORD>();
    os_2.ySuperscriptYSize = reader.read_bs<FWORD>();
    os_2.ySuperscriptXOffset = reader.read_bs<FWORD>();
    os_2.ySuperscriptYOffset = reader.read_bs<FWORD>();
    os_2.yStrikeoutSize = reader.read_bs<FWORD>();
    os_2.yStrikeoutPosition = reader.read_bs<FWORD>();
    os_2.sFamilyClass = reader.read_bs<int16_t>();
    for (uint8_t &panose_entry : os_2.panose) {
        panose_entry = reader.read<uint8_t>();
    }
    os_2.ulUnicodeRange1 = reader.read_bs<uint32_t>();
    os_2.ulUnicodeRange2 = reader.read_bs<uint32_t>();
    os_2.ulUnicodeRange3 = reader.read_bs<uint32_t>();
    os_2.ulUnicodeRange4 = reader.read_bs<uint32_t>();
    *(uint32_t *)os_2.achVendID = reader.read<uint32_t>();
    os_2.fsSelection = reader.read_bs<uint16_t>();
    os_2.usFirstCharIndex = reader.read_bs<uint16_t>();
    os_2.usLastCharIndex = reader.read_bs<uint16_t>();
    os_2.sTypoAscender = reader.read_bs<FWORD>();
    os_2.sTypoDescender = reader.read_bs<FWORD>();
    os_2.sTypoLineGap = reader.read_bs<FWORD>();
    os_2.usWinAscent = reader.read_bs<UFWORD>();
    os_2.usWinDescent = reader.read_bs<UFWORD>();
    if (os_2.version > 0) {
        os_2.ulCodePageRange1 = reader.read_bs<uint32_t>();
        os_2.ulCodePageRange2 = reader.read_bs<uint32_t>();
        if (os_2.version > 1) {
            os_2.sxHeight = reader.read_bs<FWORD>();
            os_2.sCapHeight = reader.read_bs<FWORD>();
            os_2.usDefaultChar = reader.read_bs<uint16_t>();
            os_2.usBreakChar = reader.read_bs<uint16_t>();
            os_2.usMaxContext = reader.read_bs<uint16_t>();
            if (os_2.version > 4) {
                os_2.usLowerOpticalPointSize = reader.read_bs<uint16_t>();
                os_2.usUpperOpticalPointSize = reader.read_bs<uint16_t>();
            }
        }
    }

    return true;
}

bool Font::parse_name(Reader &reader) {
    if (!go_to(reader, Tag::name)) {
        return false;
    }

    size_t table_offset = reader.offset();

    uint16_t version = reader.read_bs<uint16_t>();

    if (version > 1) {
        std::println("Invalid name version");
        return false;
    }

    uint16_t count = reader.read_bs<uint16_t>();
    name.nameRecords.reserve(count);
    uint16_t storageOffset = reader.read_bs<uint16_t>();

    for (size_t i = 0; i < count; i++) {
        Name::Name_Record name_record = {};
        name_record.platformID = reader.read_bs<uint16_t>();
        name_record.encodingID = reader.read_bs<uint16_t>();
        name_record.languageID = reader.read_bs<uint16_t>();
        name_record.nameID = reader.read_bs<uint16_t>();
        name_record.length = reader.read_bs<uint16_t>();
        name_record.stringOffset = reader.read_bs<uint16_t>();
        name.nameRecords.push_back(name_record);
    }

    if (version == 1) {
        uint16_t langTagCount = reader.read_bs<uint16_t>();
        name.langTagRecords.reserve(langTagCount);

        for (size_t i = 0; i < langTagCount; i++) {
            Name::Lang_Tag_Record lang_tag_record = {};
            lang_tag_record.length = reader.read_bs<uint16_t>();
            lang_tag_record.langTagOffset = reader.read_bs<uint16_t>();
            name.langTagRecords.push_back(lang_tag_record);
        }
    }

    for (size_t i = 0; i < count; i++) {
        Name::Name_Record &record = name.nameRecords[i];
        reader.set_offset(table_offset + storageOffset + record.stringOffset);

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
        reader.set_offset(storageOffset + record.langTagOffset);
        record.string = reader.read_utf16be_string(record.length);
    }

    return true;
}

bool Font::parse_loca(Reader &reader) {
    if (!go_to(reader, Tag::loca)) {
        return false;
    }

    loca.reserve(maxp.numGlyphs + 1);
    for (uint32_t i = 0; i < (uint32_t)(maxp.numGlyphs + 1); i++) {
        uint32_t index = 0;
        if (head.indexToLocFormat == 0) {
            index = reader.read_bs<uint16_t>() * 2;
        } else {
            index = reader.read_bs<uint32_t>();
        }
        loca.push_back(index);
    }

    return true;
}

bool Font::parse_glyf(Reader &reader) {
    glyf.reserve(maxp.numGlyphs);
    for (uint32_t glyph_index = 0; glyph_index < maxp.numGlyphs; glyph_index++) {
        if (!go_to(reader, Tag::glyf, loca[glyph_index])) {
            return false;
        }

        struct Glyf glyph;
        glyph.numberOfContours = reader.read_bs<int16_t>();
        if (glyph.numberOfContours == 0) {
            glyf.push_back(glyph);
            continue;
        }

        glyph.xMin = reader.read_bs<int16_t>();
        glyph.yMin = reader.read_bs<int16_t>();
        glyph.xMax = reader.read_bs<int16_t>();
        glyph.yMax = reader.read_bs<int16_t>();
        if (glyph.numberOfContours > 0) {
            using enum Glyf::Simple_Flags;
            glyph.endPtsOfContours.reserve(glyph.numberOfContours);
            for (int16_t i = 0; i < glyph.numberOfContours; i++) {
                uint16_t end_point = reader.read_bs<uint16_t>();
                glyph.endPtsOfContours.push_back(end_point);
            }

            uint16_t instructionLength = reader.read_bs<uint16_t>();
            glyph.instructions.reserve(instructionLength);
            for (uint16_t i = 0; i < instructionLength; i++) {
                uint8_t instruction = reader.read<uint8_t>();
                glyph.instructions.push_back(instruction);
            }

            uint16_t point_count = glyph.endPtsOfContours.back() + 1;
            glyph.flags.reserve(point_count);

            while (glyph.flags.size() < point_count) {
                uint8_t flag = reader.read<uint8_t>();

                if (flag & std::to_underlying(Reserved)) {
                    std::println("Reserved simple glyph flag detected");
                    return false;
                }

                glyph.flags.push_back(flag);
                if (flag & std::to_underlying(Repeat_Flag)) {
                    uint8_t repeat_count = reader.read<uint8_t>();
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
                record.flags = (uint16_t)reader.read_bs<uint16_t>();
                // assert(!(record.flags & std::to_underlying(Reserved)));
                record.glyphIndex = reader.read_bs<uint16_t>();
                if (record.flags & std::to_underlying(Args_1_And_2_Are_Words)) {
                    if (record.flags & std::to_underlying(Args_Are_Xy_Values)) {
                        record.argument1 = reader.read_bs<int16_t>();
                        record.argument2 = reader.read_bs<int16_t>();
                    } else {
                        record.argument1 = reader.read_bs<uint16_t>();
                        record.argument2 = reader.read_bs<uint16_t>();
                    }
                } else {
                    if (record.flags & std::to_underlying(Args_Are_Xy_Values)) {
                        record.argument1 = reader.read<int8_t>();
                        record.argument2 = reader.read<int8_t>();
                    } else {
                        record.argument1 = reader.read<uint8_t>();
                        record.argument2 = reader.read<uint8_t>();
                    }
                }

                if (record.flags & std::to_underlying(We_Have_A_Scale)) {
                    int16_t scale = reader.read_bs<int16_t>();
                    record.xscale = scale;
                    record.yscale = scale;
                } else if (record.flags & std::to_underlying(We_Have_An_X_And_Y_Scale)) {
                    int16_t yscale = reader.read_bs<int16_t>();
                    int16_t xscale = reader.read_bs<int16_t>();
                    record.xscale = xscale;
                    record.yscale = yscale;
                } else if (record.flags & std::to_underlying(We_Have_A_Two_By_Two)) {
                    int16_t yscale = reader.read_bs<int16_t>();
                    int16_t scale01 = reader.read_bs<int16_t>();
                    int16_t scale10 = reader.read_bs<int16_t>();
                    int16_t xscale = reader.read_bs<int16_t>();
                    record.xscale = xscale;
                    record.scale01 = scale01;
                    record.scale10 = scale10;
                    record.yscale = yscale;
                }

                glyph.components.push_back(record);
            } while (glyph.components.back().flags & std::to_underlying(More_Components));

            if (glyph.components.back().flags & std::to_underlying(We_Have_Instructions)) {
                uint16_t numInstr = reader.read_bs<uint16_t>();
                glyph.instructions.resize(numInstr);
                for (uint16_t i = 0; i < numInstr; i++) {
                    uint8_t instruction = reader.read<uint8_t>();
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

Font::Font(std::vector<char> &&buffer) : buffer(std::move(buffer)) {}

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
            if ((code_point >= smdv.startCode[i]) &&
                (code_point <= smdv.endCode[i])) {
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

    throw std::runtime_error("Code point not supported or other format not checked"); // TODO.
}

Font parse_font(std::vector<char> &&buffer) {
    Font font{ std::move(buffer) };
    Reader reader{ *font.buffer };
    if (!font.parse_table_directory(reader)) throw std::runtime_error("Failed to parse table directory");
    if (!font.parse_cmap(reader)) throw std::runtime_error("Failed to parse cmap");
    if (!font.parse_head(reader)) throw std::runtime_error("Failed to parse head");
    if (!font.parse_hhea(reader)) throw std::runtime_error("Failed to parse hhea");
    if (!font.parse_maxp(reader)) throw std::runtime_error("Failed to parse maxp");
    if (!font.parse_hmtx(reader)) throw std::runtime_error("Failed to parse hmtx");
    if (!font.parse_os_2(reader)) throw std::runtime_error("Failed to parse OS/2");
    if (!font.parse_name(reader)) throw std::runtime_error("Failed to parse name");
    if (!font.parse_loca(reader)) throw std::runtime_error("Failed to parse loca");
    if (!font.parse_glyf(reader)) throw std::runtime_error("Failed to parse glyf");
    return font;
}

Font parse_font(Reader &reader) {
    Font font;
    if (!font.parse_table_directory(reader)) throw std::runtime_error("Failed to parse table directory");
    if (!font.parse_cmap(reader)) throw std::runtime_error("Failed to parse cmap");
    if (!font.parse_head(reader)) throw std::runtime_error("Failed to parse head");
    if (!font.parse_hhea(reader)) throw std::runtime_error("Failed to parse hhea");
    if (!font.parse_maxp(reader)) throw std::runtime_error("Failed to parse maxp");
    if (!font.parse_hmtx(reader)) throw std::runtime_error("Failed to parse hmtx");
    if (!font.parse_os_2(reader)) throw std::runtime_error("Failed to parse OS/2");
    if (!font.parse_name(reader)) throw std::runtime_error("Failed to parse name");
    if (!font.parse_loca(reader)) throw std::runtime_error("Failed to parse loca");
    if (!font.parse_glyf(reader)) throw std::runtime_error("Failed to parse glyf");
    return font;
}

bool is_font_collection(Reader &reader) {
    Font::Tag tag = (Font::Tag)reader.read<uint32_t>();
    bool is_font_collection = tag == Font::Tag::ttcf;

    reader.set_offset(0);
    return is_font_collection;
}

Collection parse_font_collection(std::vector<char> &&buffer) {
    Collection collection{ std::move(buffer) };
    Reader reader{ collection.buffer };

    Font::Tag tag = (Font::Tag)reader.read<uint32_t>();
    assert(tag == Font::Tag::ttcf);
    uint16_t majorVersion = reader.read_bs<uint16_t>();
    uint16_t minorVersion = reader.read_bs<uint16_t>();

    assert(minorVersion == 0);
    assert(majorVersion <= 2);

    uint32_t numFonts = reader.read_bs<uint32_t>();
    collection.fonts.reserve(numFonts);

    std::println("\tCollection with {} fonts", numFonts);

    std::vector<uint32_t> tableDirectoryOffsets;
    tableDirectoryOffsets.reserve(numFonts);
    for (uint32_t i = 0; i < numFonts; i++) {
        uint32_t table_directory_offset = reader.read_bs<uint32_t>();
        tableDirectoryOffsets.push_back(table_directory_offset);
    }

    std::span<const char> span = reader.get_span();

    if (majorVersion == 2) {
        Font::Tag dsigTag = (Font::Tag)reader.read<uint32_t>();
        if (dsigTag != Font::Tag::DSIG) {
            assert(std::to_underlying(dsigTag) == 0);
        }

        uint32_t dsigLength = reader.read_bs<uint32_t>();
        uint32_t dsigOffset = reader.read_bs<uint32_t>();

        if (dsigTag == Font::Tag::DSIG) {
            collection.dsig = { span.begin() + dsigOffset, span.begin() + dsigOffset + dsigLength };
        }
    }

    for (uint32_t i = 0; i < numFonts; i++) {
        uint32_t table_directory_offset = tableDirectoryOffsets[i];
        reader.set_offset(table_directory_offset);
        Font font = parse_font(reader);
        collection.fonts.push_back(std::move(font));
    }

    return collection;
}

Vector_2D<int16_t> Font::Font::Glyf::get_point(uint16_t point_index) const {
    Vector_2D<int16_t> point = {};
    point.x = xCoordinates[point_index];
    point.y = yCoordinates[point_index];
    return point;
}

Collection::Collection(std::vector<char> &&buffer) : buffer(std::move(buffer)) {}

std::variant<Collection, Font> parse(std::vector<char> &&buffer) {
    Reader reader(buffer);
    if (is_font_collection(reader)) {
        return parse_font_collection(std::move(buffer));
    } else {
        return parse_font(std::move(buffer));
    }
}

[[nodiscard]] std::variant<Collection, Font> parse_system_font(std::string_view name) {
    std::println("Parsing system font: {}", name);
    std::string path = std::format("C:\\WINDOWS\\FONTS\\{}", name);
    std::vector<char> font_data = read_file(path);
    Reader reader(font_data);
    if (is_font_collection(reader)) {
        Collection collection = parse_font_collection(std::move(font_data));
        return collection;
    } else {
        Font font = parse_font(std::move(font_data));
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

}