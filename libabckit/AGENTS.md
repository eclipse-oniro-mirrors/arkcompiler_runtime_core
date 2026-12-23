# AbcKit for dynamic and static ABC

> When an agent adds or changes code structure, features, or architectural boundaries in this scope, it MUST update this guide in the same change. Update the affected knowledge topics and routing entries together.

Use the shared C API for file operations and select an adapter from the file mode. For language-specific edits, identify the owning module and its target.

Read the [AbcKit topic](../docs/knowledge/bytecode/abckit.md), [implementation guide](../docs/knowledge/bytecode/details/shared/libabckit.md)
and [shared constraints](../docs/knowledge/README.md#4-constraints-and-boundaries).

## Routes and constraints

| Task or term | Start here | Preserve |
|---|---|---|
| Open, write or close an `AbckitFile` | [include/libabckit/c/abckit.h](include/libabckit/c/abckit.h), [src/abckit_impl.cpp](src/abckit_impl.cpp) | Keep the file alive until dependent handles and graphs are done. |
| Inspect or change metadata | [include/libabckit/c/metadata_core.h](include/libabckit/c/metadata_core.h), [src/metadata_inspect_impl.cpp](src/metadata_inspect_impl.cpp), [src/metadata_modify_impl.cpp](src/metadata_modify_impl.cpp) | Match the API table, version and owning module. |
| Create and submit a graph | [CreateGraphFromFunction](src/metadata_inspect_impl.cpp), [FunctionSetGraph](src/metadata_modify_impl.cpp) | Check the status after each call. Rebuild stale dynamic graphs. |
| Edit blocks and instructions | [include/libabckit/c/ir_core.h](include/libabckit/c/ir_core.h), [src/ir_impl.cpp](src/ir_impl.cpp) | Use handles from the same graph. |
| Select instructions | [include/libabckit/c/isa/](include/libabckit/c/isa/), [src/isa_dynamic_impl.cpp](src/isa_dynamic_impl.cpp), [src/isa_static_impl.cpp](src/isa_static_impl.cpp) | Match the ISA to the function. |
| Trace adapter code | [src/adapter_dynamic/](src/adapter_dynamic/), [src/adapter_static/](src/adapter_static/), [src/wrappers/](src/wrappers/) | Keep runtime headers in their own translation units. |
| Diagnose a failed call | [src/statuses_impl.cpp](src/statuses_impl.cpp), [include/libabckit/c/statuses.h](include/libabckit/c/statuses.h) | Read `getLastError()` immediately on the calling thread. |

## Build and acceptance

From a full OpenHarmony root with a supported product, build the [GN target](BUILD.gn).

```bash
./build.sh --product-name rk3568 --build-target arkcompiler/runtime_core/libabckit:abckit_packages --gn-args abckit_enable=true
```

- Enable `abckit_enable=true`. Otherwise `abckit_packages` can have no dependencies.
  Confirm the CLI and both libraries appear in the build plan.
- Run the [standalone tests](../docs/knowledge/bytecode/details/shared/libabckit.md#run-tests) with
  `abckit_enable_tests=true` as well. For shared changes exercise [both adapters](tests/BUILD.gn).
- Compare unmodified write/reopen with the intended edit on separate outputs. Test invalid contexts
  and check the affected method, status and execution. For graph changes include [thread safety tests](tests/ut/thread_safety/).

Use the [validation matrix](../docs/knowledge/bytecode/validation.md) to report what ran and what remains unverified.
