# PandaGuard dynamic bytecode obfuscation

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

PandaGuard operates on a dynamic assembler program. For TypeScript AST transformations follow the external source workflow in the topic.

Read the [obfuscation topic](../docs/knowledge/bytecode/obfuscation.md), [implementation guide](../docs/knowledge/bytecode/details/dynamic/panda_guard.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Trace the CLI and program API | [guard_driver.cpp](guard_driver.cpp), [guard4program.h](guard4program.h) | Check ABC version handling, conversion and final emission. |
| Parse keep rules and options | [configs/guard_options.cpp](configs/guard_options.cpp), [configs/guard_context.cpp](configs/guard_context.cpp) | Keep reserved names and paths stable. |
| Debug incremental renaming | [configs/guard_name_cache.cpp](configs/guard_name_cache.cpp), [generator/](generator/) | Distinguish cache input from newly allocated names. |
| Update references | [obfuscate/program.cpp](obfuscate/program.cpp), [obfuscate/instruction_info.cpp](obfuscate/instruction_info.cpp), [obfuscate/module_record.cpp](obfuscate/module_record.cpp) | Match renamed definitions, imports and uses. |
| Inspect decorators or properties | [obfuscate/ui_decorator.cpp](obfuscate/ui_decorator.cpp), [obfuscate/property.cpp](obfuscate/property.cpp) | Preserve externally accessed names. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/panda_guard:panda_guard
```

- In full OpenHarmony run [host tests](tests/BUILD.gn) with `//arkcompiler/runtime_core/panda_guard/tests:host_unittest`.
  The [test aggregate](../BUILD.gn) excludes this suite in standalone mode.
  Check for [generated cache paths](tests/script/update_test_config_json.py) in test JSON files before committing.
  Check invalid configuration and version errors.
- Obfuscate and execute a small module twice using the first run's cache. Compare exports, paths,
  property references and any requested log or line removal.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
