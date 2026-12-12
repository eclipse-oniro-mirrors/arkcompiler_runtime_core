# Build and validation strategy

## 1. Build environments

| Environment | Working directory | Source of truth |
|---|---|---|
| Full OpenHarmony | OpenHarmony source root, not a component directory | Component BUILD.gn and configured product |
| Standalone Ark | Workspace root containing ark.py | Component build documentation |
| Static CMake | Separate configured build directory | [static_core README](../../../static_core/README.md) |
| Source obfuscation | External ets_frontend/arkguard | Its package.json and guide |

The following full-OpenHarmony example identifies a real GN target. The selected product must support it; target existence alone does not prove product buildability:

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/abc2program:abc2prog
```

For standalone Ark, follow the [AbcKit build guide](../../../libabckit/doc/how_to_build_and_test.md) or [static obfuscator README](../../../ark_guard/README.md). Run these examples from the standalone root containing ark.py:

```bash
./ark.py x64.release ark_guard_packages_linux --gn-args="abckit_enable=true"
./ark.py x64.release ark_guard_host_unittest --gn-args="abckit_enable=true"
```

GN labels, CMake targets, and ark.py aliases are separate interfaces. Inspect the selected build definition before translating between them. Source-obfuscator npm tests invoke dependency installation; inspect the package scripts and environment before executing them.

## 2. Change-based verification

| Change | What to test and compare | Passing result |
|---|---|---|
| Knowledge routing | English, links, paths, target ownership | No broken or wrong-target route |
| Shared AbcKit | Same operation on both targets; errors/ownership | Each contract preserved |
| ABC conversion | Entities, references, exceptions, debug data | Expected reconstruction and execution |
| Disassembler | Text baseline and supported round trip | Expected text and behavior |
| Obfuscation | Keep rules, names, cache, execution | Only configured changes |
| Structural verification | Valid and corrupted inputs | Valid accepted; invalid rejected |
| Static semantics | Resolution, types, control flow, modes/cache | Expected status per mode |
| Static linking | Merge, stripping, relocation, execution | Valid references and behavior |
| Optimizer | Before/after per target, level, options | Equivalent required behavior |
| Generated behavior | Regeneration and affected tests | Expected output; no unexplained drift |
| Build switches | Enabled/disabled dependency closure | Correct targets and ownership |

## 3. Test entry points

| Capability | Dynamic | Static |
|---|---|---|
| AbcKit | [Shared tests](../../../libabckit/tests/), dynamic cases | Same tree, static cases |
| abc2program | [Tests](../../../abc2program/tests/) | No local tests directory; cover affected AbcKit scenarios |
| Disassembler | [Tests](../../../disassembler/tests/) | [Tests](../../../static_core/disassembler/tests/) |
| Source obfuscation | External [test](../../../../ets_frontend/arkguard/test/) | No counterpart in scope |
| Bytecode obfuscation | [Tests](../../../panda_guard/tests/) | [Tests](../../../ark_guard/tests/) |
| Verification | [Tests](../../../verifier/tests/) | [Semantic tests](../../../static_core/verification/tests/), [structural tests](../../../verifier/static_abc_verifier/tests/) |
| Linker | No counterpart in scope | [Tests](../../../static_core/static_linker/tests/) |
| Optimizer | [Tests](../../../bytecode_optimizer/tests/) | [Tests](../../../static_core/bytecode_optimizer/tests/) |

A directory is not proof of test registration or execution. Confirm individual cases and targets in BUILD.gn, CMakeLists.txt, or the test runner. Static conversion scenario coverage must be chosen explicitly.

## 4. Evidence and failure handling

Record actual commands, working directories, environment, exit status, and missing checks. Fix failed checks and rerun them; do not relabel failures as skipped. If an environment is missing, list intended commands, expected outcomes, reasons, and alternative source-review or CI evidence. Do not claim runtime validation or runtime work completion without supporting evidence.

## 5. Documentation checks

From runtime_core, run:

```bash
git diff --check
```

Manually verify knowledge-base English, local links, component structure, routes, documented GN labels, and opening R6.1 declarations across the fifteen scoped entry guides. These checks do not establish runtime behavior, product support, or the factual correctness of every preserved implementation detail.
