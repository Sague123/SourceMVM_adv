#pragma once

// Tool bridge: an external editor (cs2-mvm-tool) drives SOURCE:MVM through mirv-script.
//
//   mirv.mvmCall(name, argsJson) -> result JSON text, or undefined for an unknown call
//
// One generic FFI (Lib/afx_hook_source2) reaches every call registered here, so a new call needs
// no Rust change. The console reaches the same calls with `mvm_tool list` and
// `mvm_tool call <name> [argsJson]`. Contract: Docs/features/tool-bridge.md.
//
// Threading: calls run on the thread that makes them. mirv-script runs on the main thread, which
// is where every built-in call must run (they read Panorama-facing state and run console
// commands).

#include "../Platform/JsonParser.h"

#include <functional>
#include <string>
#include <vector>

namespace Filmmaker::ToolBridge {

// Bumped when a built-in call changes shape.
constexpr int kApiVersion = 1;

// Gets the parsed arguments (Null when none were passed) and returns a complete JSON text.
// Throwing std::exception turns into {"error":"<what>"}.
using CallHandler = std::function<std::string(const JsonValue& args)>;

struct CallInfo {
	std::string name;
	std::string help;
};

void RegisterCall(const char* name, const char* help, CallHandler handler);

// False if no call has that name. Otherwise resultJson is the handler's JSON or {"error":...}.
bool Call(const std::string& name, const std::string& argsJson, std::string& resultJson);

std::vector<CallInfo> ListCalls();

// Runs one `mirv_filmmaker` command line ("lens dof on") and returns what it printed.
// Messages and warnings printed on this thread while it runs are captured, not shown.
void RunFilmmakerLine(const std::string& line, std::string& output, std::string& warnings);

} // namespace Filmmaker::ToolBridge
