# Static bytecode optimization

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Trace `ark::bytecodeopt` and plugin extensions here. The internal `isDynamic` parameter selects graph behavior within this implementation.

Read the [bytecode optimizer topic](../../docs/knowledge/bytecode/bytecode-optimizer.md), [implementation guide](../../docs/knowledge/bytecode/details/static/bytecode_optimizer.md)
and [shared constraints](../../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Check public API and optimization level | [optimize_bytecode.h](optimize_bytecode.h), [optimize_bytecode.cpp](optimize_bytecode.cpp) | Inspect `RunOptimizations` and the order selected by `RunOpts`. |
| Change checks or canonicalization | [check_resolver.cpp](check_resolver.cpp), [canonicalization.cpp](canonicalization.cpp) | Preserve dependencies on lowering, exceptions and type information. |
| Trace plugin codegen | [runtime_adapter.cpp](runtime_adapter.cpp), [codegen.cpp](codegen.cpp), [templates/](templates/) | Check generated visitors and plugin inputs. |
| Investigate frame or IC slot failures | [reg_acc_alloc.cpp](reg_acc_alloc.cpp), [reg_encoder.cpp](reg_encoder.cpp), [renumber_ic_slots.cpp](renumber_ic_slots.cpp) | Check register allocation and final slot renumbering. |
| Change configuration | [options.yaml](options.yaml), [BUILD.gn](BUILD.gn) | Regenerate headers and inspect plugin flags. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/bytecode_optimizer:libarktsbytecodeopt
```

- In a static test build run `cmake --build <build-dir> --target bytecodeopt_unit_tests_gtests`.
  For runtime peepholes also run `bytecodeopt_peepholes_runtime_tests_gtests`. See [registration](CMakeLists.txt).
- Compare level 0 with the affected levels on the same static input. Check branch targets, registers,
  type checks, debug information and execution with the matching plugin.

Use the [validation matrix](../../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
