#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <godot_cpp/variant/packed_byte_array.hpp>

#include "modules/remote/logic/picture.h"

namespace godot {
class ViewportTexture;
} // namespace godot

namespace gubbins::remote {

/// One picture of the game's main window, without a wait of the frame where the renderer can do that. The main thread's,
/// except `file`.
class WindowPicture {
public:
	/// The picture as the graphics card gave it. Its bytes are the engine's own, which every thread may let go of.
	struct Taken {
		godot::PackedByteArray bytes;
		PictureSize size;
		PixelForm form = PixelForm::RGBA8;
		/// It came, or it never will.
		bool is_over = false;
		/// Why it never will.
		std::string problem;
		/// Another try can give one.
		bool can_retry = false;
	};

	/// Who it is for. Each has its own room, so the one never takes the picture of the other.
	enum class Purpose : std::uint8_t {
		AGENT,
		PERSON, ///< Who marked a moment.
	};
	/// The pictures of a purpose that can be under way at once. Each is as large as the window.
	static constexpr std::size_t most_under_way(Purpose purpose) { return purpose == Purpose::AGENT ? 1 : 4; }

	explicit WindowPicture(Purpose purpose) : purpose_(purpose) {}
	~WindowPicture();
	WindowPicture(const WindowPicture &) = delete;
	WindowPicture &operator=(const WindowPicture &) = delete;

	/// Why this game can give no picture at all, or empty.
	static std::string why_none();
	/// Asks for the frame that was drawn last. False while too many of its purpose are under way, and then nothing was asked.
	bool ask();
	/// Once in each frame after `ask`: whether it is over. It comes only as further frames are drawn, so who waits for it has a
	/// `FrameDrawer`.
	bool look();
	bool is_over() const { return taken_.is_over; }
	/// How long the game stood still for it.
	std::int64_t stopped_us() const { return stopped_us_; }
	/// Makes the file, with the reason where there is none. Any thread's, once it is over.
	PictureFile file(std::int32_t most_side) const;

private:
	/// The Compatibility renderer gives a picture only to who waits for it.
	void take_with_a_wait(const godot::ViewportTexture &texture);

	const Purpose purpose_;
	std::int64_t number_ = 0;
	int frames_ = 0;
	std::int64_t stopped_us_ = 0;
	Taken taken_;
};

} // namespace gubbins::remote
