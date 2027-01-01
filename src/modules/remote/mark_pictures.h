#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "modules/remote/window_picture.h"

namespace gubbins::remote {

/// The pictures of the moments that the person marks, one at a time. A worker of the engine makes the file. The main
/// thread's.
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
	bool is_busy() const { return picture_ != nullptr; }
	/// Once in each frame while it is busy: the picture, once its file is made.
	std::optional<Done> look();
	/// Lets go of the picture that is under way.
	void clear();

private:
	static void make_file(void *self);

	std::vector<Target> targets_;
	std::unique_ptr<WindowPicture> picture_;
	/// The task that makes the file.
	std::optional<std::int64_t> task_;
	std::shared_ptr<const PictureFile> file_;
};

} // namespace gubbins::remote
