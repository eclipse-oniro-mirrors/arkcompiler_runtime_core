# Static runtime verification

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

This framework checks loaded methods and classes. For standalone file checks use the [static structure tool](../../verifier/static_abc_verifier/README.md).

Read the [verification topic](../../docs/knowledge/bytecode/verification.md), [implementation guide](../../docs/knowledge/bytecode/details/static/verification.md)
and [shared constraints](../../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Change API, service ownership or status | [public.h](public.h), [public.cpp](public.cpp) | Match `CreateService` with `DestroyService` and retain `OK`, `FAILED` and `UNKNOWN` semantics. |
| Inspect prerequisites or cached results | [public.cpp](public.cpp), [cache/](cache/) | Separate fresh checks, skips and cache hits. |
| Change identifier, control-flow or type checks | [jobs/job.cpp](jobs/job.cpp), [cflow/](cflow/), [absint/](absint/) | Follow `Job::DoChecks` and the selected method options. |
| Change language rules | [plugins.h](plugins.h), [default_plugin.h](default_plugin.h) | Check the active plugin before modifying defaults. |
| Trace framework dependencies | [verification.gni](verification.gni), [../runtime/BUILD.gn](../runtime/BUILD.gn) | Follow `verifier_sources` into the runtime. |
| Build the CLI or change its flags | [verifier/BUILD.gn](verifier/BUILD.gn), [verifier/options.yaml](verifier/options.yaml) | `verifier_bin` produces `verifier`. Regenerate options from YAML. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](verifier/BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/static_core/verification/verifier:verifier_bin
```

- For a supported x86 or AMD64 static test build run `cmake --build <build-dir> --target arkverification_tests_gtests`.
  See the [CMake registrations](CMakeLists.txt) for the framework and RapidCheck tests.
- Exercise valid and rejected methods with the required language plugin and dependencies. Report the mode,
  cache state and observed status. Verify that the changed check ran.

Use the [validation matrix](../../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
