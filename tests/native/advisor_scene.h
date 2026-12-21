#pragma once

#include <doctest/doctest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "modules/advisor/logic/static_read.h"

namespace gubbins::test {

/// The static read of an advisor scene's script, and the marks of the one scope it has of that name.
struct Scene {
	advisor::StaticRead read;
	advisor::ScopeSite scope;
	advisor::Marks marks;
};

inline Scene scene(const std::string &name, std::string_view scope) {
	const std::string path = std::string(GUBBINS_PROJECT_DIR) + "/advisor/" + name + "/" + name + ".gd";
	CAPTURE(path);
	std::ifstream file(path, std::ios::binary);
	REQUIRE(file.good());
	const std::string source{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	Scene out;
	out.read = advisor::StaticRead::of(source);
	REQUIRE(out.read.is_complete());
	REQUIRE(out.read.scopes().size() == 1);
	out.scope = out.read.scopes()[0];
	REQUIRE(out.scope.name == scope);
	REQUIRE(out.scope.closed);
	CHECK(out.read.functions()[out.scope.function].per_frame);
	out.marks = out.read.marks(out.scope.lines);
	return out;
}

} // namespace gubbins::test
