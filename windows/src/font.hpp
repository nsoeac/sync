#pragma once

#include "fixed_point.hpp"

namespace otf {

constexpr Vector_2D<Fixed_Point> truncate(const Vector_2D<Fixed_Point> &point) {
    Vector_2D<Fixed_Point> result;
    result.x = fp::truncate(point.x);
    result.y = fp::truncate(point.y);
    return result;
}

constexpr bool between(const Fixed_Point &fixed_point, const Fixed_Point &first, const Fixed_Point &second) {
    if (first <= second) {
        if ((fixed_point < first) || (fixed_point > second)) {
            return false;
        }
    } else {
        if ((fixed_point < second) || (fixed_point > first)) {
            return false;
        }
    }

    return true;
}

constexpr bool between(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &first, const Vector_2D<Fixed_Point> &second) {
    if (!between(point.x, first.x, second.x)) {
        return false;
    }

    if (!between(point.y, first.y, second.y)) {
        return false;
    }

    return true;
}

constexpr Vector_2D<Fixed_Point> point_between(const Vector_2D<Fixed_Point> &first, const Vector_2D<Fixed_Point> &second) {
    Vector_2D<Fixed_Point> result;
    result.x = (first.x + second.x) / 2;
    result.y = (first.y + second.y) / 2;
    return result;
}

class Reader {
    std::span<const char> buffer;
    size_t offset_ = 0;
public:
    Reader(std::span<const char> buffer);
    operator bool() const;
    void set_offset(size_t new_offset);
    size_t offset() const;
    std::string read_utf16be_string(size_t size);
    std::span<const char> get_span() const;

