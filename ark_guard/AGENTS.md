# ArkGuard static bytecode obfuscation

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

This top-level directory owns the static AbcKit-based tool. Keep the dynamic PandaGuard and external source-obfuscation configurations separate.

Read the [obfuscation topic](../docs/knowledge/bytecode/obfuscation.md), [implementation guide](../docs/knowledge/bytecode/details/static/ark_guard.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Trace the public interface and driver | [include/](include/), [library/ark_guard.cpp](library/ark_guard.cpp) | Keep the AbcKit file and `FileView` alive through rewriting. |
| Parse configuration or keep rules | [library/configuration/configuration_parser.cpp](library/configuration/configuration_parser.cpp), [library/configuration/keep_option_parser.cpp](library/configuration/keep_option_parser.cpp) | Check precedence and invalid rules. |
| Resolve inherited members | [library/obfuscator/member_linker.cpp](library/obfuscator/member_linker.cpp), [library/obfuscator/name_marker.cpp](library/obfuscator/name_marker.cpp) | Keep linked members consistent and preserve exported names. |
| Debug name reuse | [library/name_cache/](library/name_cache/), [library/name_mapping/name_mapping_manager.cpp](library/name_mapping/name_mapping_manager.cpp) | Check incremental mappings and cache compatibility. |
| Change a transformation | [library/obfuscator/obfuscator.cpp](library/obfuscator/obfuscator.cpp), [abckit_wrapper/](abckit_wrapper/) | Respect preprocessing, reference updates and writeback order. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/ark_guard:ark_guard --gn-args abckit_enable=true
```

- Set `abckit_enable=true`. Without it, `ark_guard` is an empty group. Verify the executable is produced.
- Follow the [standalone commands](../docs/knowledge/bytecode/details/static/ark_guard.md#build-and-test)
  for `ark_guard_host_unittest`. Cover [tool tests](tests/) and [wrapper tests](abckit_wrapper/tests/).
- Reopen and execute the static output. Compare kept APIs, inherited members and cache reuse across two builds.

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
