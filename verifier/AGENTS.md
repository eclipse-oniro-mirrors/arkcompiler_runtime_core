# ABC structural verification

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

The main `ark_verifier` checks dynamic ABC files. The nested `static_abc_verifier/` is an independent static structural checker. For loaded static methods see the [semantic guide](../static_core/verification/AGENTS.md).

Read the [verification topic](../docs/knowledge/bytecode/verification.md), [implementation guide](../docs/knowledge/bytecode/details/dynamic/verifier.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Trace dynamic CLI and library errors | [main.cpp](main.cpp), [verify.cpp](verify.cpp), [verifier.h](verifier.h) | Match the entry point and failure status. |
| Check indices or checksum | [verifier.cpp](verifier.cpp), [verifier_internal.h](verifier_internal.h) | Preserve validation order and reject invalid references. |
| Check register bounds and IC slots | [verifier_registers.cpp](verifier_registers.cpp), [verifier_ic_slots.cpp](verifier_ic_slots.cpp) | Check frame size, slot ranges and annotations. |
| Trace literals or module records | [verifier_literals.cpp](verifier_literals.cpp), [verifier_modules.cpp](verifier_modules.cpp) | Validate referenced entities and tags. |
| Verify static file structure | [static_abc_verifier/README.md](static_abc_verifier/README.md), [static_abc_verifier/src/verifier.cpp](static_abc_verifier/src/verifier.cpp) | Record build mode and whether version checking is enabled. |
| Investigate static method bodies | [static_abc_verifier/src/verifier_deep.cpp](static_abc_verifier/src/verifier_deep.cpp), [static_abc_verifier/tests/](static_abc_verifier/tests/) | Confirm deep checks were compiled and actually exercised. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/verifier:ark_verifier
```

- For dynamic inputs, use [host tests](tests/BUILD.gn) via `//arkcompiler/runtime_core/verifier/tests:host_unittest`.
  Add a valid case and a rejected case that reaches the changed check.
- For static structure follow the [separate CMake configuration](static_abc_verifier/CMakeLists.txt).
  The default basic build omits deep method checks. Verify relevant test counts in the selected mode.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
