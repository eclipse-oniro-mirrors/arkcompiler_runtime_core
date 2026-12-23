# Build and validate bytecode tools

Record the working directory, input producer, target, options, commands, exit status, executed cases
and gaps. A build plan checks dependencies. Confirm test execution separately with case counts and
diagnostics. Investigate failures and preserve their results when a prerequisite is missing.

## Choose a build environment

- **Full OpenHarmony.** Run each [component guide](../guides.md) example at the source root containing
  `build.sh`. Select a product supporting that target. For AbcKit and ArkGuard pass
  `--gn-args abckit_enable=true` unless the product already enables it. Without this flag
  [abckit_packages](../../../libabckit/BUILD.gn) and [ark_guard](../../../ark_guard/BUILD.gn)
  can resolve to empty groups. Check for the expected binaries and libraries.
- **Standalone Ark.** Start in the directory containing `ark.py`. Follow the
  [AbcKit](details/shared/libabckit.md#build-and-test-common-commands),
  [ArkGuard](details/static/ark_guard.md#build-and-test) or
  [dynamic optimizer](details/dynamic/bytecode_optimizer.md#build-and-test) workflow.
  Install required LLVM prebuilts for host tests. For a configuration that deliberately excludes
  the LLVM backend, record `is_llvmbackend=false` and the reduced coverage.
- **Static CMake.** Configure [static_core](../../../static_core/README.md) with `PANDA_WITH_TESTS=ON`.
  Run `cmake --build <build-dir> --target <run-target>` using the names below.
  [panda_add_gtest](../../../static_core/cmake/Testing.cmake) creates
  [custom run targets](../../../static_core/cmake/CommonTesting.cmake) with dependencies and a working directory.
- **External source obfuscation.** From `../ets_frontend/arkguard/` inspect the
  [package scripts](https://gitcode.com/openharmony/arkcompiler_ets_frontend/blob/master/arkguard/package.json)
  and [fixtures](https://gitcode.com/openharmony/arkcompiler_ets_frontend/tree/master/arkguard/test)
  for the matching revision. Account for dependency installation before running npm tests.

## Test entry points

The dynamic column names GN labels relative to `//arkcompiler/runtime_core/` unless stated otherwise.
For a generated standalone tree use the corresponding Ninja target without the leading `//`.
Check which targets are reachable in that configuration.

| Change | Dynamic | Static |
|---|---|---|
| AbcKit dispatch or API | [abckit_tests](../../../libabckit/BUILD.gn) with `abckit_enable=true` and `abckit_enable_tests=true` | Same group, select [static cases](../../../libabckit/tests/BUILD.gn) as well |
| ABC conversion | [abc2program/tests:host_unittest](../../../abc2program/tests/BUILD.gn) | [abc2program_tests_gtests](../../../static_core/plugins/ets/tests/abc2program/CMakeLists.txt) in a [native ETS build with es2panda](../../../static_core/plugins/ets/tests/CMakeLists.txt). Exercise affected AbcKit callers too. |
| Disassembly | [disassembler/tests:host_unittest](../../../disassembler/tests/BUILD.gn) | [disasm_tests_gtests](../../../static_core/disassembler/CMakeLists.txt) |
| Bytecode obfuscation | [panda_guard/tests:host_unittest](../../../panda_guard/tests/BUILD.gn) in full OpenHarmony. [The aggregate](../../../BUILD.gn) excludes this suite in standalone mode. | Standalone [ark_guard_host_unittest](../../../BUILD.gn) includes [tool](../../../ark_guard/tests/BUILD.gn) and [wrapper](../../../ark_guard/abckit_wrapper/tests/BUILD.gn) tests. |
| File structure | [verifier/tests:host_unittest](../../../verifier/tests/BUILD.gn) | [Standalone CMake suite](../../../verifier/static_abc_verifier/tests/CMakeLists.txt), see modes below |
| Loaded methods | Outside this scope | [arkverification_tests_gtests](../../../static_core/verification/CMakeLists.txt) on x86 or AMD64 |
| Linking and hybrid AOP | Outside this scope | [static_linker_tests_gtests](../../../static_core/static_linker/tests/CMakeLists.txt) includes the CLI and test transform library |
| Optimization | [bytecode_optimizer/tests:host_unittest](../../../bytecode_optimizer/tests/BUILD.gn) runs `BytecodeOptimizerTestAction` | [bytecodeopt_unit_tests_gtests and bytecodeopt_peepholes_runtime_tests_gtests](../../../static_core/bytecode_optimizer/CMakeLists.txt) |

## Static structural verifier modes

Use a separate build directory for the [standalone checker](../../../verifier/static_abc_verifier/CMakeLists.txt).
From `runtime_core/` with GoogleTest available, the basic suite uses CTest.

```bash
cmake -S verifier/static_abc_verifier -B build/static-abc-basic -DBUILD_JNI=OFF -DBUILD_TESTS=ON -DUSE_ARKFILE=OFF
cmake --build build/static-abc-basic --target static_abc_verifier_tests
ctest --test-dir build/static-abc-basic --output-on-failure --no-tests=error
```

For deep coverage configure another directory with `-DUSE_ARKFILE=ON` and matching generated headers,
ArkFile libraries and test ABCs as described in the [standalone README](../../../verifier/static_abc_verifier/README.md).
Check `DeepVerifierTest` cases for skips. Document the [version and method checks](verification.md) that ran.
Runtime type checking requires a separate loaded-method test.

## Acceptance by change

| Change | Evidence |
|---|---|
| Shared API or ownership | Exercise valid, invalid and stale contexts on affected targets. Compare status, original write/reopen and edited output. |
| Conversion, serializer or generated code | Regenerate from source. Compare records, signatures, literal references, catch tables, labels and debug positions. Execute supported round trips. |
| Obfuscation | Compare keep rules, exports, cache reuse and execution. Account for configured removals. |
| Verification | Exercise a valid case and a rejected case that reaches the changed check. Distinguish skipped and cached results. |
| Linking | Check duplicates, input permutations, entry stripping, relocation, execution and write errors. For AOP confirm library invocation and argument order. |
| Optimization | Compare baseline and optimized behavior per level, including register boundaries, branch targets and exceptions. |

## Documentation checks

Run `git diff --check` and `git diff --cached --check` for local edits. For committed PR changes,
use `git diff --check <target-ref>...HEAD` with a fetched target ref sharing the merge base.

From `runtime_core/` run this Python 3 check after changing routes. It checks the inventory, opening
maintenance declarations, local Markdown paths, component GN labels and selected source references.
Review changed anchors, external links and the meaning of each route separately.

```bash
python3 - <<'PY'
from pathlib import Path
import re

kb = Path("docs/knowledge")
inventory = (kb / "guides.md").read_text(encoding="utf-8")
guides = {Path(p) for p in re.findall(r"\]\(\.\./\.\./([^)]*AGENTS(?:_dyn)?\.md)\)", inventory)}
pages = set(kb.rglob("*.md"))
errors = []
if len(guides) != 15:
    errors.append("Check the 15 scoped entry guides and update the expected count if scope changed.")
for path in sorted(guides | pages):
    text = path.read_text(encoding="utf-8")
    if path in guides and "MUST update this guide" not in text[:800]:
        errors.append(f"{path} missing maintenance declaration")
    for link in re.findall(r"\]\(([^)#\s]+)(?:#[^)]*)?\)", text):
        if "://" not in link and not (path.parent / link).exists():
            errors.append(f"{path} missing {link}")
    for directory, target in re.findall(r"--build-target arkcompiler/runtime_core/([\w/]+):(\w+)", text):
        build = (Path(directory) / "BUILD.gn").read_text(encoding="utf-8")
        if f'("{target}")' not in build:
            errors.append(f"{path} unknown target {directory}:{target}")
for source, symbol in [
    ("static_core/static_linker/linker_context.cpp", "Context::GetOrCreateRegularClass"),
    ("static_core/static_linker/linker_context_misc.cpp", "Context::ReleasePreWriteState"),
    ("static_core/disassembler/disassembler.h", "methodInstanceNameToId_"),
    ("static_core/verification/verification.gni", "verifier_sources"),
    ("static_core/runtime/BUILD.gn", "verifier_sources"),
    ("bytecode_optimizer/tests/BUILD.gn", "BytecodeOptimizerTestAction"),
]:
    if symbol not in Path(source).read_text(encoding="utf-8"):
        errors.append(f"{source} missing {symbol}")
if errors:
    raise SystemExit("\n".join(errors))
print(f"Checked {len(guides)} guides and {len(pages)} knowledge pages")
PY
```

For Linux x64 standalone builds, use a generated Ninja directory with `abckit_enable=true`.
Set `OUT` to its path and put the matching Ninja on `PATH`. Check all three AbcKit outputs, the
ArkGuard executable and the optimizer test action. An empty package fails these checks.

```bash
set -o pipefail
ninja -C "${OUT:?set OUT to the build directory}" -t graph abckit_packages | grep -F 'label="arkcompiler/runtime_core/abckit"' &&
ninja -C "$OUT" -t graph abckit_packages | grep -F 'label="arkcompiler/runtime_core/libabckit.so"' &&
ninja -C "$OUT" -t graph abckit_packages | grep -F '/libabckit_static.a"' &&
ninja -C "$OUT" -t graph ark_guard_packages_linux | grep -F 'label="arkcompiler/runtime_core/ark_guard"' &&
ninja -C "$OUT" -t graph arkcompiler/runtime_core/bytecode_optimizer/tests:host_unittest | grep -F '/BytecodeOptimizerTestAction.stamp"'
```

After a build-system change also check the disabled configuration and execute the affected tests.
Check GN diagnostics for unused arguments and confirm that test logs contain the expected cases.
