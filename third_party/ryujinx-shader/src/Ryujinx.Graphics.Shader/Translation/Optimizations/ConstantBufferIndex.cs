using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using System.Collections.Generic;

using static Ryujinx.Graphics.Shader.IntermediateRepresentation.OperandHelper;

namespace Ryujinx.Graphics.Shader.Translation.Optimizations
{
    // Ounce2NX: constant buffer reads at a run-time address. A guest LDC reads the word at Ra + imm, loaded as
    // data[W >> 2][W & 3] with the word offset W = ((Ra + imm) >> 2) + k (EmitLoadConstant). Where Ra is a value whose low
    // 4 bits are known to be zero (a bone index << 4, an index * 16) plus constants, the component is a constant and the
    // vector index is (base >> 4) plus a constant. The host compiler then reads all of one base's vectors with one register
    // and an immediate offset each, instead of about 5 instructions of address arithmetic per read (a skinning vertex
    // shader has 480 such reads). The byte address the host computes, vector * 16 + component * 4 modulo 2^32, is the
    // guest's (W * 4 modulo 2^32) for every value of the base.
    static class ConstantBufferIndex
    {
        public static bool RunPass(LinkedListNode<INode> node, Operation operation)
        {
            if (operation.Inst != Instruction.Load ||
                operation.StorageKind != StorageKind.ConstantBuffer ||
                operation.SourcesCount != 4)
            {
                return false;
            }

            Operand vec = operation.GetSource(2);
            Operand elem = operation.GetSource(3);

            if (vec.Type == OperandType.Constant ||
                vec.AsgOp is not Operation { Inst: Instruction.ShiftRightU32 } vecShift ||
                !IsConst(vecShift.GetSource(1), 2))
            {
                return false;
            }

            Operand w = vecShift.GetSource(0);

            if (elem.Type != OperandType.Constant &&
                (elem.AsgOp is not Operation { Inst: Instruction.BitwiseAnd } elemAnd ||
                 elemAnd.GetSource(0) != w ||
                 !IsConst(elemAnd.GetSource(1), 3)))
            {
                return false;
            }

            // W = (A >> 2) + k.
            uint k = 0;

            if (w.AsgOp is Operation { Inst: Instruction.Add } wordAdd && wordAdd.GetSource(1).Type == OperandType.Constant)
            {
                k = (uint)wordAdd.GetSource(1).Value;
                w = wordAdd.GetSource(0);
            }

            if (w.AsgOp is not Operation { Inst: Instruction.ShiftRightU32 } addrShift || !IsConst(addrShift.GetSource(1), 2))
            {
                return false;
            }

            // A = B + K, the constants summed.
            Operand b = addrShift.GetSource(0);
            uint byteConst = 0;

            for (int depth = 0; depth < 4 && b.AsgOp is Operation { Inst: Instruction.Add } add; depth++)
            {
                if (add.GetSource(1).Type == OperandType.Constant)
                {
                    byteConst += (uint)add.GetSource(1).Value;
                    b = add.GetSource(0);
                }
                else if (add.GetSource(0).Type == OperandType.Constant)
                {
                    byteConst += (uint)add.GetSource(0).Value;
                    b = add.GetSource(1);
                }
                else
                {
                    break;
                }
            }

            if (b.Type == OperandType.Constant || TrailingZeros(b, 0) < 4)
            {
                return false;
            }

            uint words = (byteConst >> 2) + k;

            Operand baseVec = Local();
            node.List.AddBefore(node, new Operation(Instruction.ShiftRightU32, baseVec, b, Const(4)));

            Operand newVec = baseVec;

            if ((words >> 2) != 0)
            {
                newVec = Local();
                node.List.AddBefore(node, new Operation(Instruction.Add, newVec, baseVec, Const((int)(words >> 2))));
            }

            operation.SetSource(2, newVec);
            operation.SetSource(3, Const((int)(words & 3)));

            return true;
        }

        // How many low bits of x are known to be zero.
        private static int TrailingZeros(Operand x, int depth)
        {
            if (x.Type == OperandType.Constant)
            {
                return x.Value == 0 ? 32 : System.Numerics.BitOperations.TrailingZeroCount(x.Value);
            }

            if (depth >= 8 || x.AsgOp is not Operation op)
            {
                return 0;
            }

            switch (op.Inst)
            {
                case Instruction.Copy:
                    return TrailingZeros(op.GetSource(0), depth + 1);

                case Instruction.ShiftLeft:
                    if (op.GetSource(1).Type == OperandType.Constant)
                    {
                        int shift = op.GetSource(1).Value & 31;

                        return System.Math.Min(32, TrailingZeros(op.GetSource(0), depth + 1) + shift);
                    }

                    return 0;

                case Instruction.Multiply:
                    return System.Math.Min(32, TrailingZeros(op.GetSource(0), depth + 1) + TrailingZeros(op.GetSource(1), depth + 1));

                case Instruction.Add:
                case Instruction.BitwiseOr:
                case Instruction.BitwiseExclusiveOr:
                    return System.Math.Min(TrailingZeros(op.GetSource(0), depth + 1), TrailingZeros(op.GetSource(1), depth + 1));

                case Instruction.BitwiseAnd:
                    return System.Math.Max(TrailingZeros(op.GetSource(0), depth + 1), TrailingZeros(op.GetSource(1), depth + 1));
            }

            return 0;
        }

        private static bool IsConst(Operand operand, int value)
        {
            return operand.Type == OperandType.Constant && operand.Value == value;
        }
    }
}
