#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// Why a request was refused, as a word that the other end knows.
namespace code {
inline constexpr const char *NOT_ALLOWED = "not_allowed";
inline constexpr const char *NOT_FOUND = "not_found";
inline constexpr const char *BAD_VALUE = "bad_value";
inline constexpr const char *BUSY = "busy";
inline constexpr const char *NOT_ANSWERING = "not_answering";
inline constexpr const char *TOO_LONG = "too_long";
inline constexpr const char *NO_PICTURE = "no_picture";
inline constexpr const char *VERSION_DIFFERS = "version_differs";
} // namespace code

/// The version of the message form. A reader refuses any other, so the two ends of a link always agree.
inline constexpr std::uint32_t MESSAGE_VERSION = 1;

/// A message starts with three numbers of 32 bits, the low byte first: the version, the size of its JSON and the size of
/// its block. The JSON (UTF-8) follows, then the block of raw bytes (a picture), which may be empty.
inline constexpr std::size_t MESSAGE_HEADER_BYTES = 12;

/// The largest parts that a reader accepts.
struct MessageLimits {
	std::size_t json_bytes;
	std::size_t block_bytes;
};

/// The limits of a connection that gave its token.
inline constexpr MessageLimits OPEN_LIMITS{ std::size_t{ 1 } << 20, std::size_t{ 16 } << 20 };
/// The limits of a connection until it gives its token: room for the token, and no memory for a stranger.
inline constexpr MessageLimits LOCKED_LIMITS{ 1024, 0 };

/// Adds the message of `json` and `block` to the end of `out`. Answers false, with `out` as it was, for a part past
/// `OPEN_LIMITS`.
bool append_message(std::string &out, std::string_view json, std::string_view block = {});

enum class ReadState : std::uint8_t {
	NEEDS_MORE, ///< No whole message is here yet.
	READY, ///< `json()` and `block()` are a whole message.
	WRONG_VERSION, ///< The other end speaks another version. The connection must close.
	TOO_LARGE, ///< A part passes the limits. The connection must close.
};

/// Takes the bytes of a connection as they come, in pieces of any size, and gives its messages one by one. After a
/// refusal it stays refused and keeps no bytes, because the place of the next message is not known.
class MessageReader {
public:
	explicit MessageReader(MessageLimits limits) : limits_(limits) {}

	/// Sets the limits for the messages that `next` has not reached yet.
	void set_limits(MessageLimits limits) { limits_ = limits; }

	/// Adds bytes that came. The views of the last message end here.
	void add(std::string_view bytes);

	/// Goes to the next message. The views of the last message end here.
	ReadState next();

	/// The parts of the message that `next` found, until the next call of `add` or `next`.
	std::string_view json() const { return json_; }
	std::string_view block() const { return block_; }

private:
	ReadState refuse(ReadState why);

	MessageLimits limits_;
	std::string bytes_;
	/// Where the first message that `next` has not given starts in `bytes_`.
	std::size_t start_ = 0;
	std::string_view json_;
	std::string_view block_;
	/// `NEEDS_MORE` until a refusal.
	ReadState refused_ = ReadState::NEEDS_MORE;
};

} // namespace gubbins::remote
