# Source and bytecode obfuscation

Identify the input representation and the tool that wrote the name cache before changing keep rules.

| Input | Entry and implementation | Build and workflow |
|---|---|---|
| Dynamic source | External [ArkObfuscator.ts](https://gitcode.com/openharmony/arkcompiler_ets_frontend/blob/master/arkguard/src/ArkObfuscator.ts) transforms the TypeScript AST | [Source guide](https://gitcode.com/openharmony/arkcompiler_ets_frontend/blob/master/arkguard/AGENTS.md) and [package scripts](https://gitcode.com/openharmony/arkcompiler_ets_frontend/blob/master/arkguard/package.json) |
| Dynamic ABC | [PandaGuard](../../../panda_guard/AGENTS.md) runs [GuardDriver](../../../panda_guard/guard_driver.cpp) through dynamic abc2program, program edits and AsmEmitter | [GN](../../../panda_guard/BUILD.gn) and [implementation](details/dynamic/panda_guard.md) |
| Static ABC | [ArkGuard](../../../ark_guard/AGENTS.md) runs the [obfuscator](../../../ark_guard/library/obfuscator/obfuscator.cpp) through the [AbcKit wrapper](../../../ark_guard/abckit_wrapper/BUILD.gn) | [GN](../../../ark_guard/BUILD.gn) and [implementation](details/static/ark_guard.md) |

Use the matching sibling checkout at `../ets_frontend/arkguard/` for local source work. The external
links point to master for browsing. Check the local revision before using package scripts or fixtures.

## Acceptance

For exported names, verify an importing caller. For member renaming, check inheritance, decorators
and property access. For incremental builds, compare a clean run with a second run using the first
cache from the same tool. Check paths, source maps and configured log removal where applicable.

For static bytecode set `abckit_enable=true` and verify that the executable was produced.
Keep the three tools' caches and tests separate. Apply the [shared constraints](../README.md#4-constraints-and-boundaries)
and [validation matrix](validation.md). Update this routing when a tool changes its inputs or dependencies.
