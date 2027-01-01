#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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

	/// Takes the frame that was drawn last for all of `targets`. Gives the reason where there is no picture.
	std::string begin(std::vector<Target> targets);
	bool is_busy() const { return !shots_.empty(); }
	/// Once in each frame while it is busy: the oldest picture, once its file is made.
	std::optional<Done> look();
	/// Lets go of the pictures that are under way.
	void clear();

private:
	struct Shot {
		std::vector<Target> targets;
		WindowPicture picture{ WindowPicture::Purpose::PERSON };
		/// The task that makes the file.
		std::optional<std::int64_t> task;
		std::shared_ptr<const PictureFile> file;
	};

	static void make_file(void *shot);

	/// The oldest first. A shot keeps its place in memory, because its task writes to it.
	std::deque<std::unique_ptr<Shot>> shots_;
};

} // namespace gubbins::remote
