# Static ABC linking and hybrid transformation

Paths below are relative to [static_core/static_linker](../../../../../static_core/static_linker/).
Start with the [component guide](../../../../../static_core/static_linker/AGENTS.md) and the
[linker topic](../../static-linker.md).

## Select the execution path

[link.cpp](../../../../../static_core/static_linker/link.cpp) parses `ark_link [OPTIONS] -- FILES...`.
`CollectAbcFiles` expands each `@file` into one path per line. Branch on `--transform-lib` after expansion.

- **Ordinary linking.** The CLI builds a `Config`, calls `ark::static_linker::Link(conf, output, input)`
  and reports errors. `--output` selects the merged file and `--show-stats` reports timing and item counts.
  Library callers start at [linker.h](../../../../../static_core/static_linker/linker.h).
- **Hybrid AOP.** A nonempty `--transform-lib` selects `TransformLib` and returns before output selection
  and `Link`. It expects exactly two arguments in dynamic, static order. `EMPTY_AOP_ABC_PATH` in
  [aop_util.h](../../../../../static_core/static_linker/aop_util.h) represents an absent side and becomes
  an empty string. [aop_util.cpp](../../../../../static_core/static_linker/aop_util.cpp) checks the platform
  suffix, loads the supplied library and looks up `TransformHybrid`. A nonzero transform result signals
  failure. Verify invocation with the test library's argument record as well as the CLI exit code.
  `TransformLib` delegates to `AopUtil::AopTransform`. The `arklinker` CMake target includes
  `aop_util.cpp`, which checks `FileSuffix` and uses `ark::os::library_loader` to resolve the symbol.
  Only use trusted libraries because this path loads native code.

Edit [options.yaml](../../../../../static_core/static_linker/options.yaml) to change CLI options.
Regenerate `link_options.h` via `panda_gen_options` or the GN `link_options_h` target.
Map each option to its intended branch in `link.cpp`.

## Follow an ordinary link

[linker.cpp](../../../../../static_core/static_linker/linker.cpp) orders the phases and checks
`HasErrors()` between them. Report the first failing phase and its `Result.errors`.

| Phase | Implementation and invariant |
|---|---|
| Read | `Context::Read` in `linker_context_misc.cpp` opens inputs and keeps the readers alive for reference resolution. Check input bytecode versions here. |
| Merge | `Context::Merge` in `linker_context.cpp` collects buckets, declares regular classes, maps foreign classes, fills bodies, resolves foreign members and retries deferred annotations. Preserve `knownItems_` (old to new) and `cameFrom_` (origin). |
| Parse | `ProcessCodeDataRange` calls `ProcessCodeData` for each method. Parallel workers accumulate local patchers. `Devour` combines the changes and `ApplyDeps` resolves dependencies before stripping. |
| TryDelete | `entryNames` and `allFileIsEntry` select roots. `TryDeletePatch` drops obsolete changes and rebuilds ranges before items are deleted. Preserve live literal arrays and string dependencies. |
| ComputeLayout and Patch | Compute indices and offsets before applying references. `Context::Patch` runs `PatchBytecodeOnly` and then `PatchDebug` serially for shared debug state. |
| FinalizeForWrite | Deduplicate, recompute layout and run `PatchBytecodeOnly` again. The first layout can change. |
| ReleasePreWriteState | Save counts, release `codeDatas_`, clear the patcher and destroy the input readers. Never dereference input-owned objects during the final write. |
| Write | `Context::Write` in `linker_context_misc.cpp` emits the prepared container. Preserve the region reuse contract and propagate writer failures. |

## Diagnose or extend a phase

- **Duplicate class.** In [linker_context.cpp](../../../../../static_core/static_linker/linker_context.cpp),
  `AddRegularClasses` calls `Context::GetOrCreateRegularClass`. A second definition outside `conf_.partial`
  produces `Class redefinition`. `--partial-classes` allows merging (default `_GLOBAL`).
  `--remains-partial-classes` separately permits unresolved members for listed classes (default empty).
  Check `BadClassRedefinition`, `FieldOverload` and `UnresolvedInGlobal`.
- **Stripping.** `ReadDependenciesFromConfig` requires `--strip-unused` with `--strip-unused-skiplist`.
  The skiplist accepts source files, classes, methods or a single `@file.txt`. With stripping enabled,
  an omitted list or `*` treats every class as an entry. Exercise a missing entry and a surviving reference.
- **New reference kind.** Extend `CodePatcher::Change` or `NonBytecodeChange` in
  [linker_context.h](../../../../../static_core/static_linker/linker_context.h). Trace `ProcessCodeData`,
  `HandleStringId` and `HandleLiteralArrayId` in
  [linker_code_parser_context.cpp](../../../../../static_core/static_linker/linker_code_parser_context.cpp).
  Check `ApplyDeps`, `TryDeletePatch`, `PatchBytecode`, `PatchBytecodeRanges` and `PatchDebug` as applicable.
  Keep debug updates separate from the second bytecode pass. Test stripping and deduplication together.
- **Input lifetime.** Review `ReleasePreWriteState` and `Write` in
  [linker_context_misc.cpp](../../../../../static_core/static_linker/linker_context_misc.cpp).
  Copy data needed by the writer into the output container before releasing its source.

## Build and exercise the change

[BUILD.gn](../../../../../static_core/static_linker/BUILD.gn) provides `ark_link`, `arklinker`,
`arklinker_static` and the `static_linker` group. [CMakeLists.txt](../../../../../static_core/static_linker/CMakeLists.txt)
builds `arklinker` and `ark_link`. From a configured static CMake tree with `PANDA_WITH_TESTS=ON`,
run `cmake --build <build-dir> --target static_linker_tests_gtests`.
The [suite](../../../../../static_core/static_linker/tests/CMakeLists.txt) uses a custom run target
with a fixture working directory and dependencies. CTest does not register this suite.

- [linker_test.cpp](../../../../../static_core/static_linker/tests/linker_test.cpp) uses `TestSingle`
  and `TestMultiple` with fixtures in `tests/data/single` and `tests/data/multi`. Register new assembly
  and expected output files in the test CMake list. Check input permutations, diagnostics, output execution
  and relinking where applicable. For patching, start with `StripUnusedKeepsLiveBytecodePatchRanges`
  and `FinalizeForWriteDeduplicatesCodeItems`.
- [aop_util_test.cpp](../../../../../static_core/static_linker/tests/aop_util_test.cpp) uses `ark_link`
  and `aop_transform_test_lib` built from [transform_lib.cpp](../../../../../static_core/static_linker/tests/data/aop/transform_lib.cpp).
  The test library records both arguments in `aop_transform_record.txt` and returns 1 when the
  static input path ends in `fail.abc`.
  Check argument order, empty paths, wrong argument count, suffix handling and transform failure.
  Library load and missing-symbol failures need separate coverage.

Record the executed cases and results using the [validation matrix](../../validation.md).
