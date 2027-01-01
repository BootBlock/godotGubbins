#include "modules/remote/mark_pictures.h"

#include <utility>

#include <godot_cpp/classes/worker_thread_pool.hpp>

namespace gubbins::remote {

namespace {

constexpr std::int32_t MOST_SIDE = 1'024;

} // namespace

std::string MarkPictures::begin(std::vector<Target> targets) {
	if (std::string problem = WindowPicture::why_none(); !problem.empty()) {
		return problem;
	}
	auto picture = std::make_unique<WindowPicture>();
	if (is_busy() || !picture->ask()) {
		return "Another picture was under way.";
	}
	targets_ = std::move(targets);
	picture_ = std::move(picture);
	return {};
}

std::optional<MarkPictures::Done> MarkPictures::look() {
	if (!is_busy()) {
		return std::nullopt;
	}
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	if (!task_.has_value()) {
		if (picture_->look()) {
			task_ = pool->add_native_task(&MarkPictures::make_file, this, false, "godotGubbins picture");
		}
		return std::nullopt;
	}
	if (!pool->is_task_completed(*task_)) {
		return std::nullopt;
	}
	// This forgets the task, and the file is then this thread's.
	clear();
	return Done{ std::move(targets_), std::move(file_) };
}

void MarkPictures::clear() {
	if (task_.has_value()) {
		godot::WorkerThreadPool::get_singleton()->wait_for_task_completion(*task_);
		task_.reset();
	}
	picture_.reset();
}

void MarkPictures::make_file(void *self) {
	auto *pictures = static_cast<MarkPictures *>(self);
	pictures->file_ = std::make_shared<const PictureFile>(pictures->picture_->file(MOST_SIDE));
}

} // namespace gubbins::remote
