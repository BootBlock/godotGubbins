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
	auto shot = std::make_unique<Shot>();
	if (!shot->picture.ask()) {
		return "Too many other pictures were under way.";
	}
	shot->targets = std::move(targets);
	shots_.push_back(std::move(shot));
	return {};
}

std::optional<MarkPictures::Done> MarkPictures::look() {
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	for (const std::unique_ptr<Shot> &shot : shots_) {
		if (!shot->task.has_value() && shot->picture.look()) {
			shot->task = pool->add_native_task(&MarkPictures::make_file, shot.get(), false, "godotGubbins picture");
		}
	}
	if (shots_.empty() || !shots_.front()->task.has_value() || !pool->is_task_completed(*shots_.front()->task)) {
		return std::nullopt;
	}
	// The pool forgets a task only once it is waited for.
	pool->wait_for_task_completion(*shots_.front()->task);
	Done done{ std::move(shots_.front()->targets), std::move(shots_.front()->file) };
	shots_.pop_front();
	return done;
}

void MarkPictures::clear() {
	for (const std::unique_ptr<Shot> &shot : shots_) {
		if (shot->task.has_value()) {
			godot::WorkerThreadPool::get_singleton()->wait_for_task_completion(*shot->task);
		}
	}
	shots_.clear();
}

void MarkPictures::make_file(void *shot) {
	auto *made = static_cast<Shot *>(shot);
	made->file = std::make_shared<const PictureFile>(made->picture.file(MOST_SIDE));
}

} // namespace gubbins::remote
