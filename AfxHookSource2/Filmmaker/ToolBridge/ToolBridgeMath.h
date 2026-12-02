#pragma once

// Engine-free helpers of the tool bridge (ToolBridge.h): splitting a console line into
// arguments the way the console does, and checking call names. Tests:
// Automation/tests/tool-bridge-math-tests.cpp.

#include <string>
#include <vector>

namespace Filmmaker::ToolBridge {

// Splits a console line into arguments. Whitespace separates arguments; a double-quoted part
// keeps its spaces ("my demo.dem" is one argument) and may sit inside an argument
// (path="a b" -> path=a b). Inside quotes, \" is a quote and \\ a backslash; elsewhere a
// backslash is literal, so Windows paths pass unchanged. Returns false on an unterminated quote.
inline bool TokenizeCommandLine(const std::string& line, std::vector<std::string>& out, std::string* error = nullptr) {
	out.clear();
	std::string cur;
	bool inArg = false, inQuotes = false;
	for (size_t i = 0; i < line.size(); ++i) {
		const char c = line[i];
		if (inQuotes) {
			if (c == '\\' && i + 1 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\')) {
				cur.push_back(line[++i]);
			} else if (c == '"') {
				inQuotes = false;
			} else {
				cur.push_back(c);
			}
			continue;
		}
		if (c == '"') {
			inQuotes = true;
			inArg = true;
		} else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
			if (inArg) {
				out.push_back(cur);
				cur.clear();
				inArg = false;
			}
		} else {
			cur.push_back(c);
			inArg = true;
		}
	}
	if (inQuotes) {
		if (error) *error = "unterminated quote";
		out.clear();
		return false;
	}
	if (inArg) out.push_back(cur);
	return true;
}

// Call names: 1..64 of [a-z0-9_.].
inline bool ValidCallName(const std::string& name) {
	if (name.empty() || name.size() > 64) return false;
	for (char c : name) {
		const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
		if (!ok) return false;
	}
	return true;
}

} // namespace Filmmaker::ToolBridge
