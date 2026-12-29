// Pins which loops the program names where something waits for the next frame. The regressions each catches: a caller that
// is missing, so that only its helper is named; a function of the same name in another class that is called certain; a wait
// in a lambda that counts for the loop around it; and a script that is read again although its file is the same.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/project_scripts.h"
#include "pitwall/wait_loops.h"
#include "remote_support.h"

using namespace gubbins::pitwall;
using gubbins::remote::test_folder;
using gubbins::remote::test_name;

namespace {

using Sources = std::map<std::string, std::string>;
using Lines = std::vector<std::string>;

Lines lines_of(const Sources &sources, FrameSignals signals = { true, false }, const std::map<std::string, std::string> &autoloads = {}) {
	std::map<std::string, ScriptFacts> facts;
	ScriptList list;
	for (const auto &[path, source] : sources) {
		list.emplace(path, &facts.emplace(path, script_facts(path, source)).first->second);
	}
	Lines lines;
	for (const WaitLoop &loop : wait_loops(list, autoloads, signals)) {
		lines.push_back(loop.script.substr(6) + ":" + std::to_string(loop.line) + (loop.is_in_while ? " while" : " for") + (loop.calls.empty() ? "" : " " + loop.calls) + (loop.is_name_only ? "?" : ""));
	}
	return lines;
}

const std::string HELPER = "class_name Frames\nstatic func next(tree):\n\tawait tree.process_frame\n";

std::string loop(const std::string &what) {
	return "func run():\n\twhile true:\n\t\t" + what + "\n";
}

} // namespace

TEST_CASE("a loop that waits is found in each way to write it") {
	for (const char *what : { "await get_tree().process_frame", "await self.get_tree().process_frame", "await (Engine.get_main_loop() as SceneTree).process_frame", "await process_frame",
				 "await (get_tree().process_frame)", "if a: await trees[0].process_frame", "var x = await tree.process_frame" }) {
		CHECK_MESSAGE(lines_of({ { "res://a.gd", loop(what) } }) == Lines{ "a.gd:3 while" }, what);
	}
	CHECK(lines_of({ { "res://a.gd", "func run():\n\tfor x in 3:\n\t\tif count:\n\t\t\tawait t.process_frame\n" } }) == Lines{ "a.gd:4 for" });
	CHECK(lines_of({ { "res://a.gd", "func run():\n\tpass\n\twhile a.any(func(b):\n\t\t\treturn b):\n\t\tawait t.process_frame\n" } }) == Lines{ "a.gd:5 while" });
	CHECK(lines_of({ { "res://a.gd", "func run():\n\twhile busy:\n\t\tfor x in 3:\n\t\t\tawait t.process_frame\n" } }) == Lines{ "a.gd:4 while" });
}

TEST_CASE("what is no wait in a loop is not named") {
	for (const char *what : { "# await tree.process_frame", "print(\"await tree.process_frame\")", "await timer.timeout", "await tree.physics_frame", "x.connect(func(): await tree.process_frame)",
				 "var f = func():\n\t\t\tawait tree.process_frame", "await what" }) {
		CHECK_MESSAGE(lines_of({ { "res://a.gd", loop(what) } }).empty(), what);
	}
	CHECK(lines_of({ { "res://a.gd", "func run():\n\twhile busy:\n\t\tpass\n\tawait tree.process_frame\n" } }).empty());
	CHECK(lines_of({ { "res://a.gd", loop("await tree.physics_frame") } }, { false, true }) == Lines{ "a.gd:3 while" });
}

TEST_CASE("a loop that calls a function which waits is named, and certain where the text tells which function it is") {
	const auto with_helper = [](const std::string &script) { return lines_of({ { "res://a.gd", script }, { "res://frames.gd", HELPER } }, { true, false }, { { "Clock", "res://frames.gd" }, { "Other", "res://a.gd" } }); };
	CHECK(with_helper(loop("await Frames.next(tree)")) == Lines{ "a.gd:3 while next" });
	CHECK(with_helper(loop("await Clock.next(tree)")) == Lines{ "a.gd:3 while next" });
	CHECK(with_helper("func run():\n\twhile await Frames.next(tree):\n\t\tpass\n") == Lines{ "a.gd:2 while next" });
	CHECK(with_helper("const F = preload(\"frames.gd\")\n" + loop("await F.next(tree)")) == Lines{ "a.gd:4 while next" });
	CHECK(with_helper("extends Frames\n" + loop("await next(tree)")) == Lines{ "a.gd:4 while next" });
	CHECK(with_helper("extends \"res://frames.gd\"\n" + loop("await super.next(tree)")) == Lines{ "a.gd:4 while next" });
	CHECK(lines_of({ { "res://deep/a.gd", "extends \"../frames.gd\"\n" + loop("await next(tree)") }, { "res://frames.gd", HELPER } }) == Lines{ "deep/a.gd:4 while next" });
	// Nobody knows from the text what `thing` is.
	CHECK(with_helper(loop("await thing.next(tree)")) == Lines{ "a.gd:3 while next?" });
	CHECK(with_helper(loop("await get_node(p).next(tree)")) == Lines{ "a.gd:3 while next?" });
	// These are known, and have no such function that waits.
	CHECK(with_helper(loop("await Other.next(tree)")).empty());
	CHECK(with_helper(loop("await next(tree)")).empty());
	CHECK(with_helper("func run():\n\tfor x in await Frames.next(tree):\n\t\tpass\n").empty());
}

