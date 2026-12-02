#define NOMINMAX
#include "ToolBridge.h"
#include "ToolBridgeMath.h"

#include "../FilmmakerCommand.h"
#include "../Community/ToolVersion.h"
#include "../Movie/SceneKeys.h"
#include "../Panorama/CameraEditorHud.h"
#include "../Panorama/ConfigHud.h"
#include "../Platform/JsonBuilder.h"

#include "../../WrpConsole.h"
#include "../../../Shared/AfxConsole.h"

#include <cstdarg>
#include <cstdio>
#include <exception>
#include <map>
#include <mutex>
#include <stdexcept>

namespace Filmmaker::ToolBridge {

namespace {

struct Entry {
	std::string help;
	CallHandler handler;
};

// Function-local statics: usable from any translation unit's static initialisers.
std::map<std::string, Entry>& Registry() {
	static std::map<std::string, Entry> registry;
	return registry;
}

std::mutex& RegistryLock() {
	static std::mutex lock;
	return lock;
}

std::string ErrorJson(const std::string& message) {
	JsonBuilder b;
	b.BeginObject();
	b.StringField("error", message);
	b.EndObject();
	return b.Str();
}

// --- Console output capture ---------------------------------------------------------------
// advancedfx::Message / Warning are function pointers. The capture wrappers stay installed once
// installed: on a thread that is not capturing they forward to the original printer, so other
// threads and later commands print as before.

thread_local std::string* t_message = nullptr;
thread_local std::string* t_warning = nullptr;
advancedfx::Con_Printf_t g_originalMessage = nullptr;
advancedfx::Con_Printf_t g_originalWarning = nullptr;

std::string FormatV(const char* fmt, va_list ap) {
	va_list probe;
	va_copy(probe, ap);
	const int n = std::vsnprintf(nullptr, 0, fmt, probe);
	va_end(probe);
	if (n <= 0) return std::string();
	std::vector<char> buf((size_t)n + 1);
	std::vsnprintf(buf.data(), buf.size(), fmt, ap);
	return std::string(buf.data(), (size_t)n);
}

void CaptureMessage(const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	std::string text = FormatV(fmt, ap);
	va_end(ap);
	if (t_message) t_message->append(text);
	else if (g_originalMessage) g_originalMessage("%s", text.c_str());
}

void CaptureWarning(const char* fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	std::string text = FormatV(fmt, ap);
	va_end(ap);
	if (t_warning) t_warning->append(text);
	else if (g_originalWarning) g_originalWarning("%s", text.c_str());
}

void InstallCapture() {
	if (advancedfx::Message != &CaptureMessage) {
		g_originalMessage = advancedfx::Message;
		advancedfx::Message = &CaptureMessage;
	}
	if (advancedfx::Warning != &CaptureWarning) {
		g_originalWarning = advancedfx::Warning;
		advancedfx::Warning = &CaptureWarning;
	}
}

struct CaptureScope {
	std::string* prevMessage;
	std::string* prevWarning;
	CaptureScope(std::string& message, std::string& warning) : prevMessage(t_message), prevWarning(t_warning) {
		InstallCapture();
		t_message = &message;
		t_warning = &warning;
	}
	~CaptureScope() {
		t_message = prevMessage;
		t_warning = prevWarning;
	}
};

class VectorArgs : public advancedfx::ICommandArgs {
public:
	explicit VectorArgs(const std::vector<std::string>& args) : m_args(args) {}
	int ArgC() override { return (int)m_args.size(); }
	const char* ArgV(int i) override { return (0 <= i && i < (int)m_args.size()) ? m_args[(size_t)i].c_str() : ""; }

private:
	const std::vector<std::string>& m_args;
};

} // namespace

void RegisterCall(const char* name, const char* help, CallHandler handler) {
	std::lock_guard<std::mutex> guard(RegistryLock());
	Registry()[name] = Entry{help ? help : "", std::move(handler)};
}

bool Call(const std::string& name, const std::string& argsJson, std::string& resultJson) {
	CallHandler handler;
	{
		std::lock_guard<std::mutex> guard(RegistryLock());
		auto it = Registry().find(name);
		if (it == Registry().end()) return false;
		handler = it->second.handler;
	}

	JsonValue args;
	if (!argsJson.empty() && !JsonParse(argsJson, args)) {
		resultJson = ErrorJson("malformed args JSON");
		return true;
	}

	try {
		resultJson = handler(args);
	} catch (const std::exception& e) {
		resultJson = ErrorJson(e.what());
	} catch (...) {
		resultJson = ErrorJson("unknown error");
	}
	return true;
}

std::vector<CallInfo> ListCalls() {
	std::lock_guard<std::mutex> guard(RegistryLock());
	std::vector<CallInfo> out;
	for (const auto& kv : Registry()) out.push_back(CallInfo{kv.first, kv.second.help});
	return out;
}

void RunFilmmakerLine(const std::string& line, std::string& output, std::string& warnings) {
	std::vector<std::string> argv;
	std::string error;
	if (!TokenizeCommandLine(line, argv, &error)) throw std::runtime_error("command line: " + error);
	if (argv.empty()) throw std::runtime_error("empty command line");
	argv.insert(argv.begin(), "mirv_filmmaker");
	VectorArgs args(argv);
	CaptureScope capture(output, warnings);
	FilmmakerCommand_Run(&args);
}

// --- Built-in calls -----------------------------------------------------------------------

namespace {

std::string ArgString(const JsonValue& args, const char* key) {
	const JsonValue* v = args.Find(key);
	return v ? v->AsString() : std::string();
}

std::string CallVersion(const JsonValue&) {
	JsonBuilder b;
	b.BeginObject();
	b.IntField("api", kApiVersion);
	b.StringField("fork", "SourceMVM_adv");
	b.StringField("runtime", ToolVersion_Label());
	b.Key("calls");
	b.BeginArray();
	for (const auto& c : ListCalls()) b.ValueString(c.name);
	b.EndArray();
	b.EndObject();
	return b.Str();
}

std::string CallCmd(const JsonValue& args) {
	const std::string line = ArgString(args, "line");
	if (line.empty()) throw std::runtime_error("usage: {\"line\":\"<mirv_filmmaker arguments>\"}");
	std::string output, warnings;
	RunFilmmakerLine(line, output, warnings);
	JsonBuilder b;
	b.BeginObject();
	b.StringField("output", output);
	b.StringField("warnings", warnings);
	b.EndObject();
	return b.Str();
}

// Raw JSON the Panorama panels already read, so the external editor sees the same state.
std::string CallState(const JsonValue& args) {
	const std::string part = ArgString(args, "part");
	if (part == "config") return ConfigHudRef().DebugStateJson();
	if (part == "editor") return CameraEditorHudRef().DebugStateJson();
	if (part == "scenekeys") return SceneKeys_StateJson();
	if (part == "channels") return SceneKeys_ChannelsJson();
	throw std::runtime_error("part must be config, editor, scenekeys or channels");
}

std::string CallList(const JsonValue&) {
	JsonBuilder b;
	b.BeginArray();
	for (const auto& c : ListCalls()) {
		b.BeginObject();
		b.StringField("name", c.name);
		b.StringField("help", c.help);
		b.EndObject();
	}
	b.EndArray();
	return b.Str();
}

struct RegisterBuiltIns {
	RegisterBuiltIns() {
		RegisterCall("version", "Bridge API version, fork, runtime version and call names", &CallVersion);
		RegisterCall("list", "Every call with its help text", &CallList);
		RegisterCall("cmd", "Run a mirv_filmmaker command line: {\"line\":\"lens dof on\"} -> {output,warnings}", &CallCmd);
		RegisterCall("state", "Panel state JSON: {\"part\":\"config|editor|scenekeys|channels\"}", &CallState);
	}
} g_registerBuiltIns;

} // namespace

} // namespace Filmmaker::ToolBridge