    template <typename T>
        requires(sizeof(T) > 3)
    T read_3() {
        size_t new_offset = offset() + 3;
        assert(new_offset <= buffer.size());
        uint32_t value = *(uint32_t *)(buffer.data() + offset_);
        T adjusted_value = (T)(value & 0x00FF'FFFF);
        offset_ = new_offset;
        return adjusted_value;
    }

    template <typename T>
        requires(sizeof(T) > 3)
    T read_3_bs() {
        size_t new_offset = offset() + 3;
        assert(new_offset <= buffer.size());
        uint32_t value = *(uint32_t *)(buffer.data() + offset_);
        T adjusted_value = (T)(((value & 0x00FF'0000) >> 16) | (value & 0x0000'FF00) | ((value & 0x0000'00FF) << 16));
        offset_ = new_offset;
        return adjusted_value;
    }

    template <typename T>
    T read() {
        size_t new_offset = offset() + sizeof(T);
        assert(new_offset <= buffer.size());
        T value = *(T *)(buffer.data() + offset_);
        offset_ = new_offset;
        return value;
    }

    template <typename T>
    T read_bs() {
        T value = std::byteswap(read<T>());
        return value;
    }
};

template <typename K, typename V>
struct Map_Iterator {
    using iterator_type = std::tuple<typename std::vector<K>::iterator, typename std::vector<V>::iterator>;
    iterator_type its;

    Map_Iterator(iterator_type its) : its(its) {}

    Map_Iterator &operator++() {
        ++std::get<0>(its);
        ++std::get<1>(its);
        return *this;
    }

    auto operator*() {
        return std::tie(*std::get<0>(its), *std::get<1>(its));
    }

    bool operator==(const Map_Iterator &other) const {
        return std::get<0>(its) == std::get<0>(other.its);
    }

    operator iterator_type() const {
        return its;
    }
};

template <typename K, typename V, template <typename, typename> typename M>
struct Map_Index {
    constexpr operator V &() {
        return map.get(key);
    }

    constexpr operator const V &() const {
        return map.get(key);
    }

    template <typename V>
    constexpr void operator=(V &&value) {
        map.set(key, std::forward<V>(value));
    }
private:
    friend M<K, V>;

    M<K, V> &map;
    const K &key;

    constexpr Map_Index(M<K, V> &map, const K &key) noexcept : map(map), key(key) {}
};

template <typename K, typename V>
struct Map {
    constexpr Map() = default;

    constexpr Map(size_t count) {
        keys.reserve(count);
        values.reserve(count);
    }

    constexpr auto operator[](const K &key) {
        return Map_Index(*this, key);
    }

    template <typename V>
    constexpr void set(const K &key, V &&value) {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            auto value_it = values.begin() + std::distance(keys.begin(), key_it);
            *value_it = std::forward<V>(value);
        } else {
            keys.push_back(key);
            values.emplace_back(std::forward<V>(value));
        }
    }

    constexpr V &get(const K &key) {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            return values.begin() + std::distance(keys.begin(), key_it);
        } else {
            throw std::runtime_error("No entry");
        }
    }

    // TODO: Merge with non-const code above.
    constexpr const V &get(const K &key) const {
        if (auto key_it = std::ranges::find(keys, key); key_it != keys.end()) {
            return values.begin() + std::distance(keys.begin(), key_it);
        } else {
            throw std::runtime_error("No entry");
        }
    }

    constexpr Map_Iterator<K, V> begin() {
        return std::make_tuple(keys.begin(), values.begin());
    }

    constexpr Map_Iterator<K, V> end() {
        return std::make_tuple(keys.end(), values.end());
    }

    constexpr bool contains(const K &key) const {
        return std::ranges::any_of(keys, [&key](const auto &comparator) { return key == comparator; });
    }
private:
    std::vector<K> keys;
    std::vector<V> values;
};

struct Point {
    Vector_2D<int16_t> position;
    bool on_curve;

    Point(Vector_2D<int16_t> position, bool on_curve) : position(position), on_curve(on_curve) {}
};

struct Font {
    using FWORD = int16_t;
    using UFWORD = uint16_t;

    enum class Tag : uint32_t {
        ttcf = 'fctt',

        cmap = 'pamc',
        head = 'daeh',
        hhea = 'aehh',
        hmtx = 'xtmh',
        maxp = 'pxam',
        name = 'eman',
        OS_2 = '2/SO',
        post = 'tsop',

        cvt_ = ' tvc',
        fpgm = 'mgpf',
        glyf = 'fylg',
        loca = 'acol',
        prep = 'perp',
        gasp = 'psag',

        DSIG = 'GISD',
    };

    struct Table_Record {
        Tag tableTag = {};
        uint32_t checksum = 0;
        uint32_t offset = 0;
        uint32_t length = 0;
    };

    struct Cmap {
        enum class Platform_ID : uint16_t {
            Unicode = 0,
            Macintosh = 1,
            ISO = 2,
            Windows = 3,
            Custom = 4,
        };

        struct Encoding_Record {
            Platform_ID platformID = {};
            uint16_t encodingID = 0;
            uint32_t subtableOffset = 0;
        };

        enum class Unicode_Encoding_ID : uint16_t {
            Unicode_1_0 = 0,
            Unicode_1_1 = 1,
            ISO_IEC_10646_Semantics = 2,
            Unicode_2_0_BMP_Only = 3,
            Unicode_2_0_Full_Repertoire = 4,
            Unicode_Variation_Sequences = 5,
            Unicode_Full_Repertoire = 6,
        };

        enum class Macintosh_Encoding_ID : uint16_t {
            Roman = 0,
            Japanese = 1,
            Chinese_Traditional = 2,
            Korean = 3,
            Arabic = 4,
            Hebrew = 5,
            Greek = 6,
            Russian = 7,
            RSymbol = 8,
            Devanagari = 9,
            Gurmukhi = 10,
            Gujarati = 11,
            Odia = 12,
            Bangla = 13,
            Tamil = 14,
            Telugu = 15,
            Kannada = 16,
            Malayalam = 17,
            Sinhalese = 18,
            Burmese = 19,
            Khmer = 20,
            Thai = 21,
            Laotian = 22,
            Georgian = 23,
            Armenian = 24,
            Chinese_Simplified = 25,
            Tibetan = 26,
            Mongolian = 27,
            Geez = 28,
            Slavic = 29,
            Vietnamese = 30,
            Sindhi = 31,
            Uninterpreted = 32,
        };

        enum class ISO_Encoding_ID : uint16_t {
            Seven_Bit_ASCII = 0,
            ISO_10646 = 1,
            ISO_8859_1 = 2,
        };

        enum class Windows_Encoding_ID : uint16_t {
            Symbol = 0,
            Unicode_BMP = 1,
            ShiftJIS = 2,
            PRC = 3,
            Big5 = 4,
            Wansung = 5,
            Johab = 6,
            Reserved0 = 7,
            Reserved1 = 8,
            Reserved2 = 9,
            Unicode_Full_Repertoire = 10,
        };

        enum class Format : uint16_t {
            Byte_Encoding_Table = 0,
            High_Byte_Mapping_Through_Table = 2,
            Segment_Mapping_To_Delta_Values = 4,
            Trimmed_Table_Mapping = 6,
            Mixed_16_Bit_And_32_Bit_Coverage = 8,
            Trimmed_Array = 10,
            Segmented_Coverage = 12,
            Many_To_One_Range_Mappings = 13,
            Unicode_Variation_Sequences = 14,
            Invalid = 0xFFFF
        };

        struct Byte_Encoding_Table {
            std::vector<uint8_t> glyphIdArray;
        };

        struct Segment_Mapping_To_Delta_Values {
            std::vector<uint16_t> endCode;
            std::vector<uint16_t> startCode;
            std::vector<int16_t> idDelta;
            std::vector<uint16_t> idRangeOffset;
            std::vector<uint16_t> glyphIdArray;
        };

        struct Trimmed_Table_Mapping {
            uint16_t firstCode = 0;
            std::vector<uint16_t> glyphIdArray;
        };

        struct Variation_Selector {
            uint32_t varSelector = 0;
            uint32_t defaultUVSOffset = 0;
            uint32_t nonDefaultUVSOffset = 0;
        };

        struct Unicode_Range {
            uint32_t startUnicodeValue = 0;
            uint32_t additionalCount = 0;
        };

        struct UVS_Mapping_Record {
            uint32_t unicodeValue = 0;
            uint16_t glyphID = 0;
        };

        struct Unicode_Variation_Sequence {
            uint32_t varSelector;
            std::vector<Unicode_Range> ranges;
            std::vector<UVS_Mapping_Record> uvsMappings;
        };

        struct Unicode_Variation_Sequences {
            std::vector<Unicode_Variation_Sequence> variation_sequences;
        };

        struct Sequential_Map_Group {
            uint32_t startCharCode = 0;
            uint32_t endCharCode = 0;
            uint32_t startGlyphID = 0;
        };

        struct Segmented_Coverage {
            std::vector<Sequential_Map_Group> sequential_map_groups;
        };

        std::vector<Byte_Encoding_Table> byte_encoding_tables;
        std::vector<Segment_Mapping_To_Delta_Values> segment_mappings_to_delta_values;
        std::vector<Trimmed_Table_Mapping> trimmed_table_mappings;
        std::vector<Unicode_Variation_Sequences> unicode_variation_sequences;
        std::vector<Segmented_Coverage> segmented_coverages;
    };

    struct Head {
        uint16_t majorVersion = 0;
        uint16_t minorVersion = 0;
        uint32_t fontRevision = 0;
        uint32_t checksumAdjustment = 0;
        uint32_t magicNumber = 0;
        uint16_t flags = 0;
        uint16_t unitsPerEm = 0;
        uint64_t created = 0;
        uint64_t modified = 0;
        int16_t xMin = 0;
        int16_t yMin = 0;
        int16_t xMax = 0;
        int16_t yMax = 0;
        uint16_t macStyle = 0;
        uint16_t lowestRecPPEM = 0;
        int16_t fontDirectionHint = 0;
        int16_t indexToLocFormat = 0;
        int16_t glyphDataFormat = 0;
    };

    struct Hhea {
        uint16_t majorVersion = 0;
        uint16_t minorVersion = 0;
        FWORD ascender = 0;
        FWORD descender = 0;
        FWORD lineGap = 0;
        UFWORD advanceWidthMax = 0;
        FWORD minLeftSideBearing = 0;
        FWORD minRightSideBearing = 0;
        FWORD xMaxExtent = 0;
        int16_t caretSlopeRise = 0;
        int16_t caretSlopeRun = 0;
        int16_t caretOffset = 0;
        int16_t metricDataFormat = 0;
        uint16_t numberOfHMetrics = 0;
    };

    struct Long_Hor_Metric {
        UFWORD advanceWidth = 0;
        FWORD lsb = 0;
    };

    struct Maxp {
        uint32_t version = 0;
        uint16_t numGlyphs = 0;
        uint16_t maxPoints = 0;
        uint16_t maxContours = 0;
        uint16_t maxCompositePoints = 0;
        uint16_t maxCompositeContours = 0;
        uint16_t maxZones = 0;
        uint16_t maxTwilightPoints = 0;
        uint16_t maxStorage = 0;
        uint16_t maxFunctionDefs = 0;
        uint16_t maxInstructionDefs = 0;
        uint16_t maxStackElements = 0;
        uint16_t maxSizeOfInstructions = 0;
        uint16_t maxComponentElements = 0;
        uint16_t maxComponentDepth = 0;
    };

    struct Name {
        struct Name_Record {
            uint16_t platformID = 0;
            uint16_t encodingID = 0;
            uint16_t languageID = 0;
            uint16_t nameID = 0;
            uint16_t length = 0;
            uint16_t stringOffset = 0;
            std::string string;
        };

        struct Lang_Tag_Record {
            uint16_t length = 0;
            uint16_t langTagOffset = 0;
            std::string string;
        };

        std::vector<Name_Record> nameRecords;
        std::vector<Lang_Tag_Record> langTagRecords;
    };

    struct OS_2 {
        uint16_t version = 0;
        FWORD xAvgCharWidth = 0;
        uint16_t usWeightClass = 0;
        uint16_t usWidthClass = 0;
        uint16_t fsType = 0;
        FWORD ySubscriptXSize = 0;
        FWORD ySubscriptYSize = 0;
        FWORD ySubscriptXOffset = 0;
        FWORD ySubscriptYOffset = 0;
        FWORD ySuperscriptXSize = 0;
        FWORD ySuperscriptYSize = 0;
        FWORD ySuperscriptXOffset = 0;
        FWORD ySuperscriptYOffset = 0;
        FWORD yStrikeoutSize = 0;
        FWORD yStrikeoutPosition = 0;
        int16_t sFamilyClass = 0;
        uint8_t panose[10] = {};
        uint32_t ulUnicodeRange1 = 0;
        uint32_t ulUnicodeRange2 = 0;
        uint32_t ulUnicodeRange3 = 0;
        uint32_t ulUnicodeRange4 = 0;
        char achVendID[4] = {};
        uint16_t fsSelection = 0;
        uint16_t usFirstCharIndex = 0;
        uint16_t usLastCharIndex = 0;
        FWORD sTypoAscender = 0;
        FWORD sTypoDescender = 0;
        FWORD sTypoLineGap = 0;
        UFWORD usWinAscent = 0;
        UFWORD usWinDescent = 0;
        uint32_t ulCodePageRange1 = 0;
        uint32_t ulCodePageRange2 = 0;
        FWORD sxHeight = 0;
        FWORD sCapHeight = 0;
        uint16_t usDefaultChar = 0;
        uint16_t usBreakChar = 0;
        uint16_t usMaxContext = 0;
        uint16_t usLowerOpticalPointSize = 0;
        uint16_t usUpperOpticalPointSize = 0;
    };

    struct Glyf {
        enum class Component_Flags : uint16_t {
            Args_1_And_2_Are_Words = 0x0001,
            Args_Are_Xy_Values = 0x0002,
            Round_Xy_To_Grid = 0x0004,
            We_Have_A_Scale = 0x0008,
            More_Components = 0x0020,
            We_Have_An_X_And_Y_Scale = 0x0040,
            We_Have_A_Two_By_Two = 0x0080,
            We_Have_Instructions = 0x0100,
            Use_My_Metrics = 0x0200,
            Overlap_Compound = 0x0400,
            Scaled_Component_Offset = 0x0800,
            Unscaled_Component_Offset = 0x1000,
            Reserved = 0xE010,
        };

        enum class Simple_Flags : uint8_t {
            On_Curve_Point = 0x01,
            X_Short_Vector = 0x02,
            Y_Short_Vector = 0x04,
            Repeat_Flag = 0x08,
            X_Is_Same_Or_Positive_X_Short_Vector = 0x10,
            Y_Is_Same_Or_Positive_Y_Short_Vector = 0x20,
            Overlap_Simple = 0x40,
            Reserved = 0x80,
        };

        struct Component_Glyph_Record {
            uint16_t flags = 0;
            uint16_t glyphIndex = 0;
            int32_t argument1 = 0;
            int32_t argument2 = 0;
            int16_t xscale = 0;
            int16_t scale01 = 0;
            int16_t scale10 = 0;
            int16_t yscale = 0;
        };

        int16_t numberOfContours = 0;
        int16_t xMin = 0;
        int16_t yMin = 0;
        int16_t xMax = 0;
        int16_t yMax = 0;
        std::vector<uint16_t> endPtsOfContours;
        std::vector<uint8_t> instructions; // Instructions past the last end point index are for composites.
        std::vector<uint8_t> flags;
        std::vector<int16_t> xCoordinates;
        std::vector<int16_t> yCoordinates;
        std::vector<Component_Glyph_Record> components;
        bool on_curve(uint16_t point_index) const;
        Vector_2D<int16_t> get_point_position(uint16_t point_index) const;

        Point get_point(uint16_t point_index) const {
            Vector_2D<int16_t> position = get_point_position(point_index);
            bool is_on_curve = on_curve(point_index);
            Point point{ position, is_on_curve };
            return point;
        }
    };

    std::vector<Table_Record> directory;
    Cmap cmap;
    Head head;
    Hhea hhea;
    std::vector<Long_Hor_Metric> hmtx;
    Maxp maxp;
    Name name;
    OS_2 os_2;
    std::vector<Glyf> glyf;
    std::vector<uint32_t> loca;
    std::optional<std::vector<char>> buffer;
    uint32_t get_glyph_index(uint32_t code_point) const;
    std::vector<int16_t> read_coords(Reader &reader, const std::vector<uint8_t> &flags, int16_t min, int16_t max, Glyf::Simple_Flags short_flag, Glyf::Simple_Flags same_flag);
    bool go_to(Reader &reader, Tag tag, size_t offset = 0);
    bool parse_table_directory(Reader &reader);
    bool parse_cmap(Reader &reader);
    bool parse_head(Reader &reader);
    bool parse_hhea(Reader &reader);
    bool parse_maxp(Reader &reader);
    bool parse_hmtx(Reader &reader);
    bool parse_os_2(Reader &reader);
    bool parse_name(Reader &reader);
    bool parse_loca(Reader &reader);
    bool parse_glyf(Reader &reader);
    void parse(Reader &reader);
    Font(Reader &reader);
    Font(std::vector<char> &&buffer);
};

struct Collection {
    std::span<const char> dsig;
    std::vector<Font> fonts;
    std::vector<char> buffer;
    Collection(std::vector<char> &&buffer);
};

std::variant<Collection, Font> parse(std::vector<char> &&buffer);
[[nodiscard]] std::variant<Collection, Font> parse_system_font(std::string_view name);
void parse_system_fonts();

enum class Paragraph_Alignment {
    Top,
    Centre,
    Bottom,
};

enum class Text_Alignment {
    Left,
    Centre,
    Right,
};

struct Parameters {
    Paragraph_Alignment paragraph_alignment = {};
    Text_Alignment text_alignment = {};
    bool wrap = false;
};

struct Cell {
    uint32_t row;
    uint32_t column;
    int32_t fill;
    int32_t coverage;

    Cell(uint32_t row, uint32_t column, int32_t fill, int32_t coverage) : row(row), column(column), fill(fill), coverage(coverage) {
        if ((coverage < -64) || (coverage > 64)) {
            throw std::runtime_error("Coverage outside valid range");
        }
        if ((fill < -4096) || (fill > 4096)) {
            throw std::runtime_error("Fill outside valid range");
        }
    }
};

inline std::strong_ordering operator<=>(const Cell &first, const Cell &second) {
    if (first.row < second.row) {
        return std::strong_ordering::less;
    } else if (first.row > second.row) {
        return std::strong_ordering::greater;
    } else if (first.coverage > second.coverage) {
        return std::strong_ordering::less;
    } else if (first.coverage < second.coverage) {
        return std::strong_ordering::greater;
    } else {
        return first.column <=> second.column;
    }
}

struct Format {
    uint32_t point_size;
    uint32_t dpi;
    Fixed_Point scale_factor;
    uint32_t line_height;
    int32_t ascender;
    int32_t descender;

    Format(uint32_t point_size, uint32_t dpi, Fixed_Point scale_factor, uint32_t line_height, int32_t ascender, int32_t descender) : point_size(point_size), dpi(dpi), scale_factor(scale_factor), line_height(line_height), ascender(ascender), descender(descender) {}
};

struct Glyph_Rasterisation_State {
    const Font::Glyf &glyph;
    const Format &format;
    const Vector_2D<Fixed_Point> min;
    const Vector_2D<Fixed_Point> max;
    const uint32_t rows;
    const uint32_t columns;
    const Fixed_Point scale_factor;
    std::vector<Cell> cells;

    Glyph_Rasterisation_State(const Font::Glyf &glyph, const Format &format, Vector_2D<Fixed_Point> min, Vector_2D<Fixed_Point> max, uint32_t rows, uint32_t columns) : glyph(glyph), format(format), min(min), max(max), rows(rows), columns(columns) {}

    uint32_t get_row_of_end_point(const Vector_2D<Fixed_Point> &point, bool dy_is_positive) const;
    uint32_t get_row_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dy_is_positive) const;
    uint32_t get_column_of_end_point(const Vector_2D<Fixed_Point> &point, bool dx_is_positive) const;
    uint32_t get_column_of_current_point(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, bool dx_is_positive) const;
    Fixed_Point get_next_x(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_column, uint32_t end_column, bool dx_is_positive) const;
    Fixed_Point get_next_y(const Vector_2D<Fixed_Point> &point, const Vector_2D<Fixed_Point> &end_point, uint32_t current_row, uint32_t end_row, bool dy_is_positive) const;

    std::vector<std::byte> rasterise();
    void add_line(const Vector_2D<Fixed_Point> &start, const Vector_2D<Fixed_Point> &end);
    void add_bezier(const Vector_2D<Fixed_Point> &start, const Vector_2D<Fixed_Point> &control, const Vector_2D<Fixed_Point> &end);
};

struct Glyph_Layout {
    uint32_t width;
    uint32_t height;
    int32_t horizontal_offset;
    int32_t vertical_offset;
    Glyph_Layout(uint32_t width, uint32_t height, int32_t horizontal_offset, int32_t vertical_offset) : width(width), height(height), horizontal_offset(horizontal_offset), vertical_offset(vertical_offset) {}
};

struct Glyph : public Glyph_Layout {
    std::vector<std::byte> bitmap;
    Glyph(std::vector<std::byte> &&bitmap, uint32_t width, uint32_t height, int32_t horizontal_offset, int32_t vertical_offset) : bitmap(std::move(bitmap)), Glyph_Layout{ width, height, horizontal_offset, vertical_offset } {}
};

struct Font_Resource {
    Font font;
    std::vector<Format> formats;

    Font_Resource(Font &&font) : font(std::move(font)) {}

    Format get_format(uint32_t point_size, uint32_t dpi) {
        auto it = std::ranges::find_if(formats, [&point_size, &dpi](Format &format) { return (format.point_size == point_size) && (format.dpi == dpi); });
        if (it != formats.end()) {
            return *it;
        } else {
            uint32_t ppem = static_cast<uint32_t>(fp::truncate((Fixed_Point{ point_size } * dpi) / 72));
            Fixed_Point scale_factor = Fixed_Point{ ppem } / font.head.unitsPerEm;
            uint32_t line_height = static_cast<uint32_t>(fp::truncate_up(scale_factor * ((font.os_2.sTypoAscender - font.os_2.sTypoDescender) + font.os_2.sTypoLineGap)));
            int32_t ascender = static_cast<int32_t>(fp::truncate_up(scale_factor * font.os_2.sTypoAscender));
            int32_t descender = static_cast<int32_t>(fp::truncate_up(scale_factor * font.os_2.sTypoDescender));
            Format format{ point_size, dpi, scale_factor, line_height, ascender, descender };
            formats.push_back(format);
            return format;
        }
    }
};

[[nodiscard]] Glyph rasterise_glyph(Font_Resource &resource, uint32_t point_size, uint32_t dpi, uint32_t glyph_index);

}