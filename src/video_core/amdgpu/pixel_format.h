// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string_view>
#include <fmt/format.h>
#include "common/assert.h"
#include "common/types.h"

namespace AmdGpu {

// Table 8.13 Data and Image Formats [Sea Islands Series Instruction Set Architecture]
enum class DataFormat : u32 {
    FormatInvalid = 0,
    Format8 = 1,
    Format16 = 2,
    Format8_8 = 3,
    Format32 = 4,
    Format16_16 = 5,
    Format10_11_11 = 6,
    Format11_11_10 = 7,
    Format10_10_10_2 = 8,
    Format2_10_10_10 = 9,
    Format8_8_8_8 = 10,
    Format32_32 = 11,
    Format16_16_16_16 = 12,
    Format32_32_32 = 13,
    Format32_32_32_32 = 14,
    Format5_6_5 = 16,
    Format1_5_5_5 = 17,
    Format5_5_5_1 = 18,
    Format4_4_4_4 = 19,
    Format8_24 = 20,
    Format24_8 = 21,
    FormatX24_8_32 = 22,
    FormatGB_GR = 32,
    FormatBG_RG = 33,
    Format5_9_9_9 = 34,
    FormatBc1 = 35,
    FormatBc2 = 36,
    FormatBc3 = 37,
    FormatBc4 = 38,
    FormatBc5 = 39,
    FormatBc6 = 40,
    FormatBc7 = 41,
    FormatFmask8_S2_F1 = 44,
    FormatFmask8_S4_F1 = 45,
    FormatFmask8_S8_F1 = 46,
    FormatFmask8_S2_F2 = 47,
    FormatFmask8_S4_F2 = 48,
    FormatFmask8_S4_F4 = 49,
    FormatFmask16_S16_F1 = 50,
    FormatFmask16_S8_F2 = 51,
    FormatFmask32_S16_F2 = 52,
    FormatFmask32_S8_F4 = 53,
    FormatFmask32_S8_F8 = 54,
    FormatFmask64_S16_F4 = 55,
    FormatFmask64_S16_F8 = 56,
    Format4_4 = 57,
    Format6_5_5 = 58,
    Format1 = 59,
    Format1_Reversed = 60,
    Format32_As_8 = 61,
    Format32_As_8_8 = 62,
    Format32_As_32_32_32_32 = 63,
};
constexpr u32 NUM_DATA_FMTS = static_cast<u32>(DataFormat::Format32_As_32_32_32_32) + 1;

enum class NumberFormat : u32 {
    Unorm = 0,
    Snorm = 1,
    Uscaled = 2,
    Sscaled = 3,
    Uint = 4,
    Sint = 5,
    SnormNz = 6,
    Float = 7,
    Srgb = 9,
    Ubnorm = 10,
    UbnormNz = 11,
    Ubint = 12,
    Ubscaled = 13,
};
constexpr u32 NUM_NUMBER_FMTS = static_cast<u32>(NumberFormat::Ubscaled) + 1;

enum class NumberClass : u8 {
    Float = 0,
    Sint = 1,
    Uint = 2,
};

enum class CompSwizzle : u16 {
    Zero = 0,
    One = 1,
    RawOne = 2,
    Reserved3 = 3,
    Red = 4,
    Green = 5,
    Blue = 6,
    Alpha = 7,
};

enum class NumberConversion : u8 {
    None = 0,
    UintToUscaled = 1,
    SintToSscaled = 2,
    UnormToUbnormNz = 3,
    Sint8ToSnormNz = 4,
    Sint16ToSnormNz = 5,
    Uint32ToUnorm = 6,
    SrgbToNorm = 7,
    Unorm8ToUbnorm = 8,
    Unorm16ToUbnorm = 9,
    Raw32 = 10,
    Uint10ToSnorm = 11,
    Uint10ToSscaled = 12,
    Uint10ToSint = 13,
    Uint10ToSnormNz = 14,
};

union CompMapping {
    u16 raw;
    struct {
        CompSwizzle r : 4;
        CompSwizzle g : 4;
        CompSwizzle b : 4;
        CompSwizzle a : 4;
    };

    bool operator==(const CompMapping& other) const {
        return raw == other.raw;
    }

    CompSwizzle Get(u32 i) const {
        return CompSwizzle((raw >> (i * 4)) & 0xf);
    }

