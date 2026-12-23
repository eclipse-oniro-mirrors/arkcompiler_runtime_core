# Dynamic bytecode optimization

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Use `panda::bytecodeopt` for module analysis and dynamic graph optimization. Compare ABC files built with the same frontend and input options.

Read the [bytecode optimizer topic](../docs/knowledge/bytecode/bytecode-optimizer.md), [implementation guide](../docs/knowledge/bytecode/details/dynamic/bytecode_optimizer.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Check entry points and skipped methods | [optimize_bytecode.h](optimize_bytecode.h), [optimize_bytecode.cpp](optimize_bytecode.cpp) | Inspect `AnalysisBytecode`, `SkipFunction` and the selected level. |
| Trace cross-module constants | [bytecode_analysis_results.h](bytecode_analysis_results.h), [module_constant_analyzer.cpp](module_constant_analyzer.cpp) | Respect the concurrency contract on analysis results. |
| Check pass ordering | [optimize_bytecode.cpp](optimize_bytecode.cpp), [hole_check_elimination.cpp](hole_check_elimination.cpp), [dynamic_cse.cpp](dynamic_cse.cpp) | Track control flow, exceptions and the compiler branch-elimination flag. |
| Change instruction encoding | [codegen.cpp](codegen.cpp), [reg_encoder.cpp](reg_encoder.cpp), [templates/](templates/) | Check register limits, generated visitors and branch targets. |
| Change optimizer settings | [options.yaml](options.yaml), [BUILD.gn](BUILD.gn) | Regenerate options. The shared GN configuration already enables the optimizer. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/bytecode_optimizer:libarkbytecodeopt
```

- Use `//arkcompiler/runtime_core/bytecode_optimizer/tests:host_unittest` from [tests/BUILD.gn](tests/BUILD.gn).
  Confirm that `BytecodeOptimizerTestAction` ran.
- Check optimized and unoptimized execution and compare affected method instructions, exception regions,
  register use and debug positions. Include skipped methods and boundary cases.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
