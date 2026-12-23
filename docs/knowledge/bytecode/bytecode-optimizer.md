# Bytecode optimization by target

Use the component owning the optimization call. The static optimizer's `isDynamic` parameter can
select an internal graph path without changing its build dependencies.

| Task | Dynamic (`panda::bytecodeopt`) | Static (`ark::bytecodeopt`) |
|---|---|---|
| Locate implementation and tests | [Guide](../../../bytecode_optimizer/AGENTS.md) and [workflow](details/dynamic/bytecode_optimizer.md) | [Guide](../../../static_core/bytecode_optimizer/AGENTS.md) and [workflow](details/static/bytecode_optimizer.md) |
| Follow `RunOptimizations` | [Dynamic passes](../../../bytecode_optimizer/optimize_bytecode.cpp) including conditional branch elimination, hole checks and DynamicCse | [Static passes](../../../static_core/bytecode_optimizer/optimize_bytecode.cpp) including CheckResolver, level-specific lowering and final IC renumbering |
| Trace analysis or plugin input | [AnalysisBytecode](../../../bytecode_optimizer/optimize_bytecode.h) stores per-record module information in [BytecodeAnalysisResults](../../../bytecode_optimizer/bytecode_analysis_results.h). | Check the [runtime adapter](../../../static_core/bytecode_optimizer/runtime_adapter.cpp) and plugin inputs. The dynamic analysis API is separate. |
| Build library | [libarkbytecodeopt](../../../bytecode_optimizer/BUILD.gn) | [libarktsbytecodeopt](../../../static_core/bytecode_optimizer/BUILD.gn) |

## Acceptance

Compare the same program with optimization off and at each affected level. Check skipped methods,
register bounds, accumulator use, branch targets, exception regions and debug positions. Regenerate
visitors after ISA or template changes. Verify behavior with a matching runtime and entry point.

For the dynamic path, [host_unittest](../../../bytecode_optimizer/tests/BUILD.gn) runs `BytecodeOptimizerTestAction`.
For the static path see the [CMake tests](../../../static_core/bytecode_optimizer/CMakeLists.txt).
Apply [shared constraints](../README.md#4-constraints-and-boundaries) and the [validation matrix](validation.md).
Update the workflows when the pass order or build configuration changes.