    void Set(u32 i, CompSwizzle swizzle) {
        raw &= ~(0xf << (i * 4));
        raw |= u16(swizzle) << (i * 4);
    }

    template <typename T>
    [[nodiscard]] std::array<T, 4> Apply(const std::array<T, 4>& data) const {
        return {
            ApplySingle(data, r),
            ApplySingle(data, g),
            ApplySingle(data, b),
            ApplySingle(data, a),
        };
    }

    [[nodiscard]] u32 ApplyMask(u32 mask) const {
        u32 swizzled_mask{};
        for (u32 i = 0; i < 4; ++i) {
            swizzled_mask |= ((mask >> Map(i)) & 1) << i;
        }
        return swizzled_mask;
    }

    [[nodiscard]] u32 Map(u32 comp) const {
        const u32 swizzled_comp = u32(raw >> (comp * 4)) & 0xf;
        constexpr u32 min_comp = u32(AmdGpu::CompSwizzle::Red);
        return swizzled_comp >= min_comp ? swizzled_comp - min_comp : comp;
    }

private:
    template <typename T>
    T ApplySingle(const std::array<T, 4>& data, const CompSwizzle swizzle) const {
        switch (swizzle) {
        case CompSwizzle::Zero:
            return T(0);
        case CompSwizzle::One:
            return T(1);
        case CompSwizzle::Red:
            return data[0];
        case CompSwizzle::Green:
            return data[1];
        case CompSwizzle::Blue:
            return data[2];
        case CompSwizzle::Alpha:
            return data[3];
        default:
            UNREACHABLE();
        }
    }
};

static constexpr CompMapping IdentityMapping = {
    .r = CompSwizzle::Red,
    .g = CompSwizzle::Green,
    .b = CompSwizzle::Blue,
    .a = CompSwizzle::Alpha,
};

constexpr bool Is32BitPerComponent(const DataFormat format) {
    switch (format) {
    case DataFormat::Format32:
    case DataFormat::Format32_32:
    case DataFormat::Format32_32_32:
    case DataFormat::Format32_32_32_32:
        return true;
    default:
        return false;
    }
}

constexpr bool Is10BitPerComponent(const DataFormat format) {
    return format == DataFormat::Format10_10_10_2 || format == DataFormat::Format2_10_10_10;
}

constexpr DataFormat RemapDataFormat(const DataFormat format) {
    switch (format) {
    case DataFormat::Format11_11_10:
        return DataFormat::Format10_11_11;
    case DataFormat::Format10_10_10_2:
        return DataFormat::Format2_10_10_10;
    default:
        return format;
    }
}

constexpr NumberFormat RemapNumberFormat(const NumberFormat format, const DataFormat data_format) {
    if (Is10BitPerComponent(data_format) && format != NumberFormat::Unorm) {
        // Hosts may lack the signed formats, and those have a signed 2-bit component.
        return NumberFormat::Uint;
    }
    switch (format) {
    case NumberFormat::Snorm:
        return Is32BitPerComponent(data_format) ? NumberFormat::Uint : format;
    case NumberFormat::Unorm: {
        switch (data_format) {
        case DataFormat::Format32:
        case DataFormat::Format32_32:
        case DataFormat::Format32_32_32:
        case DataFormat::Format32_32_32_32:
            return NumberFormat::Uint;
        default:
            return format;
        }
    }
    case NumberFormat::Srgb:
        switch (data_format) {
        case DataFormat::FormatBc4:
        case DataFormat::FormatBc5:
        case DataFormat::FormatBc6:
            // BC4/BC5 store non-color data (single/two-channel, used for normal maps),
            // and BC6 is HDR float, none have sRGB Vulkan equivalents.
            return NumberFormat::Unorm;
        default:
            return format;
        }
    case NumberFormat::Uscaled:
        return NumberFormat::Uint;
    case NumberFormat::Sscaled:
    case NumberFormat::SnormNz:
        return NumberFormat::Sint;
    case NumberFormat::Ubnorm:
    case NumberFormat::UbnormNz:
        return NumberFormat::Unorm;
    case NumberFormat::Float:
        if (data_format == DataFormat::Format8) {
            // Games may ask for 8-bit float when they want to access the stencil component
            // of a depth-stencil image. Change to unsigned int to match the stencil format.
            // This is also the closest approximation to pass the bits through unconverted.
            return NumberFormat::Uint;
        }
        [[fallthrough]];
    default:
        return format;
    }
}

constexpr NumberConversion MapNumberConversion(const NumberFormat num_fmt,
                                               const DataFormat data_fmt) {
    if (Is10BitPerComponent(data_fmt)) {
        switch (num_fmt) {
        case NumberFormat::Snorm:
            return NumberConversion::Uint10ToSnorm;
        case NumberFormat::Uscaled:
            return NumberConversion::UintToUscaled;
        case NumberFormat::Sscaled:
            return NumberConversion::Uint10ToSscaled;
        case NumberFormat::Sint:
            return NumberConversion::Uint10ToSint;
        case NumberFormat::SnormNz:
            return NumberConversion::Uint10ToSnormNz;
        default:
            return NumberConversion::None;
        }
    }
    switch (num_fmt) {
    case NumberFormat::Unorm: {
        switch (data_fmt) {
        case DataFormat::Format32:
        case DataFormat::Format32_32:
        case DataFormat::Format32_32_32:
        case DataFormat::Format32_32_32_32:
            return NumberConversion::Uint32ToUnorm;
        default:
            return NumberConversion::None;
        }
    }
    case NumberFormat::Srgb:
        switch (data_fmt) {
        case DataFormat::FormatBc4:
        case DataFormat::FormatBc5:
            // BC4/BC5 have no sRGB variant; no conversion needed (treated as Unorm).
            return NumberConversion::None;
        case DataFormat::FormatBc6:
            return NumberConversion::SrgbToNorm;
        default:
            return NumberConversion::None;
        }
    case NumberFormat::Snorm:
        return Is32BitPerComponent(data_fmt) ? NumberConversion::Raw32 : NumberConversion::None;
    case NumberFormat::Uscaled:
        return NumberConversion::UintToUscaled;
    case NumberFormat::Sscaled:
        return NumberConversion::SintToSscaled;
    case NumberFormat::Ubnorm: {
        switch (data_fmt) {
        case DataFormat::Format8:
        case DataFormat::Format8_8:
        case DataFormat::Format8_8_8_8:
        case DataFormat::FormatBc5:
            return NumberConversion::Unorm8ToUbnorm;
        case DataFormat::Format16:
        case DataFormat::Format16_16:
        case DataFormat::Format16_16_16_16:
            return NumberConversion::Unorm16ToUbnorm;
        default:
            return NumberConversion::UnormToUbnormNz;
        }
    }
    case NumberFormat::UbnormNz:
        return NumberConversion::UnormToUbnormNz;
    case NumberFormat::SnormNz: {
        switch (data_fmt) {
        case DataFormat::Format8:
        case DataFormat::Format8_8:
        case DataFormat::Format8_8_8_8:
            return NumberConversion::Sint8ToSnormNz;
        case DataFormat::Format16:
        case DataFormat::Format16_16:
        case DataFormat::Format16_16_16_16:
            return NumberConversion::Sint16ToSnormNz;
        case DataFormat::Format32:
        case DataFormat::Format32_32:
        case DataFormat::Format32_32_32:
        case DataFormat::Format32_32_32_32:
            return NumberConversion::Raw32;
        default:
            UNREACHABLE_MSG("data_fmt = {}", u32(data_fmt));
        }
    }
    default:
        return NumberConversion::None;
    }
}

/// Returns the data format of a buffer. Format 15 is reserved and behaves like the invalid format.
constexpr DataFormat BufferDataFormat(const DataFormat data_fmt) {
    return u32(data_fmt) == 15 ? DataFormat::FormatInvalid : data_fmt;
}

/// Returns the number format to load a buffer format with. Unlike for images, a number format that
/// the data format does not support is not converted.
constexpr NumberFormat RemapBufferNumberFormat(const NumberFormat num_fmt,
                                               const DataFormat data_fmt) {
    if (data_fmt == DataFormat::FormatInvalid || Is32BitPerComponent(data_fmt)) {
        // The dwords are loaded as they are.
        return num_fmt == NumberFormat::Uint || num_fmt == NumberFormat::Sint ? num_fmt
                                                                              : NumberFormat::Float;
    }
    if (Is10BitPerComponent(data_fmt)) {
        switch (num_fmt) {
        case NumberFormat::Uscaled:
            return NumberFormat::Uint;
        case NumberFormat::Sscaled:
            return NumberFormat::Sint;
        default:
            return num_fmt;
        }
    }
    return RemapNumberFormat(num_fmt, data_fmt);
}

/// Returns the conversion that follows the unpacking with the format of RemapBufferNumberFormat.
constexpr NumberConversion MapBufferNumberConversion(const NumberFormat num_fmt,
                                                     const DataFormat data_fmt) {
    if (data_fmt == DataFormat::FormatInvalid || Is32BitPerComponent(data_fmt)) {
        return NumberConversion::None;
    }
    if (Is10BitPerComponent(data_fmt)) {
        switch (num_fmt) {
        case NumberFormat::Uscaled:
            return NumberConversion::UintToUscaled;
        case NumberFormat::Sscaled:
            return NumberConversion::SintToSscaled;
        default:
            return NumberConversion::None;
        }
    }
    if (num_fmt == NumberFormat::SnormNz &&
        (data_fmt == DataFormat::Format10_11_11 || data_fmt == DataFormat::Format11_11_10)) {
        return NumberConversion::Sint8ToSnormNz;
    }
    return MapNumberConversion(num_fmt, data_fmt);
}

constexpr NumberClass GetNumberClass(const NumberFormat nfmt) {
    switch (nfmt) {
    case NumberFormat::Sint:
        return NumberClass::Sint;
    case NumberFormat::Uint:
        return NumberClass::Uint;
    default:
        return NumberClass::Float;
    }
}

constexpr bool IsRgb(CompSwizzle swizzle) {
    return swizzle == CompSwizzle::Red || swizzle == CompSwizzle::Green ||
           swizzle == CompSwizzle::Blue;
}

constexpr bool IsInteger(const NumberFormat nfmt) {
    return nfmt == NumberFormat::Sint || nfmt == NumberFormat::Uint;
}

/// Returns true when the shader gets the integers as they are. When they are converted to float,
/// SEL_1 is 1.0 like for the other float formats.
constexpr bool IsInteger(const NumberFormat nfmt, const NumberConversion num_conversion) {
    return IsInteger(nfmt) && (num_conversion == NumberConversion::None ||
                               num_conversion == NumberConversion::Uint10ToSint);
}

constexpr bool IsBlockCoded(DataFormat format) {
    return format >= DataFormat::FormatBc1 && format <= DataFormat::FormatBc7;
}

constexpr bool IsFmask(DataFormat format) {
    return format >= DataFormat::FormatFmask8_S2_F1 && format <= DataFormat::FormatFmask64_S16_F8;
}

std::string_view NameOf(DataFormat fmt);
std::string_view NameOf(NumberFormat fmt);

constexpr u32 NUM_ENTRIES = 42;

extern const std::array<s32, NUM_ENTRIES> NUM_COMPONENTS;
extern const std::array<s32, NUM_ENTRIES> BITS_PER_BLOCK;
extern const std::array<s32, NUM_ENTRIES> BITS_PER_ELEMENT;

constexpr u32 NumComponents(DataFormat format) noexcept {
    const u32 index = static_cast<u32>(format);
    return NUM_COMPONENTS[index];
}

constexpr u32 NumBitsPerBlock(DataFormat format) noexcept {
    const u32 index = static_cast<u32>(format);
    return BITS_PER_BLOCK[index];
}

constexpr u32 NumBitsPerElement(DataFormat format) noexcept {
    const u32 index = static_cast<u32>(format);
    return BITS_PER_ELEMENT[index];
}

} // namespace AmdGpu

template <>
struct fmt::formatter<AmdGpu::DataFormat> {
    constexpr auto parse(format_parse_context& ctx) {
        return ctx.begin();
    }
    auto format(AmdGpu::DataFormat fmt, format_context& ctx) const {
        return fmt::format_to(ctx.out(), "{}", AmdGpu::NameOf(fmt));
    }
};

template <>
struct fmt::formatter<AmdGpu::NumberFormat> {
    constexpr auto parse(format_parse_context& ctx) {
        return ctx.begin();
    }
    auto format(AmdGpu::NumberFormat fmt, format_context& ctx) const {
        return fmt::format_to(ctx.out(), "{}", AmdGpu::NameOf(fmt));
    }
};
