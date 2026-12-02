# Tool bridge (external editors)

The tool bridge lets an editor that runs outside the game drive SOURCE:MVM. The first such editor
is cs2-mvm-tool: a timeline, sequencer and panels in a separate window over the game, connected to
CS2 through a mirv-script (`mirv_script_load`) that talks to it over a WebSocket.

A script reaches the bridge with one function:

```js
const result = JSON.parse(mirv.mvmCall("state", JSON.stringify({ part: "config" })));
```

`mirv.mvmCall(name, argsJson)` returns the call's JSON text, or `undefined` when no call has that
name. A failed call returns `{"error": "<reason>"}`. `argsJson` may be omitted.

| Piece | File |
| --- | --- |
| Call registry, built-in calls, console output capture, `mvm_tool` | [`ToolBridge.cpp`](../../AfxHookSource2/Filmmaker/ToolBridge/ToolBridge.cpp), [`ToolBridge.h`](../../AfxHookSource2/Filmmaker/ToolBridge/ToolBridge.h) |
| Command-line splitting, call names (engine-free) | [`ToolBridgeMath.h`](../../AfxHookSource2/Filmmaker/ToolBridge/ToolBridgeMath.h), tests in [`tool-bridge-math-tests.cpp`](../../Automation/tests/tool-bridge-math-tests.cpp) (`ToolBridgeMathTests`) |
| `mirv.mvmCall` | [`lib.rs`](../../Lib/afx_hook_source2/src/lib.rs) (`mirv_mvm_call`), FFI `afx_hook_source2_mvm_call` |
| The `mirv_filmmaker` dispatcher as a function | [`FilmmakerCommand.h`](../../AfxHookSource2/Filmmaker/FilmmakerCommand.h) (`FilmmakerCommand_Run`) |

## Calls

| Call | Arguments | Result |
| --- | --- | --- |
| `version` | none | `{"api":1,"fork":"SourceMVM_adv","runtime":"<ToolVersion_Label>","calls":[...]}` |
| `list` | none | `[{"name","help"}, ...]` |
| `cmd` | `{"line":"lens dof on"}` | `{"output":"...","warnings":"..."}`: one `mirv_filmmaker` command line, run at once, with what it printed |
| `state` | `{"part":"config"}` | the CONFIG panel's state JSON (`ConfigHud::BuildStateJson`) |
| | `{"part":"editor"}` | the Camera Editor's state JSON |
| | `{"part":"scenekeys"}` | `SceneKeys_StateJson()` |
| | `{"part":"channels"}` | `SceneKeys_ChannelsJson()`: every keyable scene channel |

`api` changes when a built-in call changes shape. An editor checks it before it relies on a call.

`cmd` splits the line the way the console does: whitespace separates arguments, a double-quoted part
keeps its spaces and may sit inside an argument, and inside quotes `\"` and `\\` are escapes. Outside
quotes a backslash is literal, so Windows paths pass unchanged. An unterminated quote is an error.
While the command runs, `advancedfx::Message` and `advancedfx::Warning` printed **on the calling
thread** go into `output` and `warnings` instead of the console. Other threads print as usual. The
capture wrappers replace the two printer pointers the first time `cmd` runs and stay installed;
outside a capture they forward to the original printers.

## Threading

A call runs on the thread that makes it. mirv-script runs on the main thread, and every built-in
call must run there: `state` reads the same state the Panorama panels read, and `cmd` runs console
commands. A new call that touches render-thread data must hand the work over itself.

## Adding a call

```cpp
#include "ToolBridge/ToolBridge.h"

Filmmaker::ToolBridge::RegisterCall("lens.set", "Set lens values: {\"focus\":300}",
	[](const Filmmaker::JsonValue& args) -> std::string { ... return "{\"ok\":true}"; });
```

Register from the owning module (a static registrar in its `.cpp` works, the registry is safe to use
during static initialisation). Names are 1 to 64 characters of `a-z`, `0-9`, `_` and `.`. Build the
result with `JsonBuilder`. No Rust change is needed.

## Console

```text
mvm_tool list                        every call and its help
mvm_tool call version                a call without arguments
mvm_tool cmd lens state              a mirv_filmmaker line, with its output printed after it
```

The console strips double quotes, so JSON arguments do not survive it. Use `mvm_tool cmd` for
command lines and a script for calls with arguments.

## Verification

- `ToolBridgeMathTests` covers line splitting and call names.
- Not verified in game yet: `mirv.mvmCall` from a loaded script, `cmd` output capture, and `state`
  against a running CONFIG panel.
