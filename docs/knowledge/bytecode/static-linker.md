# ArkLink and hybrid AOP

Start with the [static linker guide](../../../static_core/static_linker/AGENTS.md).
The [CLI](../../../static_core/static_linker/link.cpp) selects the operation after expanding the input list.

| Task or symptom | Read first | Check |
|---|---|---|
| Merge static ABC files | [Link](../../../static_core/static_linker/linker.cpp) and [Config](../../../static_core/static_linker/linker.h) | Definitions, foreign references, bytecode version and input order |
| Resolve duplicates or strip unused entries | [Context](../../../static_core/static_linker/linker_context.cpp) | `partial`, `remainsPartial`, entry roots and live references |
| Repair indices or debug data | [CodePatcher](../../../static_core/static_linker/linker_code_parser_context.cpp) | Recompute references after layout changes |
| Run hybrid AOP with `--transform-lib` | [TransformLib](../../../static_core/static_linker/link.cpp) and [AopUtil](../../../static_core/static_linker/aop_util.cpp) | Two positions in dynamic, static order. This branch bypasses `Link`. |
| Change options or dependencies | [Options](../../../static_core/static_linker/options.yaml), [GN](../../../static_core/static_linker/BUILD.gn), [CMake](../../../static_core/static_linker/CMakeLists.txt) | Regenerate option headers and build the affected CLI and library |

Ordinary linking follows `Read → Merge → Parse → TryDelete → ComputeLayout → Patch`.
`FinalizeForWrite` deduplicates and repatches bytecode. `ReleasePreWriteState` frees input readers
before `Write`. For AOP, check the actual `TransformHybrid` invocation and return value.

See the [phase guide and tests](details/static/static_linker.md) for both paths.
Apply the [shared boundaries](../README.md#4-constraints-and-boundaries) and
[validation matrix](validation.md). Keep the component guide, routes and affected tests in sync.
