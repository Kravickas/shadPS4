// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <bit>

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

/// Unpacks a packed 32-bit buffer format to a vec4, with zero in the missing components.
/// 11_11_10 and 10_10_10_2 hold the same fields as 10_11_11 and 2_10_10_10, but with the narrow
/// one in the low bits as X, so they are rotated to have it on the top.
inline Value UnpackFormat32(IREmitter& ir, AmdGpu::DataFormat data_format,
                            AmdGpu::NumberFormat num_format, const U32& value) {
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
        return ir.Unpack2_10_10_10(num_format, value);
    case AmdGpu::DataFormat::Format10_10_10_2: {
        const Value yzwx = ir.Unpack2_10_10_10(num_format, RotateLeft(ir, value, 30));
        return ir.CompositeConstruct(ir.CompositeExtract(yzwx, 3), ir.CompositeExtract(yzwx, 0),
                                     ir.CompositeExtract(yzwx, 1), ir.CompositeExtract(yzwx, 2));
    }
    default:
        UNREACHABLE_MSG("Unsupported packed data format: {}", data_format);
    }
}

/// Packs the components of a packed 32-bit buffer format, the inverse of UnpackFormat32.
inline U32 PackFormat32(IREmitter& ir, AmdGpu::DataFormat data_format,
                        AmdGpu::NumberFormat num_format, const Value& value) {
    switch (data_format) {
    case AmdGpu::DataFormat::Format10_11_11:
        return ir.Pack10_11_11(num_format, value);
    case AmdGpu::DataFormat::Format11_11_10: {
        const Value yzx =
            ir.CompositeConstruct(ir.CompositeExtract(value, 1), ir.CompositeExtract(value, 2),
                                  ir.CompositeExtract(value, 0));
        return RotateLeft(ir, ir.Pack10_11_11(num_format, yzx), 10);
    }
    case AmdGpu::DataFormat::Format2_10_10_10:
        return ir.Pack2_10_10_10(num_format, value);
    case AmdGpu::DataFormat::Format10_10_10_2: {
        const Value yzwx =
            ir.CompositeConstruct(ir.CompositeExtract(value, 1), ir.CompositeExtract(value, 2),
                                  ir.CompositeExtract(value, 3), ir.CompositeExtract(value, 0));
        return RotateLeft(ir, ir.Pack2_10_10_10(num_format, yzwx), 2);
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
    case AmdGpu::NumberConversion::Uint32ToUnorm: {
        const auto clamped = ir.FPClamp(value, ir.Imm32(0.f), ir.Imm32(1.f));
        const auto unnormalized =
            ir.FPMul(clamped, ir.Imm32(static_cast<float>(std::numeric_limits<u32>::max())));
        return ir.BitCast<F32>(U32{ir.ConvertFToU(32, unnormalized)});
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

} // namespace Shader::IR
