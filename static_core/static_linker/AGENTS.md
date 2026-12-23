# Static ABC linker

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Read the [linker topic](../../docs/knowledge/bytecode/static-linker.md) and the
[shared rules](../../docs/knowledge/README.md#4-constraints-and-boundaries).
Use the [phase guide](../../docs/knowledge/bytecode/details/static/static_linker.md) for data ownership,
generated options and fixture registration.

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| `ark_link` arguments, `@file`, stripping options | [link.cpp](link.cpp), [options.yaml](options.yaml) | Input expansion and CLI diagnostics |
| `--transform-lib`, `TransformHybrid` | [aop_util.h](aop_util.h), [aop_util.cpp](aop_util.cpp) | Bypass `Link` and pass dynamic then static paths. `EMPTY_AOP_ABC_PATH` becomes an empty string. |
| Library API and phase order | [linker.h](linker.h), [linker.cpp](linker.cpp) | `Config`, `Result` and early error returns |
| Duplicate classes, unresolved members, entry roots | [linker_context.cpp](linker_context.cpp) | `partial` allows duplicate definitions. `remainsPartial` permits unresolved members. |
| Indexed references, strings, debug data | [CodePatcher](linker_context.h), [patch implementation](linker_code_parser_context.cpp) | Apply dependencies before stripping. Repatch bytecode after the final layout. |
| Input lifetime and write failure | [linker_context_misc.cpp](linker_context_misc.cpp) | `ReleasePreWriteState` clears readers before `Write`. |

## Build and acceptance

For a supported full OpenHarmony product, build from the source root using [BUILD.gn](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/static_linker:ark_link
```

In a static CMake build with tests enabled, run `cmake --build <build-dir> --target static_linker_tests_gtests`.
[Registration](tests/CMakeLists.txt) includes `ark_link` and `aop_transform_test_lib`.

- For linking, run [linker tests](tests/linker_test.cpp) with input permutations, live and stripped
  references, malformed inputs and output execution where applicable.
- For AOP, run [transform tests](tests/aop_util_test.cpp) using the [test library](tests/data/aop/transform_lib.cpp).
  Check argument recording, missing sides, count errors and transform failure.
- Use the [validation matrix](../../docs/knowledge/bytecode/validation.md) to report executed cases, outcomes and missing coverage.
