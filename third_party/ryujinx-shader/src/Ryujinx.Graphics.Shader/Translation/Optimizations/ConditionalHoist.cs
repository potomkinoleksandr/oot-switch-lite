using Ryujinx.Graphics.Shader.IntermediateRepresentation;
using System.Collections.Generic;
using System.Linq;

namespace Ryujinx.Graphics.Shader.Translation.Optimizations
{
    // Ounce2NX: a guest instruction under a predicate becomes a block of its own that the predicate branches around. When
    // the register it writes had no value on the other path (the phi after the block merges its result with an undefined
    // value), the GLSL is `x = undef; if (p) { x = value; }`, and uam keeps all of it: a zero, the predicated operation
    // and, for each copy of the phi the translator makes, another zero and a predicated move. An undefined value may be any
    // value, so the block's operations can run unconditionally before the branch and the phi becomes their result: the
    // branch then has nothing left to skip and goes.
    //
    // Only for a block of side-effect-free operations that read no memory but inputs and constant buffers, and no other
    // lane (no derivative, shuffle or vote) or texture, of at most MaxCost Maxwell instructions by the estimate below:
    // uam's FlatteningPass predicates a block of up to 4 of its instructions when the condition compares constants (12
    // otherwise) instead of branching around it, so the hoisted operations cost no more than they did. Operations that
    // uam expands into many (an integer division, a high multiply, 64-bit conversions) never move. Every value the block defines
    // must reach nothing but the block and the phis after it, and each of those phis must take an undefined value (or the
    // same value) from the other path.
    static class ConditionalHoist
    {
        private const int MaxCost = 4;

        public static bool RunPass(BasicBlock head)
        {
            if (head.GetLastOp() is not Operation branch ||
                (branch.Inst != Instruction.BranchIfFalse && branch.Inst != Instruction.BranchIfTrue))
            {
                return false;
            }

            BasicBlock body = head.Next;
            BasicBlock merge = head.Branch;

            if (body == null || merge == null || body == merge || body == head || merge == head ||
                body.HasBranch || body.Next != merge ||
                body.Predecessors.Count != 1 || merge.Predecessors.Count != 2 || !merge.Predecessors.Contains(body))
            {
                return false;
            }

            HashSet<INode> ops = [];
            int cost = 0;

            foreach (INode node in body.Operations)
            {
                if (node is not Operation operation || !IsHoistable(operation) || (cost += Cost(operation)) > MaxCost)
                {
                    return false;
                }

                ops.Add(node);
            }

            List<PhiNode> phis = [];
            List<Operand> values = [];

            foreach (INode node in merge.Operations)
            {
                if (node is not PhiNode phi)
                {
                    continue;
                }

                if (!SplitSources(phi, body, out Operand fromHead, out Operand fromBody) ||
                    (fromHead.Type != OperandType.Undefined && fromHead != fromBody && !UndefinedWhenSkipped(fromHead, branch, 8)))
                {
                    return false;
                }

                phis.Add(phi);
                values.Add(fromBody);
            }

            HashSet<INode> phiSet = [.. phis];

            foreach (INode node in ops)
            {
                for (int index = 0; index < node.DestsCount; index++)
                {
                    Operand dest = node.GetDest(index);

                    if (dest == null)
                    {
                        continue;
                    }

                    if (dest.Type != OperandType.LocalVariable)
                    {
                        return false;
                    }

                    foreach (INode use in dest.UseOps)
                    {
                        if (!ops.Contains(use) && !phiSet.Contains(use))
                        {
                            return false;
                        }
                    }
                }
            }

            // The block's operations go in front of the branch, in their order.
            LinkedListNode<INode> llNode = body.Operations.First;

            while (llNode != null)
            {
                LinkedListNode<INode> next = llNode.Next;

                body.Operations.Remove(llNode);
                head.Operations.AddBefore(head.Operations.Last, llNode);

                llNode = next;
            }

            // Each phi becomes the value from the block.
            for (int index = 0; index < phis.Count; index++)
            {
                PhiNode phi = phis[index];
                Operand dest = phi.Dest;
                Operand value = values[index];

                foreach (INode use in dest.UseOps.ToArray())
                {
                    for (int src = 0; src < use.SourcesCount; src++)
                    {
                        if (use.GetSource(src) == dest)
                        {
                            use.SetSource(src, value);
                        }
                    }
                }

                LinkedListNode<INode> phiNode = merge.Operations.Find(phi);

                Optimizer.RemoveNode(merge, phiNode);
            }

            Optimizer.RemoveNode(head, head.Operations.Last);

            head.Branch = null;

            // The merge block's only predecessor is now the (empty) block, which the head dominates.
            merge.ImmediateDominator = body;

            return true;
        }

        // The phi's value from the path that skips the block and from the block. A phi source names the block where SSA
        // found its definition, not the predecessor it comes from (Ssa.FindDefinition): the block itself when the block
        // defines it or nothing does (undefined), else a block above the branch, the same one both ways (one source).
        private static bool SplitSources(PhiNode phi, BasicBlock body, out Operand fromHead, out Operand fromBody)
        {
            fromHead = null;
            fromBody = null;

            if (phi.SourcesCount == 1)
            {
                fromHead = fromBody = phi.GetSource(0);

                return true;
            }

            if (phi.SourcesCount != 2)
            {
                return false;
            }

            int b = phi.GetBlock(0) == body ? 0 : phi.GetBlock(1) == body ? 1 : -1;

            if (b < 0)
            {
                return false;
            }

            fromBody = phi.GetSource(b);
            fromHead = phi.GetSource(b ^ 1);

            return true;
        }