// --- FFI for mirv-script (Lib/afx_hook_source2): mirv.mvmCall(name, argsJson) --------------

// nullptr for an unknown call. The text stays valid until the next call on this thread.
extern "C" const char* afx_hook_source2_mvm_call(const char* name, const char* argsJson) {
	thread_local std::string result;
	if (!name || !Filmmaker::ToolBridge::ValidCallName(name)) return nullptr;
	if (!Filmmaker::ToolBridge::Call(name, argsJson ? argsJson : "", result)) return nullptr;
	return result.c_str();
}

// --- Console ------------------------------------------------------------------------------

CON_COMMAND(mvm_tool, "Tool bridge for external editors (mvm_tool list | call <name> [argsJson]).") {
	const int argc = args->ArgC();
	const char* cmd = args->ArgV(0);

	if (argc >= 2 && 0 == _stricmp(args->ArgV(1), "list")) {
		for (const auto& c : Filmmaker::ToolBridge::ListCalls()) advancedfx::Message("%s - %s\n", c.name.c_str(), c.help.c_str());
		return;
	}

	// The console strips double quotes, so JSON arguments do not survive it: `cmd` takes the
	// mirv_filmmaker line as plain arguments instead, and `call` suits calls without arguments.
	if (argc >= 3 && 0 == _stricmp(args->ArgV(1), "cmd")) {
		std::string line;
		for (int i = 2; i < argc; ++i) {
			if (i > 2) line.push_back(' ');
			line.append(args->ArgV(i));
		}
		std::string output, warnings;
		try {
			Filmmaker::ToolBridge::RunFilmmakerLine(line, output, warnings);
		} catch (const std::exception& e) {
			advancedfx::Warning("%s: %s\n", cmd, e.what());
			return;
		}
		advancedfx::Message("%s", output.c_str());
		if (!warnings.empty()) advancedfx::Warning("%s", warnings.c_str());
		return;
	}

	if (argc >= 3 && 0 == _stricmp(args->ArgV(1), "call")) {
		std::string json;
		for (int i = 3; i < argc; ++i) {
			if (i > 3) json.push_back(' ');
			json.append(args->ArgV(i));
		}
		std::string result;
		if (!Filmmaker::ToolBridge::Call(args->ArgV(2), json, result)) {
			advancedfx::Warning("%s: unknown call %s (see %s list)\n", cmd, args->ArgV(2), cmd);
			return;
		}
		advancedfx::Message("%s\n", result.c_str());
		return;
	}

	advancedfx::Message(
		"%s list - every call of the tool bridge\n"
		"%s call <name> - run a call without arguments, e.g. %s call version\n"
		"%s cmd <mirv_filmmaker arguments> - run a line with captured output, e.g. %s cmd health\n"
		"mirv-script: mirv.mvmCall(name, argsJson) -> JSON text\n",
		cmd, cmd, cmd, cmd, cmd);
}
