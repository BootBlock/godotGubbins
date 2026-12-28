#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "child_program.h"

/// Runs the tests, or with `CHILD_ARGUMENT` first, a small program that some tests start.
int main(int count, char **arguments) {
	if (count > 1 && std::string(arguments[1]) == gubbins::pitwall::CHILD_ARGUMENT) {
		return gubbins::pitwall::run_as_child();
	}
	return doctest::Context(count, arguments).run();
}
