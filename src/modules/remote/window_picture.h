#pragma once

#include <cstdint>
#include <string>

#include <godot_cpp/variant/packed_byte_array.hpp>

#include "modules/remote/frame_drawer.h"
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
	};

	WindowPicture() = default;
	~WindowPicture();
	WindowPicture(const WindowPicture &) = delete;
	WindowPicture &operator=(const WindowPicture &) = delete;

	/// Why this game can give no picture at all, or empty.
	static std::string why_none();
	/// Asks for the frame that was drawn last. False while too many pictures are under way, and then nothing was asked.
	bool ask();
	/// Once in each frame after `ask`: whether it is over.
	bool look();
	/// Makes the file, with the reason where there is none. Any thread's, once it is over.
	PictureFile file(std::int32_t most_side) const;

private:
	/// The Compatibility renderer gives a picture only to who waits for it.
	void take_with_a_wait(const godot::ViewportTexture &texture);

	std::int64_t number_ = 0;
	FrameDrawer drawer_;
	int frames_ = 0;
	std::int64_t stopped_us_ = 0;
	Taken taken_;
};

} // namespace gubbins::remote
