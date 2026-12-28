// Pins the message form of the remote link. The regressions each catches: a message that arrives in pieces read too
// early, too late or past its end; two messages in one piece of which one is lost; a size in a header that takes memory
// before its bytes come, or passes the limits; a stranger who may send more than a token; another version read as this
// one; a refused connection that goes on; a byte order that differs between machines.
#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "modules/remote/logic/message.h"

using gubbins::remote::append_message;
using gubbins::remote::LOCKED_LIMITS;
using gubbins::remote::MESSAGE_HEADER_BYTES;
using gubbins::remote::MessageReader;
using gubbins::remote::OPEN_LIMITS;
using gubbins::remote::ReadState;
using namespace std::string_view_literals;

namespace {

/// A header with the numbers given, with no bytes after it.
std::string header(unsigned version, std::size_t json, std::size_t block) {
	std::string out;
	for (const std::size_t value : { std::size_t{ version }, json, block }) {
		for (int shift = 0; shift < 32; shift += 8) {
			out.push_back(static_cast<char>((value >> shift) & 0xFF));
		}
	}
	return out;
}

} // namespace

TEST_CASE("a message has the version, both sizes with the low byte first, the JSON and the block") {
	std::string out = "x";
	REQUIRE(append_message(out, R"({"a":1})", "\0\xff"sv));
	CHECK(out == "x" + std::string("\1\0\0\0\7\0\0\0\2\0\0\0"sv) + R"({"a":1})" + std::string("\0\xff"sv));
}

TEST_CASE("two messages cut at every byte come out whole, in order, and never early") {
	std::string sent;
	REQUIRE(append_message(sent, R"({"first":1})", "block\0of bytes"sv));
	const std::size_t first_end = sent.size();
	REQUIRE(append_message(sent, R"({"second":2})"));
	for (std::size_t cut = 0; cut <= sent.size(); ++cut) {
		CAPTURE(cut);
		MessageReader reader(OPEN_LIMITS);
		reader.add(std::string_view(sent).substr(0, cut));
		std::size_t whole = 0;
		const auto take = [&] {
			while (reader.next() == ReadState::READY) {
				CHECK(reader.json() == (whole == 0 ? R"({"first":1})"sv : R"({"second":2})"sv));
				CHECK(reader.block() == (whole == 0 ? "block\0of bytes"sv : ""sv));
				++whole;
			}
		};
		take();
		CHECK(whole == (cut == sent.size() ? 2u : cut >= first_end ? 1u : 0u));
		reader.add(std::string_view(sent).substr(cut));
		take();
		CHECK(whole == 2);
		CHECK(reader.next() == ReadState::NEEDS_MORE);
	}
}

TEST_CASE("a message that comes one byte at a time is ready at its last byte") {
	std::string sent;
	REQUIRE(append_message(sent, "{}", "ab"));
	MessageReader reader(OPEN_LIMITS);
	for (std::size_t i = 0; i < sent.size(); ++i) {
		CHECK(reader.next() == ReadState::NEEDS_MORE);
		reader.add(std::string_view(sent).substr(i, 1));
	}
	REQUIRE(reader.next() == ReadState::READY);
	CHECK(reader.json() == "{}");
	CHECK(reader.block() == "ab");
}

TEST_CASE("a header is judged only when all of it is here") {
	std::string sent;
	REQUIRE(append_message(sent, "{}", std::string(0xFF00, '\xff')));
	MessageReader reader(OPEN_LIMITS);
	reader.add(sent + header(1, 0, 0).substr(0, 8));
	REQUIRE(reader.next() == ReadState::READY);
	// The first message's bytes now lie behind the eight that are left. Read as a size, they would pass these limits.
	reader.set_limits(LOCKED_LIMITS);
	reader.add("");
	CHECK(reader.next() == ReadState::NEEDS_MORE);
	reader.add(header(1, 0, 0).substr(8));
	CHECK(reader.next() == ReadState::READY);
}

TEST_CASE("a part at the limit passes and one byte more is refused from the header alone") {
	MessageReader at_limit(OPEN_LIMITS);
	at_limit.add(header(1, OPEN_LIMITS.json_bytes, OPEN_LIMITS.block_bytes));
	CHECK(at_limit.next() == ReadState::NEEDS_MORE);
	MessageReader json(OPEN_LIMITS);
	json.add(header(1, OPEN_LIMITS.json_bytes + 1, 0));
	CHECK(json.next() == ReadState::TOO_LARGE);
	MessageReader block(OPEN_LIMITS);
	block.add(header(1, 0, OPEN_LIMITS.block_bytes + 1));
	CHECK(block.next() == ReadState::TOO_LARGE);
	MessageReader largest(OPEN_LIMITS);
	largest.add(header(1, 0xFFFFFFFF, 0xFFFFFFFF));
	CHECK(largest.next() == ReadState::TOO_LARGE);
}

TEST_CASE("a writer refuses a part past the limit and leaves its text as it was") {
	std::string out = "kept";
	CHECK_FALSE(append_message(out, std::string(OPEN_LIMITS.json_bytes + 1, ' ')));
	CHECK_FALSE(append_message(out, "{}", std::string(OPEN_LIMITS.block_bytes + 1, ' ')));
	CHECK(out == "kept");
}

TEST_CASE("a connection without its token gets no room for a block, and gets it with the open limits") {
	std::string sent;
	REQUIRE(append_message(sent, "{}", "b"));
	MessageReader locked(LOCKED_LIMITS);
	locked.add(sent);
	CHECK(locked.next() == ReadState::TOO_LARGE);

	std::string both;
	REQUIRE(append_message(both, R"({"token":""})"));
	both += sent;
	MessageReader opened(LOCKED_LIMITS);
	opened.add(both);
	REQUIRE(opened.next() == ReadState::READY);
	opened.set_limits(OPEN_LIMITS);
	REQUIRE(opened.next() == ReadState::READY);
	CHECK(opened.block() == "b");
}

TEST_CASE("another version is refused, and a refused reader stays refused") {
	for (const unsigned version : { 0u, 2u, 0x01000000u }) {
		CAPTURE(version);
		MessageReader reader(OPEN_LIMITS);
		reader.add(header(version, 2, 0) + "{}");
		CHECK(reader.next() == ReadState::WRONG_VERSION);
		std::string good;
		REQUIRE(append_message(good, "{}"));
		reader.add(good);
		CHECK(reader.next() == ReadState::WRONG_VERSION);
		CHECK(reader.json().empty());
	}
}
