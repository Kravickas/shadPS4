// SPDX-FileCopyrightText: Copyright 2025 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "shader_recompiler/info.h"
#include "shader_recompiler/ir/basic_block.h"
#include "shader_recompiler/ir/ir_emitter.h"
#include "shader_recompiler/ir/program.h"
#include "shader_recompiler/ir/reinterpret.h"
#include "video_core/amdgpu/resource.h"

namespace Shader::Optimization {

struct FormatInfo {
    AmdGpu::DataFormat data_format;
    AmdGpu::NumberFormat num_format; ///< Number format to unpack loads with
    AmdGpu::NumberFormat raw_num_format;
    AmdGpu::CompMapping load_swizzle;
    AmdGpu::CompMapping store_swizzle;
    AmdGpu::NumberConversion num_conversion;
    u32 num_components;
    bool is_out_of_range; ///< Memory reads as zero for every index
};

static bool IsBufferFormatLoad(const IR::Inst& inst) {
    return inst.GetOpcode() == IR::Opcode::LoadBufferFormatF32;
}

static bool IsBufferFormatStore(const IR::Inst& inst) {
    return inst.GetOpcode() == IR::Opcode::StoreBufferFormatF32;
}

static IR::Value LoadBufferFormat(IR::IREmitter& ir, const IR::Value handle, const IR::U32 address,
                                  const IR::BufferInstInfo info, const FormatInfo& format_info) {
    const auto load_u8 = [&] -> IR::U32 {
        return format_info.is_out_of_range
                   ? ir.Imm32(0U)
                   : IR::U32{ir.UConvert(32, ir.LoadBufferU8(handle, address, info))};
    };
    const auto load_u16 = [&] -> IR::U32 {
        return format_info.is_out_of_range
                   ? ir.Imm32(0U)
                   : IR::U32{ir.UConvert(32, ir.LoadBufferU16(handle, address, info))};
    };
    const auto load_u32 = [&] -> IR::U32 {
        return format_info.is_out_of_range ? ir.Imm32(0U)
                                           : IR::U32{ir.LoadBufferU32(1, handle, address, info)};
    };

    IR::Value interpreted;
    switch (format_info.data_format) {
    case AmdGpu::DataFormat::FormatInvalid:
        // The components are zero, but the constants of DST_SEL still apply.
        break;
    case AmdGpu::DataFormat::Format8: {
        const auto unpacked = ir.Unpack4x8(format_info.num_format, load_u8());
        interpreted = ir.CompositeExtract(unpacked, 0);
        break;
    }
    case AmdGpu::DataFormat::Format8_8: {
        const auto unpacked = ir.Unpack4x8(format_info.num_format, load_u16());
        interpreted = ir.CompositeConstruct(ir.CompositeExtract(unpacked, 0),
                                            ir.CompositeExtract(unpacked, 1));
        break;
    }
    case AmdGpu::DataFormat::Format8_8_8_8:
        interpreted = ir.Unpack4x8(format_info.num_format, load_u32());
        break;
    case AmdGpu::DataFormat::Format16: {
        const auto unpacked = ir.Unpack2x16(format_info.num_format, load_u16());
        interpreted = ir.CompositeExtract(unpacked, 0);
        break;
    }
    case AmdGpu::DataFormat::Format16_16:
        interpreted = ir.Unpack2x16(format_info.num_format, load_u32());
        break;
    case AmdGpu::DataFormat::Format10_11_11:
    case AmdGpu::DataFormat::Format11_11_10:
    case AmdGpu::DataFormat::Format10_10_10_2:
    case AmdGpu::DataFormat::Format2_10_10_10:
        interpreted =
            UnpackFormat32(ir, format_info.data_format, format_info.num_format, load_u32());
        break;
    case AmdGpu::DataFormat::Format16_16_16_16: {
        const auto raw = format_info.is_out_of_range
                             ? ir.CompositeConstruct(ir.Imm32(0U), ir.Imm32(0U))
                             : ir.LoadBufferU32(2, handle, address, info);
        interpreted = ir.CompositeConstruct(
            ir.Unpack2x16(format_info.num_format, IR::U32{ir.CompositeExtract(raw, 0)}),
            ir.Unpack2x16(format_info.num_format, IR::U32{ir.CompositeExtract(raw, 1)}));
        break;
    }
    case AmdGpu::DataFormat::Format32:
    case AmdGpu::DataFormat::Format32_32:
    case AmdGpu::DataFormat::Format32_32_32:
    case AmdGpu::DataFormat::Format32_32_32_32:
        if (!format_info.is_out_of_range) {
            interpreted = ir.LoadBufferF32(format_info.num_components, handle, address, info);
        }
        break;
    default:
        UNREACHABLE_MSG("Unsupported buffer data format: {}", format_info.data_format);
    }
    const bool is_half =
        AmdGpu::NumBitsPerElement(format_info.data_format) == 16 * format_info.num_components &&
        format_info.num_format == AmdGpu::NumberFormat::Float;

    // Pad to 4 components and apply additional modifications.
    boost::container::static_vector<IR::Value, 4> components;
    for (u32 i = 0; i < 4; i++) {
        if (i < format_info.num_components && !interpreted.IsEmpty()) {
            auto component =
                IR::F32{format_info.num_components == 1 ? interpreted
                                                        : ir.CompositeExtract(interpreted, i)};
            if (is_half) {
                // NaN loses its sign and payload.
                const auto nan = ir.BitCast<IR::F32>(ir.Imm32(0xffc00000U));
                component = IR::F32{ir.Select(ir.FPIsNan(component), nan, component)};
            }
            components.push_back(
                ApplyReadNumberConversion(ir, component, format_info.num_conversion));
        } else {
            components.push_back(ir.Imm32(0.f));
        }
    }
    const bool is_integer = AmdGpu::IsInteger(format_info.num_format, format_info.num_conversion);
    const auto swizzled =
        ApplySwizzle(ir, ir.CompositeConstruct(components), format_info.load_swizzle, is_integer);
    return swizzled;
}

/// Returns the size of the components in bits, X is in the low bits.
static boost::container::static_vector<u32, 4> ComponentBits(AmdGpu::DataFormat data_format) {
    switch (data_format) {
    case AmdGpu::DataFormat::Format2_10_10_10:
        return {10, 10, 10, 2};
    case AmdGpu::DataFormat::Format10_10_10_2:
        return {2, 10, 10, 10};
    default: {
        const u32 num_components = AmdGpu::NumComponents(data_format);
        return boost::container::static_vector<u32, 4>(
            num_components, AmdGpu::NumBitsPerElement(data_format) / num_components);
    }
    }
}

static void StoreBufferFormat(IR::IREmitter& ir, const IR::Value handle, const IR::U32 address,
                              const IR::Value& value, const IR::BufferInstInfo info,
                              const FormatInfo& format_info) {
    const bool is_integer = AmdGpu::IsInteger(format_info.num_format, format_info.num_conversion);
    const auto swizzled = ApplySwizzle(ir, value, format_info.store_swizzle, is_integer);

    if (format_info.data_format == AmdGpu::DataFormat::Format10_11_11 ||
        format_info.data_format == AmdGpu::DataFormat::Format11_11_10) {
        ASSERT_MSG(format_info.raw_num_format == AmdGpu::NumberFormat::Float,
                   "Unsupported number format {} for a store to {}", format_info.raw_num_format,
                   format_info.data_format);
        const auto packed = PackFloat32(ir, format_info.data_format, swizzled);
        ir.StoreBufferU32(1, handle, address, packed, info);
        return;
    }

    // Pack the components into dwords.
    boost::container::static_vector<IR::Value, 4> dwords;
    u32 bit_offset = 0;
    IR::U32 dword;
    const auto component_bits = ComponentBits(format_info.data_format);
    for (u32 i = 0; i < component_bits.size(); i++) {
        const u32 num_bits = component_bits[i];
        const auto component = EncodeComponent(ir, IR::F32{ir.CompositeExtract(swizzled, i)},
                                               format_info.raw_num_format, num_bits);
        dword = bit_offset == 0 ? component
                                : IR::U32{ir.BitFieldInsert(dword, component, ir.Imm32(bit_offset),
                                                            ir.Imm32(num_bits))};
        bit_offset += num_bits;
        if (bit_offset == 32) {
            dwords.push_back(dword);
            bit_offset = 0;
        }
    }

    switch (AmdGpu::NumBitsPerElement(format_info.data_format)) {
    case 8:
        ir.StoreBufferU8(handle, address, ir.UConvert(8, dword), info);
        break;
    case 16:
        ir.StoreBufferU16(handle, address, ir.UConvert(16, dword), info);
        break;
    default:
        ir.StoreBufferU32(u32(dwords.size()), handle, address,
                          dwords.size() == 1 ? dwords[0] : ir.CompositeConstruct(dwords), info);
        break;
    }
}

static void LowerBufferFormatInst(IR::Block& block, IR::Inst& inst, Info& info) {
    IR::IREmitter ir{block, IR::Block::InstructionList::s_iterator_to(inst)};
    const auto flags = inst.Flags<IR::BufferInstInfo>();
    const auto desc{info.buffers[inst.Arg(0).U32()]};
    const auto buffer{desc.GetSharp(info)};

    const bool is_inst_typed = flags.inst_typed;
    const auto data_format = is_inst_typed ? flags.inst_data_fmt.Value() : buffer.GetDataFmt();
    const auto raw_num_format =
        is_inst_typed ? flags.inst_num_fmt.Value() : AmdGpu::NumberFormat(buffer.num_format);
    const auto format_info = FormatInfo{
        .data_format = data_format,
        .num_format = AmdGpu::RemapBufferNumberFormat(raw_num_format, data_format),
        .raw_num_format = raw_num_format,
        // Typed instructions keep the components in order.
        .load_swizzle = is_inst_typed ? AmdGpu::IdentityMapping : buffer.LoadSwizzle(),
        .store_swizzle =
            is_inst_typed ? AmdGpu::IdentityMapping : buffer.StoreSwizzle(flags.format_x_op),
        .num_conversion = AmdGpu::MapBufferNumberConversion(raw_num_format, data_format),
        .num_components = AmdGpu::NumComponents(data_format),
        .is_out_of_range =
            flags.index_enable && buffer.IsOffsetPastStride(flags.inst_offset.Value()),
    };

    if (data_format == AmdGpu::DataFormat::FormatInvalid && IsBufferFormatStore(inst)) {
        inst.Invalidate();
        return;
    }

    if (IsBufferFormatLoad(inst)) {
        const auto interpreted =
            LoadBufferFormat(ir, inst.Arg(0), IR::U32{inst.Arg(1)}, flags, format_info);
        inst.ReplaceUsesWithAndRemove(interpreted);
    } else if (IsBufferFormatStore(inst)) {
        StoreBufferFormat(ir, inst.Arg(0), IR::U32{inst.Arg(1)}, inst.Arg(2), flags, format_info);
        inst.Invalidate();
    }
}

void LowerBufferFormatToRaw(IR::Program& program) {
    auto& info = program.info;
    for (IR::Block* const block : program.blocks) {
        for (IR::Inst& inst : block->Instructions()) {
            if (IsBufferFormatLoad(inst) || IsBufferFormatStore(inst)) {
                LowerBufferFormatInst(*block, inst, info);
            }
        }
    }
}

} // namespace Shader::Optimization
