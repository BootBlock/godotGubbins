#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "modules/remote/frame_drawer.h"
#include "modules/remote/window_picture.h"

namespace gubbins::remote {

/// The pictures of the moments that the person marks. Workers of the engine make the files. The main thread's.
class MarkPictures {
public:
	/// An event that gets the picture.
	struct Target {
		std::uint32_t watch = 0;
		std::int64_t event = 0;
	};
	struct Done {
		std::vector<Target> targets;
		std::shared_ptr<const PictureFile> file;
	};

	MarkPictures() = default;
	~MarkPictures() { clear(); }
	MarkPictures(const MarkPictures &) = delete;
	MarkPictures &operator=(const MarkPictures &) = delete;

	struct Begun {
		/// Why there is no picture, or empty.
		std::string problem;
		/// How long the game stood still for it.
		std::int64_t stopped_us = 0;
	};

	/// Takes the frame that was drawn last for all of `targets`. Those of one frame share its picture.
	Begun begin(const std::vector<Target> &targets);
	bool is_busy() const { return !shots_.empty(); }
	/// Once in each frame while it is busy: a picture whose file is made, the oldest first.
	std::optional<Done> look();
	/// Lets go of the pictures that are under way.
	void clear();

private:
	struct Shot {
		/// The frame of the game in which it was asked for.
		std::int64_t frame = 0;
		std::vector<Target> targets;
		WindowPicture picture{ WindowPicture::Purpose::PERSON };
		/// The task that makes the file.
		std::optional<std::int64_t> task;
		std::shared_ptr<const PictureFile> file;
	};

	static void make_file(void *shot);

	/// The oldest first. A shot keeps its place in memory, because its task writes to it.
	std::deque<std::unique_ptr<Shot>> shots_;
	/// One for all of them, so a frame that the engine leaves out is drawn once.
	FrameDrawer drawer_;
};

} // namespace gubbins::remote