        // Whether the value is undefined wherever the branch skips its block: a phi after an earlier block that a branch of
        // the same kind on the same condition skips, taking an undefined value (or again such a value) from the skipping
        // path. The condition is one SSA value, so when this branch skips, so did that one on its last pass, and the phi's
        // block dominates this branch (the phi reaches it). A guest's run of instructions under one predicate gives a chain
        // of these, which the pass takes from the last (RunOptimizationPasses walks the blocks backwards for it): taking the
        // first first would make the later phis' values defined.
        private static bool UndefinedWhenSkipped(Operand value, Operation branch, int depth)
        {
            if (depth == 0 || value.Type != OperandType.LocalVariable || value.AsgOp is not PhiNode phi || phi.SourcesCount != 2)
            {
                return false;
            }

            for (int index = 0; index < 2; index++)
            {
                BasicBlock body = phi.GetBlock(index);

                if (body.Predecessors.Count != 1 || body.HasBranch)
                {
                    continue;
                }

                BasicBlock head = body.Predecessors[0];

                if (head.Next != body || head.Branch == null || head.Branch != body.Next || head.Branch.Predecessors.Count != 2 ||
                    head.GetLastOp() is not Operation earlier || earlier.Inst != branch.Inst || earlier.GetSource(0) != branch.GetSource(0))
                {
                    continue;
                }

                Operand fromHead = phi.GetSource(index ^ 1);

                return fromHead.Type == OperandType.Undefined || UndefinedWhenSkipped(fromHead, branch, depth - 1);
            }

            return false;
        }

        private static bool IsHoistable(Operation operation)
        {
            switch (operation.Inst & Instruction.Mask)
            {
                case Instruction.Absolute:
                case Instruction.Add:
                case Instruction.BitCount:
                case Instruction.BitfieldExtractS32:
                case Instruction.BitfieldExtractU32:
                case Instruction.BitfieldInsert:
                case Instruction.BitfieldReverse:
                case Instruction.BitwiseAnd:
                case Instruction.BitwiseExclusiveOr:
                case Instruction.BitwiseNot:
                case Instruction.BitwiseOr:
                case Instruction.Ceiling:
                case Instruction.Clamp:
                case Instruction.ClampU32:
                case Instruction.CompareEqual:
                case Instruction.CompareGreater:
                case Instruction.CompareGreaterOrEqual:
                case Instruction.CompareGreaterOrEqualU32:
                case Instruction.CompareGreaterU32:
                case Instruction.CompareLess:
                case Instruction.CompareLessOrEqual:
                case Instruction.CompareLessOrEqualU32:
                case Instruction.CompareLessU32:
                case Instruction.CompareNotEqual:
                case Instruction.ConditionalSelect:
                case Instruction.ConvertFP32ToS32:
                case Instruction.ConvertFP32ToU32:
                case Instruction.ConvertS32ToFP32:
                case Instruction.ConvertU32ToFP32:
                case Instruction.Copy:
                case Instruction.Cosine:
                case Instruction.ExponentB2:
                case Instruction.FindLSB:
                case Instruction.FindMSBS32:
                case Instruction.FindMSBU32:
                case Instruction.Floor:
                case Instruction.FusedMultiplyAdd:
                case Instruction.IsNan:
                case Instruction.LogarithmB2:
                case Instruction.LogicalAnd:
                case Instruction.LogicalExclusiveOr:
                case Instruction.LogicalNot:
                case Instruction.LogicalOr:
                case Instruction.Maximum:
                case Instruction.MaximumU32:
                case Instruction.Minimum:
                case Instruction.MinimumU32:
                case Instruction.Multiply:
                case Instruction.Negate:
                case Instruction.PackDouble2x32:
                case Instruction.PackHalf2x16:
                case Instruction.ReciprocalSquareRoot:
                case Instruction.Round:
                case Instruction.ShiftLeft:
                case Instruction.ShiftRightS32:
                case Instruction.ShiftRightU32:
                case Instruction.Sine:
                case Instruction.SquareRoot:
                case Instruction.Subtract:
                case Instruction.Truncate:
                case Instruction.UnpackDouble2x32:
                case Instruction.UnpackHalf2x16:
                case Instruction.VectorExtract:
                    return true;
                case Instruction.Divide:
                    return (operation.Inst & Instruction.FP32) != 0;
                case Instruction.Load:
                    return operation.StorageKind is StorageKind.Input or StorageKind.InputPerPatch or StorageKind.ConstantBuffer;
            }

            return false;
        }

        // Maxwell instructions uam makes of the operation, at most (a modifier or an operand counted as one)
        private static int Cost(Operation operation)
        {
            if ((operation.Inst & Instruction.FP64) != 0)
            {
                return MaxCost + 1;
            }

            switch (operation.Inst & Instruction.Mask)
            {
                case Instruction.Copy:
                    return 0;
                case Instruction.Clamp:
                case Instruction.ClampU32:
                case Instruction.Cosine:
                case Instruction.Divide:
                case Instruction.ExponentB2:
                case Instruction.FindLSB:
                case Instruction.FindMSBS32:
                case Instruction.FindMSBU32:
                case Instruction.Sine:
                case Instruction.SquareRoot:
                case Instruction.UnpackHalf2x16:
                    return 2;
                case Instruction.PackHalf2x16:
                    return 3;
                default:
                    return 1;
            }
        }
    }
}
