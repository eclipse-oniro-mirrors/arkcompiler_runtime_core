# AbcKit across dynamic and static targets

Read the [component guide](../../../libabckit/AGENTS.md) for task routing and the
[implementation guide](details/shared/libabckit.md) for API registration, build flags and tests.

## Trace a failing operation

| Stage | Source | What to establish |
|---|---|---|
| Open | [OpenAbc](../../../libabckit/src/abckit_impl.cpp) | The static adapter is tried first, followed by the dynamic adapter if needed. Record file mode and immediate status. |
| Inspect | [Metadata inspection](../../../libabckit/src/metadata_inspect_impl.cpp) | Identify module target, class, function and overload. Check language extensions before mutation. |
| Modify | [Metadata modification](../../../libabckit/src/metadata_modify_impl.cpp) | Check the public API table, handle ownership and target dispatch. |
| Edit instructions | [Graph API](../../../libabckit/src/ir_impl.cpp) and [ISA headers](../../../libabckit/include/libabckit/c/isa/) | Create a graph for the selected function, use the matching ISA and submit it via `FunctionSetGraph`. |
| Write and close | [WriteAbc and CloseFile](../../../libabckit/src/abckit_impl.cpp) | Follow file `frontend` mode. Capture `getLastError()` before another call changes the status. |

## Adapter boundaries

- [Dynamic adapter](../../../libabckit/src/adapter_dynamic/abckit_dynamic.cpp) uses dynamic
  [abc2program](abc2program.md). Check its [dependencies](../../../libabckit/src/adapter_dynamic/BUILD.gn).
- [Static adapter](../../../libabckit/src/adapter_static/abckit_static.cpp) uses static conversion
  and optimization. Check its [dependencies](../../../libabckit/src/adapter_static/BUILD.gn).
- Preserve the adapter and wrapper separation when implementing shared operations. Keep the file
  alive throughout graph work. If a dynamic graph becomes stale, inspect intervening changes and
  rebuild from the current state before retrying.

## Acceptance

Enable `abckit_enable=true` for [packages](../../../libabckit/BUILD.gn) and add `abckit_enable_tests=true`
for tests. For each affected target, open the original, write it unmodified to a separate path,
then reopen and check it. Repeat with the intended edit. Verify the modified entity and execute
the relevant entry under matching dependencies. Cover null arguments, invalid targets and wrong contexts.
Shared API changes require both targets. Follow the [shared constraints](../README.md#4-constraints-and-boundaries)
and [validation matrix](validation.md). Keep both adapter routes current.
