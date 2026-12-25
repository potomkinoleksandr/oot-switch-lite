// The half-lane fold of the translator's optimizer (Optimizer.HalfLane): random 32-bit values built from packed
// halves by masks, shifts, ORs, bitfield moves and copies, evaluated bit for bit. Every half the fold says it
// knows must be, rounded to a half, the half the value holds. `dotnet o2n_xlate.dll selftest`.

using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using Ryujinx.Graphics.Shader.Translation.Optimizations;
using System;
using System.Collections.Generic;
using static Ryujinx.Graphics.Shader.IntermediateRepresentation.OperandHelper;

static class HalfLaneTest
{
    sealed class Ctx
    {
        public readonly Random Rng = new(20261130);
        public readonly Dictionary<Operand, float> Floats = new();
        public readonly Dictionary<Operand, uint> Bits = new();
    }

    static ushort HalfBits(float f) => BitConverter.HalfToUInt16Bits((Half)f);

    // A finite float that rounds to a finite, not NaN half: zeros of both signs, small and large ones
    static float RandomFloat(Ctx c)
    {
        return c.Rng.Next(8) switch
        {
            0 => 0f,
            1 => -0f,
            2 => (float)(c.Rng.NextDouble() * 1e-5),
            3 => (float)((c.Rng.NextDouble() - 0.5) * 60000),
            _ => (float)((c.Rng.NextDouble() - 0.5) * 8),
        };
    }

    static Operand FloatLeaf(Ctx c)
    {
        if (c.Rng.Next(3) == 0)
        {
            return ConstF(RandomFloat(c));
        }

        Operand v = Local();
        c.Floats[v] = RandomFloat(c);

        return v;
    }

    static float FloatOf(Ctx c, Operand f) => f.Type == OperandType.Constant ? f.AsFloat() : c.Floats[f];

    static uint Mask(Ctx c) => c.Rng.Next(4) switch
    {
        0 => 0xffffu,
        1 => 0xffff0000u,
        2 => 0u,
        _ => (uint)c.Rng.Next() ^ ((uint)c.Rng.Next() << 16),
    };

    static Operand Op(Ctx c, Instruction inst, uint bits, params Operand[] srcs)
    {
        Operand d = Local();
        _ = new Operation(inst, d, srcs);
        c.Bits[d] = bits;

        return d;
    }

    static uint BitsOf(Ctx c, Operand v) => v.Type == OperandType.Constant ? (uint)v.Value : c.Bits[v];

    // A value and its bits
    static Operand Value(Ctx c, int depth)
    {
        int kind = depth <= 0 ? c.Rng.Next(2) : c.Rng.Next(11);

        switch (kind)
        {
            case 0:
            {
                Operand a = FloatLeaf(c), b = FloatLeaf(c);

                return Op(c, Instruction.PackHalf2x16, HalfBits(FloatOf(c, a)) | (uint)HalfBits(FloatOf(c, b)) << 16, a, b);
            }
            case 1:
                return c.Rng.Next(2) == 0
                    ? Const((int)((uint)c.Rng.Next() ^ ((uint)c.Rng.Next() << 16)))
                    : Const((int)(HalfBits(RandomFloat(c)) | (uint)HalfBits(RandomFloat(c)) << 16));
            case 2:
            case 3:
            {
                Operand x = Value(c, depth - 1);
                Operand m = Const((int)Mask(c));
                bool swap = c.Rng.Next(2) == 0;

                return Op(c, Instruction.BitwiseAnd, BitsOf(c, x) & (uint)m.Value, swap ? m : x, swap ? x : m);
            }
            case 4:
            case 5:
            {
                Operand x = Value(c, depth - 1), y = Value(c, depth - 1);

                return Op(c, Instruction.BitwiseOr, BitsOf(c, x) | BitsOf(c, y), x, y);
            }
            case 6:
            {
                Operand x = Value(c, depth - 1);
                int s = c.Rng.Next(3) == 0 ? c.Rng.Next(32) : 16;

                return Op(c, Instruction.ShiftLeft, BitsOf(c, x) << s, x, Const(s));
            }
            case 7:
            {
                Operand x = Value(c, depth - 1);
                int s = c.Rng.Next(3) == 0 ? c.Rng.Next(32) : 16;
                bool signed = c.Rng.Next(2) == 0;
                uint r = signed ? (uint)((int)BitsOf(c, x) >> s) : BitsOf(c, x) >> s;

                return Op(c, signed ? Instruction.ShiftRightS32 : Instruction.ShiftRightU32, r, x, Const(s));
            }
            case 8:
            {
                Operand x = Value(c, depth - 1);
                int off = c.Rng.Next(4) == 0 ? c.Rng.Next(17) : c.Rng.Next(2) * 16;
                int n = c.Rng.Next(4) == 0 ? 1 + c.Rng.Next(16) : 16;
                uint r = (BitsOf(c, x) >> off) & (n == 32 ? 0xffffffffu : (1u << n) - 1);

                return Op(c, Instruction.BitfieldExtractU32, r, x, Const(off), Const(n));
            }
            case 9:
            {
                Operand b = Value(c, depth - 1), ins = Value(c, depth - 1);
                int off = c.Rng.Next(4) == 0 ? c.Rng.Next(17) : c.Rng.Next(2) * 16;
                int n = c.Rng.Next(4) == 0 ? 1 + c.Rng.Next(16) : 16;
                uint mask = ((1u << n) - 1) << off;
                uint r = (BitsOf(c, b) & ~mask) | ((BitsOf(c, ins) << off) & mask);

                return Op(c, Instruction.BitfieldInsert, r, b, ins, Const(off), Const(n));
            }
            default:
            {
                Operand x = Value(c, depth - 1);

                return Op(c, Instruction.Copy, BitsOf(c, x), x);
            }
        }
    }

    public static int Run()
    {
        var c = new Ctx();
        int values = 0, known = 0, wrong = 0;

        for (int i = 0; i < 200000; i++)
        {
            Operand v = Value(c, 1 + c.Rng.Next(5));
            values++;

            for (int lane = 0; lane < 2; lane++)
            {
                Operand f = Optimizer.HalfLane(v, lane, 0);

                if (f == null)
                {
                    continue;
                }

                known++;
                ushort want = (ushort)(BitsOf(c, v) >> (16 * lane));
                ushort got = HalfBits(FloatOf(c, f));

                // A NaN constant half may come back with other payload bits: any NaN is that NaN
                bool nan = (want & 0x7c00) == 0x7c00 && (want & 0x3ff) != 0 && (got & 0x7c00) == 0x7c00 && (got & 0x3ff) != 0;

                if (got != want && !nan && wrong++ < 10)
                {
                    Console.Error.WriteLine($"halflane: value {i} lane {lane}: the fold gives half 0x{got:x4}, the value holds 0x{want:x4}");
                }
            }
        }

        Console.WriteLine($"halflane: {values} values, {known} halves known, {wrong} wrong");

        return wrong == 0 && known > values / 4 ? 0 : 1;
    }
}
