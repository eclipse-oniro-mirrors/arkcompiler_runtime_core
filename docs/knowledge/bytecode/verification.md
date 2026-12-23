# Choose the verifier by the question

| Question | Guide and implementation | Build definition |
|---|---|---|
| Is a dynamic ABC structurally valid? | [Dynamic guide](../../../verifier/AGENTS.md), [Verifier](../../../verifier/verifier.cpp), [check map](details/dynamic/verifier.md) | [ark_verifier and libarkverifier](../../../verifier/BUILD.gn) |
| Which structural checks ran on a static ABC? | [Standalone guide](../../../verifier/static_abc_verifier/README.md), [Verify](../../../verifier/static_abc_verifier/src/verifier.cpp) | [Standalone GN](../../../verifier/static_abc_verifier/BUILD.gn) and [CMake](../../../verifier/static_abc_verifier/CMakeLists.txt) |
| Does a loaded static method satisfy runtime rules? | [Static guide](../../../static_core/verification/AGENTS.md), [public API](../../../static_core/verification/public.h), [Verify](../../../static_core/verification/public.cpp), [method pipeline](details/static/verification.md) | [Source list](../../../static_core/verification/verification.gni) and [runtime inclusion](../../../static_core/runtime/BUILD.gn) |

## Static structural coverage

- **Basic build.** Check the magic, checksum, size, header consistency, indices, region headers and
  foreign section. The default GN and CMake builds skip version checking. GN controls this separately
  with `static_abc_verifier_skip_version_check`.
- **Deep build.** `USE_ARKFILE=ON` in CMake or `static_abc_verifier_use_arkfile=true` in GN adds
  [deep checks](../../../verifier/static_abc_verifier/src/verifier_deep.cpp) with ArkFile dependencies.
  When the basic checks succeed, `VerifyClassesDeep`, `VerifyMethodsAndCode` and `VerifyLiteralArraysDeep`
  run. Check the [conditional test sources](../../../verifier/static_abc_verifier/tests/CMakeLists.txt)
  and report skipped fixtures.

## Static runtime coverage

The runtime imports `verifier_sources` from `verification.gni`. The separate
[CLI definition](../../../static_core/verification/verifier/BUILD.gn) builds `verifier_bin` with output
name `verifier`. Track disabled checks, cached results, language-specific rules and `UNKNOWN` separately.
For resolution, type, exception-edge or control-flow changes, run the matching
[framework tests](../../../static_core/verification/CMakeLists.txt) and check which methods were verified.

## Acceptance

Use a valid input and one invalid input that reaches the changed check. For an instruction change,
ensure the intended method check actually executes. Report the failing stage, mode and diagnostic.
Follow the [shared constraints](../README.md#4-constraints-and-boundaries) and
[validation matrix](validation.md). Update the affected guide and this topic when coverage changes.
