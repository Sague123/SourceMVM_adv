#include "../../AfxHookSource2/Filmmaker/ToolBridge/ToolBridgeMath.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace Filmmaker::ToolBridge;

namespace {
void Check(bool condition, const char* message) {
	if (!condition) {
		std::cerr << "FAIL: " << message << "\n";
		std::exit(1);
	}
}

std::vector<std::string> Split(const std::string& line) {
	std::vector<std::string> out;
	Check(TokenizeCommandLine(line, out), "line tokenizes");
	return out;
}
} // namespace

int main() {
	// ---- plain arguments: whitespace of any kind separates, runs of it collapse ----
	{
		const auto a = Split("  lens\tdof   on \n");
		Check(a.size() == 3 && a[0] == "lens" && a[1] == "dof" && a[2] == "on", "whitespace separates arguments");
		Check(Split("").empty() && Split("   ").empty(), "an empty line has no arguments");
	}

	// ---- quotes keep spaces, and may sit inside an argument ----
	{
		const auto a = Split("addfolder \"C:\\Demos\\my demos\"");
		Check(a.size() == 2 && a[1] == "C:\\Demos\\my demos", "a quoted path keeps its spaces and backslashes");
		const auto b = Split("render out path=\"a b\" fps=60");
		Check(b.size() == 4 && b[2] == "path=a b" && b[3] == "fps=60", "quotes inside an argument join it");
		const auto c = Split("say \"\"");
		Check(c.size() == 2 && c[1].empty(), "an empty quoted argument is kept");
	}

	// ---- escapes only inside quotes; outside, a backslash is literal ----
	{
		const auto a = Split("note \"say \\\"hi\\\" \\\\ ok\"");
		Check(a.size() == 2 && a[1] == "say \"hi\" \\ ok", "\\\" and \\\\ unescape inside quotes");
		const auto b = Split("path C:\\x\\\"y\"");
		Check(b.size() == 2 && b[1] == "C:\\x\\y", "outside quotes a backslash stays and a quote opens a quoted part");
	}

	// ---- an unterminated quote is an error, not a silent truncation ----
	{
		std::vector<std::string> out{"stale"};
		std::string error;
		Check(!TokenizeCommandLine("lens \"dof on", out, &error), "an unterminated quote fails");
		Check(out.empty() && !error.empty(), "and reports why without partial output");
	}

	// ---- call names ----
	{
		Check(ValidCallName("version") && ValidCallName("state") && ValidCallName("lens.set_2"), "lower-case names pass");
		Check(!ValidCallName("") && !ValidCallName("Version") && !ValidCallName("a b") && !ValidCallName("x/y"),
			"empty, upper-case, spaces and slashes fail");
		Check(!ValidCallName(std::string(65, 'a')) && ValidCallName(std::string(64, 'a')), "at most 64 characters");
	}

	std::cout << "tool-bridge-math-tests: ok\n";
	return 0;
}