TEST_CASE("a function of an inner class, and one that a script overrides") {
	const std::string inner = "class Inner:\n\tfunc next():\n\t\tawait t.process_frame\n";
	CHECK(lines_of({ { "res://a.gd", inner + loop("await Inner.next()") } }) == Lines{ "a.gd:6 while next" });
	CHECK(lines_of({ { "res://a.gd", inner + loop("await next()") } }).empty());
	CHECK(lines_of({ { "res://base.gd", "class_name Base\nfunc turn():\n\tpass\n" + loop("await turn()") },
					 { "res://child.gd", "extends Base\nfunc turn():\n\tawait t.process_frame\n" } }) == Lines{ "base.gd:6 while turn?" });
	// The nearest function of the name runs, and this one does not wait for a frame.
	const std::string base = "class_name Base\nfunc turn():\n\tawait t.process_frame\n";
	const std::string middle = "class_name Middle\nextends Base\nfunc turn():\n\tpass\n";
	CHECK(lines_of({ { "res://base.gd", base }, { "res://child.gd", "extends Base\nfunc turn():\n\tawait t.timeout\n" + loop("await turn()") } }).empty());
	CHECK(lines_of({ { "res://base.gd", base }, { "res://middle.gd", middle }, { "res://child.gd", "extends Middle\n" + loop("await super.turn()") } }).empty());
	CHECK(lines_of({ { "res://base.gd", base }, { "res://middle.gd", middle }, { "res://other.gd", loop("await Middle.turn()") } }).empty());
	// `super()` calls the function of the same name.
	CHECK(lines_of({ { "res://base.gd", base }, { "res://child.gd", "extends Base\nfunc turn():\n\twhile busy:\n\t\tawait super()\n" } }) == Lines{ "child.gd:4 while turn" });
	// Nobody knows the script behind this path, and every script knows that `Node` is no script.
	const std::string unknown = "const Far = preload(\"uid://abc\")\nextends Far\n" + loop("await turn()");
	CHECK(lines_of({ { "res://base.gd", base }, { "res://child.gd", unknown } }) == Lines{ "child.gd:5 while turn?" });
	CHECK(lines_of({ { "res://base.gd", base }, { "res://child.gd", "extends Node\n" + loop("await turn()") } }).empty());
	// Two that extend each other end.
	CHECK(lines_of({ { "res://a.gd", "class_name A\nextends B\n" + loop("await next()") }, { "res://b.gd", "class_name B\nextends A\n" }, { "res://frames.gd", HELPER } }).empty());
}

TEST_CASE("the autoloads that are scripts are read from the project") {
	const auto found = autoload_scripts("[application]\nA=\"res://no.gd\"\n[autoload]\n\nB=\"*res://b.gd\"\r\nC=\"res://c.gd\"\nD=\"*res://d.tscn\"\n[input]\nE=\"res://e.gd\"\n");
	CHECK(found == std::map<std::string, std::string>{ { "B", "res://b.gd" }, { "C", "res://c.gd" } });
}

TEST_CASE("the scripts of a project are read again only when their file changed") {
	const std::string folder = gubbins::remote::private_subfolder(test_folder(), test_name());
	namespace fs = std::filesystem;
	const auto write = [&folder](const std::string &name, const std::string &text) {
		fs::create_directories(gubbins::remote::path_of(folder + "/" + name).parent_path());
		REQUIRE(gubbins::remote::write_private_file(folder + "/" + name, text));
	};
	const std::string here = loop("await t.process_frame");
	write("a.gd", here);
	write("deep/b.gd", here);
	write(".godot/c.gd", here);
	write("hidden/d.gd", here);
	write("hidden/.gdignore", "");
	ProjectScripts scripts(folder);
	const Interest interest;
	const auto count = [&] { return scripts.loops({ true, false }, interest)->loops.size(); };
	CHECK(count() == 2);
	// The same size and time: the program does not look into the file.
	const fs::path file = gubbins::remote::path_of(folder + "/a.gd");
	const auto time = fs::last_write_time(file);
	std::string other = here;
	other.replace(other.find("process"), 7, "another");
	write("a.gd", other);
	fs::last_write_time(file, time);
	CHECK(count() == 2);
	fs::last_write_time(file, time + std::chrono::seconds(2));
	CHECK(count() == 1);
	fs::remove(gubbins::remote::path_of(folder + "/deep/b.gd"));
	CHECK(count() == 0);
	std::error_code ignored;
	fs::remove_all(gubbins::remote::path_of(folder), ignored);
}
