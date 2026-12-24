// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <bit>
#include <limits>

#include "shader_recompiler/ir/ir_emitter.h"
#include "video_core/amdgpu/pixel_format.h"

namespace Shader::IR {

/// Applies a component swizzle to a vec4.
inline Value ApplySwizzle(IREmitter& ir, const Value& vector, const AmdGpu::CompMapping& swizzle,
                          bool is_integer = false) {
    // Constants are indexed as 0..3 and components are 4-7, which matches the hardware dst_sel
    // encoding. Thus we can apply a swizzle using two vectors and a shuffle, using one vector of
    // constants and one of the components.
    const auto zero = ir.Imm32(0.f);
    const auto raw_one = ir.Imm32(std::bit_cast<f32>(1U));
    const auto one = is_integer ? raw_one : ir.Imm32(1.f);
    const auto constants_vec = ir.CompositeConstruct(zero, one, raw_one, zero);
    const auto swizzled =
        ir.CompositeShuffle(constants_vec, vector, size_t(swizzle.r), size_t(swizzle.g),
                            size_t(swizzle.b), size_t(swizzle.a));
    return swizzled;
}

/// Rotates a 32-bit value left by a constant amount.
inline U32 RotateLeft(IREmitter& ir, const U32& value, u32 amount) {
    return ir.BitwiseOr(U32{ir.ShiftLeftLogical(value, ir.Imm32(amount))},
                        U32{ir.ShiftRightLogical(value, ir.Imm32(32 - amount))});
}

/// Converts the integers of a 2_10_10_10 SNORM_NZ texel. The 2-bit component is unsigned, so it is
/// converted as unorm.
inline Value ConvertSint10ToSnormNz(IREmitter& ir, const Value& value) {
    const auto convert = [&](u32 comp) -> F32 {
        const U32 raw = ir.BitCast<U32>(F32{ir.CompositeExtract(value, comp)});
        if (comp == 3) {
            const U32 bits = ir.BitwiseAnd(raw, ir.Imm32(3U));
            return ir.FPDiv(ir.ConvertUToF(32, 32, bits), ir.Imm32(3.f));
        }
        const U32 twice_plus_one = ir.IAdd(ir.IMul(raw, ir.Imm32(2)), ir.Imm32(1));
        return ir.FPDiv(ir.ConvertSToF(32, 32, twice_plus_one), ir.Imm32(1023.f));
    };
    return ir.CompositeConstruct(convert(0), convert(1), convert(2), convert(3));
}

/// Unpacks a packed 32-bit buffer format to a vec4, with zero in the missing components.
/// 11_11_10 and 10_10_10_2 hold the same fields as 10_11_11 and 2_10_10_10, but with the narrow
/// one in the low bits as X, so they are rotated to have it on the top.
inline Value UnpackFormat32(IREmitter& ir, AmdGpu::DataFormat data_format,
                            AmdGpu::NumberFormat num_format, const U32& value) {
    const auto unpack_2_10_10_10 = [&](const U32& packed) -> Value {
        if (num_format != AmdGpu::NumberFormat::SnormNz) {
            return ir.Unpack2_10_10_10(num_format, packed);
        }
        return ConvertSint10ToSnormNz(ir, ir.Unpack2_10_10_10(AmdGpu::NumberFormat::Sint, packed));
    };
    if ((data_format == AmdGpu::DataFormat::Format10_11_11 ||
         data_format == AmdGpu::DataFormat::Format11_11_10) &&
        num_format != AmdGpu::NumberFormat::Float) {
        // The 11-bit formats only hold floats, the components of other number formats are zero.
        const F32 zero = ir.Imm32(0.f);
        return ir.CompositeConstruct(zero, zero, zero, zero);
    }
    switch (data_format) {
    case AmdGpu::DataFormat::Format10_11_11: {
        const Value xyz = ir.Unpack10_11_11(num_format, value);
        return ir.CompositeConstruct(ir.CompositeExtract(xyz, 0), ir.CompositeExtract(xyz, 1),
                                     ir.CompositeExtract(xyz, 2), ir.Imm32(0.f));
    }
    case AmdGpu::DataFormat::Format11_11_10: {
        const Value yzx = ir.Unpack10_11_11(num_format, RotateLeft(ir, value, 22));
        return ir.CompositeConstruct(ir.CompositeExtract(yzx, 2), ir.CompositeExtract(yzx, 0),
                                     ir.CompositeExtract(yzx, 1), ir.Imm32(0.f));
    }
    case AmdGpu::DataFormat::Format2_10_10_10:
        return unpack_2_10_10_10(value);
    case AmdGpu::DataFormat::Format10_10_10_2: {
        const Value yzwx = unpack_2_10_10_10(RotateLeft(ir, value, 30));
        return ir.CompositeConstruct(ir.CompositeExtract(yzwx, 3), ir.CompositeExtract(yzwx, 0),
                                     ir.CompositeExtract(yzwx, 1), ir.CompositeExtract(yzwx, 2));
    }
    default:
        UNREACHABLE_MSG("Unsupported packed data format: {}", data_format);
    }
}

/// Converts gamma corrected value to linear space
inline F32 ApplyGammaToLinear(IREmitter& ir, const F32& c) {
    const F32 a =
        ir.FPPow(ir.FPMul(ir.FPAdd(c, ir.Imm32(0.055f)), ir.Imm32(1.0f / 1.055f)), ir.Imm32(2.4f));
    const F32 b = ir.FPMul(c, ir.Imm32(1.0f / 12.92f));
    return IR::F32{ir.Select(ir.FPGreaterThan(c, ir.Imm32(0.04045f)), a, b)};
}

inline Value ApplyForceDegamma(IREmitter& ir, const Value& value) {
    auto x = F32{ir.CompositeExtract(value, 0)};
    auto y = F32{ir.CompositeExtract(value, 1)};
    auto z = F32{ir.CompositeExtract(value, 2)};
    auto w = F32{ir.CompositeExtract(value, 3)};
    // Gamma correction is only applied to RGB components
    x = ApplyGammaToLinear(ir, x);
    y = ApplyGammaToLinear(ir, y);
    z = ApplyGammaToLinear(ir, z);
    return ir.CompositeConstruct(x, y, z, w);
}

inline F32 ApplyUnormToUbnorm(IREmitter& ir, const F32& value, u32 max) {
    const float half = float(max / 2 + 1);
    const F32 stored = ir.FPMul(value, ir.Imm32(float(max)));
    const F32 biased = ir.FPDiv(ir.FPSub(stored, ir.Imm32(half)), ir.Imm32(half - 1.f));
    return ir.FPMax(biased, ir.Imm32(-1.f));
}

inline F32 ApplyUbnormToUnorm(IREmitter& ir, const F32& value, u32 max) {
    const float half = float(max / 2 + 1);
    const F32 stored = ir.FPAdd(ir.FPMul(value, ir.Imm32(half - 1.f)), ir.Imm32(half));
    return ir.FPDiv(stored, ir.Imm32(float(max)));
}

/// Applies a number conversion in the read direction.
inline F32 ApplyReadNumberConversion(IREmitter& ir, const F32& value,
                                     const AmdGpu::NumberConversion& conversion) {
    switch (conversion) {
    case AmdGpu::NumberConversion::None:
        return value;
    case AmdGpu::NumberConversion::UintToUscaled:
        return ir.ConvertUToF(32, 32, ir.BitCast<U32>(value));
    case AmdGpu::NumberConversion::SintToSscaled:
        return ir.ConvertSToF(32, 32, ir.BitCast<U32>(value));
    case AmdGpu::NumberConversion::UnormToUbnormNz:
        // Convert 0...1 to -1...1
        return ir.FPSub(ir.FPMul(value, ir.Imm32(2.f)), ir.Imm32(1.f));
    case AmdGpu::NumberConversion::Sint8ToSnormNz: {
        const IR::U32 additon = ir.IAdd(ir.IMul(ir.BitCast<U32>(value), ir.Imm32(2)), ir.Imm32(1));
        const IR::F32 left = ir.ConvertSToF(32, 32, additon);
        const IR::F32 max = ir.Imm32(float(std::numeric_limits<u8>::max()));
        return ir.FPDiv(left, max);
    }
    case AmdGpu::NumberConversion::Sint16ToSnormNz: {
        const IR::U32 additon = ir.IAdd(ir.IMul(ir.BitCast<U32>(value), ir.Imm32(2)), ir.Imm32(1));
        const IR::F32 left = ir.ConvertSToF(32, 32, additon);
        const IR::F32 max = ir.Imm32(float(std::numeric_limits<u16>::max()));
        return ir.FPDiv(left, max);
    }
    case AmdGpu::NumberConversion::Raw32:
        return value;
    case AmdGpu::NumberConversion::Uint32ToUnorm: {
        const auto float_val = ir.ConvertUToF(32, 32, ir.BitCast<U32>(value));
        return ir.FPDiv(float_val, ir.Imm32(static_cast<float>(std::numeric_limits<u32>::max())));
    }
    case AmdGpu::NumberConversion::SrgbToNorm: {
        return ApplyGammaToLinear(ir, value);
    }
    case AmdGpu::NumberConversion::Unorm8ToUbnorm:
        return ApplyUnormToUbnorm(ir, value, std::numeric_limits<u8>::max());
    case AmdGpu::NumberConversion::Unorm16ToUbnorm:
        return ApplyUnormToUbnorm(ir, value, std::numeric_limits<u16>::max());
    default:
        UNREACHABLE();
    }
}

inline Value ApplyReadNumberConversionVec4(IREmitter& ir, const Value& value,
                                           const AmdGpu::NumberConversion& conversion) {
    if (conversion == AmdGpu::NumberConversion::None) {
        return value;
    }
    if (conversion == AmdGpu::NumberConversion::Sint10ToSnormNz) {
        return ConvertSint10ToSnormNz(ir, value);
    }
    const auto x = ApplyReadNumberConversion(ir, F32{ir.CompositeExtract(value, 0)}, conversion);
    const auto y = ApplyReadNumberConversion(ir, F32{ir.CompositeExtract(value, 1)}, conversion);
    const auto z = ApplyReadNumberConversion(ir, F32{ir.CompositeExtract(value, 2)}, conversion);
    const auto w = ApplyReadNumberConversion(ir, F32{ir.CompositeExtract(value, 3)}, conversion);
    return ir.CompositeConstruct(x, y, z, w);
}

/// Applies a number conversion in the write direction.
inline F32 ApplyWriteNumberConversion(IREmitter& ir, const F32& value,
                                      const AmdGpu::NumberConversion& conversion) {
    switch (conversion) {
    case AmdGpu::NumberConversion::None:
        return value;
    case AmdGpu::NumberConversion::UintToUscaled:
        // Need to return float type to maintain IR semantics.
        return ir.BitCast<F32>(U32{ir.ConvertFToU(32, value)});
    case AmdGpu::NumberConversion::SintToSscaled:
        // Need to return float type to maintain IR semantics.
        return ir.BitCast<F32>(U32{ir.ConvertFToS(32, value)});
    case AmdGpu::NumberConversion::UnormToUbnormNz:
        // Convert -1...1 to 0...1
        return ir.FPDiv(ir.FPAdd(value, ir.Imm32(1.f)), ir.Imm32(2.f));
    case AmdGpu::NumberConversion::Sint8ToSnormNz: {
        const IR::F32 max = ir.Imm32(float(std::numeric_limits<u8>::max()));
        const IR::F32 mul = ir.FPMul(ir.FPClamp(value, ir.Imm32(-1.f), ir.Imm32(1.f)), max);
        const IR::F32 left = ir.FPSub(mul, ir.Imm32(1.f));
        const IR::U32 raw = ir.ConvertFToS(32, ir.FPDiv(left, ir.Imm32(2.f)));
        return ir.BitCast<F32>(raw);
    }
    case AmdGpu::NumberConversion::Sint16ToSnormNz: {
        const IR::F32 max = ir.Imm32(float(std::numeric_limits<u16>::max()));
        const IR::F32 mul = ir.FPMul(ir.FPClamp(value, ir.Imm32(-1.f), ir.Imm32(1.f)), max);
        const IR::F32 left = ir.FPSub(mul, ir.Imm32(1.f));
        const IR::U32 raw = ir.ConvertFToS(32, ir.FPDiv(left, ir.Imm32(2.f)));
        return ir.BitCast<F32>(raw);
    }
    case AmdGpu::NumberConversion::Raw32: {
        // The color block has no conversion for 32-bit SNORM, only the ends of the range come out.
        const F32 abs = ir.FPAbs(value);
        const U32 magnitude{ir.Select(ir.FPGreaterThanEqual(abs, ir.Imm32(1.f)),
                                      ir.Imm32(0x7fffffU), ir.Imm32(0U))};
        const U1 is_negative = ir.FPLessThan(value, ir.Imm32(0.f));
        const U32 negated = ir.BitwiseAnd(U32{ir.INeg(magnitude)}, ir.Imm32(0xffffffU));
        return ir.BitCast<F32>(U32{ir.Select(is_negative, negated, magnitude)});
    }
    case AmdGpu::NumberConversion::Uint32ToUnorm: {
        const auto clamped = ir.FPClamp(value, ir.Imm32(0.f), ir.Imm32(1.f));
        const auto unnormalized =
            ir.FPMul(clamped, ir.Imm32(static_cast<float>(std::numeric_limits<u32>::max())));
        // 1.0 is out of range of the integer, the hardware stores 0xffffff00 for it.
        return ir.BitCast<F32>(
            U32{ir.ConvertFToU(32, F32{ir.FPMin(unnormalized, ir.Imm32(4294967040.f))})});
    }
    case AmdGpu::NumberConversion::Unorm8ToUbnorm:
        return ApplyUbnormToUnorm(ir, value, std::numeric_limits<u8>::max());
    case AmdGpu::NumberConversion::Unorm16ToUbnorm:
        return ApplyUbnormToUnorm(ir, value, std::numeric_limits<u16>::max());
    default:
        UNREACHABLE();
    }
}

inline Value ApplyWriteNumberConversionVec4(IREmitter& ir, const Value& value,
                                            const AmdGpu::NumberConversion& conversion) {
    if (conversion == AmdGpu::NumberConversion::None) {
        return value;
    }
    const auto x = ApplyWriteNumberConversion(ir, F32{ir.CompositeExtract(value, 0)}, conversion);
    const auto y = ApplyWriteNumberConversion(ir, F32{ir.CompositeExtract(value, 1)}, conversion);
    const auto z = ApplyWriteNumberConversion(ir, F32{ir.CompositeExtract(value, 2)}, conversion);
    const auto w = ApplyWriteNumberConversion(ir, F32{ir.CompositeExtract(value, 3)}, conversion);
    return ir.CompositeConstruct(x, y, z, w);
}

/// Packs the components of 10_11_11 FLOAT or 11_11_10 FLOAT, the inverse of UnpackFormat32.
inline U32 PackFloat32(IREmitter& ir, AmdGpu::DataFormat data_format, const Value& value) {
    const auto pack = [&](u32 x, u32 y, u32 z) {
        return ir.Pack10_11_11(AmdGpu::NumberFormat::Float,
                               ir.CompositeConstruct(ir.CompositeExtract(value, x),
                                                     ir.CompositeExtract(value, y),
                                                     ir.CompositeExtract(value, z)));
    };
    return data_format == AmdGpu::DataFormat::Format10_11_11 ? pack(0, 1, 2)
                                                             : RotateLeft(ir, pack(1, 2, 0), 10);
}

/// Converts a float in 0..1 to a normalized integer. The product with max can round to the middle
/// of two integers, so the side it is on is taken from value * (max + 1) - middle >= value instead,
/// where the left side is exact close to the middle.
inline F32 QuantizeNorm(IREmitter& ir, const F32& value, u32 max) {
    const F32 lower = ir.FPTrunc(ir.FPMul(value, ir.Imm32(static_cast<float>(max))));
    const F32 middle = ir.FPAdd(lower, ir.Imm32(0.5f));
    const F32 scaled = ir.FPMul(value, ir.Imm32(static_cast<float>(max + 1)));
    const U1 is_upper = ir.FPGreaterThanEqual(ir.FPSub(scaled, middle), value);
    return F32{ir.Select(is_upper, ir.FPAdd(lower, ir.Imm32(1.f)), lower)};
}

/// Converts a float to a half float. The hardware rounds towards zero, so finite values never
/// become infinite, and keeps nothing but the sign of a NaN.
inline U32 EncodeHalf(IREmitter& ir, const F32& value) {
    const U32 raw = ir.BitCast<U32>(value);
    const U32 magnitude = ir.BitwiseAnd(raw, ir.Imm32(0x7fffffffU));
    const U32 sign =
        ir.BitwiseAnd(U32{ir.ShiftRightLogical(raw, ir.Imm32(16U))}, ir.Imm32(0x8000U));
    const U32 normal =
        ir.UMin(U32{ir.ShiftRightLogical(ir.ISub(magnitude, ir.Imm32(0x38000000U)), ir.Imm32(13U))},
                ir.Imm32(0x7bffU));
    const U32 denormal =
        ir.ConvertFToU(32, ir.FPMul(ir.BitCast<F32>(magnitude), ir.Imm32(0x1p24f)));
    const U32 finite{
        ir.Select(ir.ILessThan(magnitude, ir.Imm32(0x38800000U), false), denormal, normal)};
    const U32 special{ir.Select(ir.IEqual(magnitude, ir.Imm32(0x7f800000U)), ir.Imm32(0x7c00U),
                                ir.Imm32(0x7fffU))};
    return ir.BitwiseOr(sign, U32{ir.Select(ir.ILessThan(magnitude, ir.Imm32(0x7f800000U), false),
                                            finite, special)});
}

/// Converts a component to the integer that a formatted store writes for it, which may have bits
/// set above num_bits. Stores have no scaled formats, they are stored as the normalized ones.
inline U32 EncodeComponent(IREmitter& ir, const F32& value, AmdGpu::NumberFormat num_format,
                           u32 num_bits) {
    const U32 raw = ir.BitCast<U32>(value);
    const u32 unsigned_max = std::numeric_limits<u32>::max() >> (32 - num_bits);
    const u32 signed_max = unsigned_max >> 1;
    switch (num_format) {
    case AmdGpu::NumberFormat::Snorm:
    case AmdGpu::NumberFormat::Sscaled:
        if (num_bits == 32) {
            // Only the upper half has the value.
            return ir.ShiftLeftLogical(EncodeComponent(ir, value, num_format, 16), ir.Imm32(16U));
        }
        if (num_bits != 2) {
            const U1 is_negative = ir.FPLessThan(value, ir.Imm32(0.f));
            const F32 abs{ir.Select(is_negative, ir.FPNeg(value), value)};
            // NaN is stored as zero.
            const F32 clamped{ir.Select(ir.FPGreaterThan(abs, ir.Imm32(0.f)),
                                        ir.FPMin(abs, ir.Imm32(1.f)), ir.Imm32(0.f))};
            const F32 quantized = QuantizeNorm(ir, clamped, signed_max);
            return ir.ConvertFToS(32, F32{ir.Select(is_negative, ir.FPNeg(quantized), quantized)});
        }
        // The 2-bit component has no sign.
        [[fallthrough]];
    case AmdGpu::NumberFormat::Unorm:
    case AmdGpu::NumberFormat::Uscaled:
    case AmdGpu::NumberFormat::SnormNz: {
        if (num_bits == 32) {
            return ir.BitCast<U32>(
                ApplyWriteNumberConversion(ir, value, AmdGpu::NumberConversion::Uint32ToUnorm));
        }
        // NaN is stored as zero.
        const F32 clamped{ir.Select(ir.FPGreaterThan(value, ir.Imm32(0.f)),
                                    ir.FPMin(value, ir.Imm32(1.f)), ir.Imm32(0.f))};
        return ir.ConvertFToU(32, QuantizeNorm(ir, clamped, unsigned_max));
    }
    case AmdGpu::NumberFormat::Sint:
        if (num_bits == 32) {
            return raw;
        }
        if (num_bits != 2) {
            return ir.SClamp(raw, ir.Imm32(~signed_max), ir.Imm32(signed_max));
        }
        [[fallthrough]];
    case AmdGpu::NumberFormat::Uint:
        return num_bits == 32 ? raw : ir.UMin(raw, ir.Imm32(unsigned_max));
    case AmdGpu::NumberFormat::Float:
        switch (num_bits) {
        case 32:
            return raw;
        case 16:
            return EncodeHalf(ir, value);
        case 8:
            // Same as for loads, see RemapNumberFormat.
            return ir.UMin(raw, ir.Imm32(unsigned_max));
        default:
            break;
        }
        [[fallthrough]];
    default:
        UNREACHABLE_MSG("Unsupported number format {} for {} bits", num_format, num_bits);
    }
}

/// Applies the number conversion of an image store. The host converts the formats it has itself.
inline Value ApplyImageWriteConversionVec4(IREmitter& ir, const Value& value,
                                           AmdGpu::NumberFormat num_format,
                                           AmdGpu::DataFormat data_format) {
    const auto conversion = AmdGpu::MapNumberConversion(num_format, data_format);
    switch (conversion) {
    case AmdGpu::NumberConversion::UintToUscaled:
    case AmdGpu::NumberConversion::SintToSscaled:
    case AmdGpu::NumberConversion::Sint8ToSnormNz:
    case AmdGpu::NumberConversion::Sint16ToSnormNz:
    case AmdGpu::NumberConversion::Sint10ToSnormNz:
    case AmdGpu::NumberConversion::Raw32:
        break;
    default:
        return ApplyWriteNumberConversionVec4(ir, value, conversion);
    }
    const auto host_format = AmdGpu::RemapDataFormat(data_format);
    const bool is_10_bit = host_format == AmdGpu::DataFormat::Format2_10_10_10;
    const bool is_signed =
        AmdGpu::RemapNumberFormat(num_format, data_format) == AmdGpu::NumberFormat::Sint;
    const auto encode = [&](u32 comp) -> F32 {
        const u32 num_bits =
            is_10_bit ? (comp == 3 ? 2 : 10)
                      : AmdGpu::NumBitsPerElement(data_format) / AmdGpu::NumComponents(data_format);
        U32 encoded =
            EncodeComponent(ir, F32{ir.CompositeExtract(value, comp)}, num_format, num_bits);
        if (is_signed && num_bits != 32) {
            // Unsigned values have to be in the range of the signed host format too.
            encoded = ir.BitFieldExtract(encoded, ir.Imm32(0U), ir.Imm32(num_bits), true);
        }
        return ir.BitCast<F32>(encoded);
    };
    return ir.CompositeConstruct(encode(0), encode(1), encode(2), encode(3));
}

} // namespace Shader::IR
