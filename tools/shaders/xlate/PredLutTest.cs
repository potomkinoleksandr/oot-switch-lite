// The Ampere PLOP3 truth tables (InstEmit.APredLut): every one of the 256 tables, built from three predicates and
// evaluated on all 8 inputs, must give the table's bit, in at most 4 operations besides NOTs.
// `dotnet o2n_xlate.dll selftest`.

using Ryujinx.Graphics.Shader.Instructions;
using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using Ryujinx.Graphics.Shader.Translation;
using System;
using System.Collections.Generic;
using static Ryujinx.Graphics.Shader.IntermediateRepresentation.OperandHelper;

static class PredLutTest
{
    static bool Value(Dictionary<Operand, bool> v, Operand o)
    {
        return o.Type == OperandType.Constant ? o.Value != 0 : v[o];
    }

    // The operations besides NOTs that res depends on
    static int Cost(Dictionary<Operand, Operation> def, Operand res, HashSet<Operand> seen)
    {
        if (!def.TryGetValue(res, out Operation op) || !seen.Add(res))
        {
            return 0;
        }

        int n = op.Inst == Instruction.BitwiseNot ? 0 : 1;

        for (int i = 0; i < op.SourcesCount; i++)
        {
            n += Cost(def, op.GetSource(i), seen);
        }

        return n;
    }

    public static int Run()
    {
        int wrong = 0, worst = 0;

        for (int lut = 0; lut < 256; lut++)
        {
            var context = new EmitterContext();
            Operand a = Local(), b = Local(), c = Local();
            Operand res = InstEmit.APredLut(context, a, b, c, lut);
            Operation[] ops = context.GetOperations();
            var def = new Dictionary<Operand, Operation>();

            foreach (Operation op in ops)
            {
                def[op.Dest] = op;
            }

            worst = Math.Max(worst, Cost(def, res, new HashSet<Operand>()));

            for (int m = 0; m < 8; m++)
            {
                var v = new Dictionary<Operand, bool> { [a] = (m & 4) != 0, [b] = (m & 2) != 0, [c] = (m & 1) != 0 };

                foreach (Operation op in ops)
                {
                    bool x = Value(v, op.GetSource(0));
                    v[op.Dest] = op.Inst switch
                    {
                        Instruction.BitwiseNot => !x,
                        Instruction.BitwiseAnd => x & Value(v, op.GetSource(1)),
                        Instruction.BitwiseOr => x | Value(v, op.GetSource(1)),
                        Instruction.BitwiseExclusiveOr => x ^ Value(v, op.GetSource(1)),
                        _ => throw new InvalidOperationException($"predlut: table 0x{lut:x2} uses {op.Inst}"),
                    };
                }

                bool want = ((lut >> m) & 1) != 0;

                if (Value(v, res) != want && wrong++ < 10)
                {
                    Console.Error.WriteLine($"predlut: table 0x{lut:x2} gives {!want} for a b c = {m >> 2} {(m >> 1) & 1} {m & 1}");
                }
            }
        }

        Console.WriteLine($"predlut: 256 tables, {wrong} wrong, at most {worst} operations besides NOTs");

        return wrong == 0 && worst <= 4 ? 0 : 1;
    }
}
