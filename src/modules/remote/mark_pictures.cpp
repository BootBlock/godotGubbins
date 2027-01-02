#include "modules/remote/mark_pictures.h"

#include <algorithm>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/worker_thread_pool.hpp>

namespace gubbins::remote {

namespace {

constexpr std::int32_t MOST_SIDE = 1'024;

std::int64_t current_frame() {
	return static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames());
}

} // namespace

MarkPictures::Begun MarkPictures::begin(const std::vector<Target> &targets) {
	if (std::string problem = WindowPicture::why_none(); !problem.empty()) {
		return { std::move(problem) };
	}
	const std::int64_t frame = current_frame();
	if (!shots_.empty() && shots_.back()->frame == frame) {
		Shot &same = *shots_.back();
		same.targets.insert(same.targets.end(), targets.begin(), targets.end());
		return { {}, same.picture.stopped_us() };
	}
	auto shot = std::make_unique<Shot>();
	// A picture is as large as the window until its file is made, so the room counts those too.
	if (shots_.size() >= WindowPicture::most_under_way(WindowPicture::Purpose::PERSON) || !shot->picture.ask()) {
		return { "Too many other pictures were under way." };
	}
	if (std::ranges::all_of(shots_, [](const auto &one) { return one->picture.is_over(); })) {
		drawer_.begin();
	}
	shot->frame = frame;
	shot->targets = targets;
	shots_.push_back(std::move(shot));
	return { {}, shots_.back()->picture.stopped_us() };
}

std::optional<MarkPictures::Done> MarkPictures::look() {
	if (shots_.empty()) {
		return std::nullopt;
	}
	godot::WorkerThreadPool *pool = godot::WorkerThreadPool::get_singleton();
	// The frame in which a picture was asked for is still to be drawn.
	if (std::ranges::any_of(shots_, [frame = current_frame()](const auto &shot) { return !shot->picture.is_over() && shot->frame != frame; })) {
		drawer_.draw_if_nobody_did();
	}
	for (const std::unique_ptr<Shot> &shot : shots_) {
		if (!shot->task.has_value() && shot->picture.look()) {
			shot->task = pool->add_native_task(&MarkPictures::make_file, shot.get(), false, "godotGubbins picture");
		}
	}
	const auto made = std::ranges::find_if(shots_, [pool](const auto &shot) { return shot->task.has_value() && pool->is_task_completed(*shot->task); });
	if (made == shots_.end()) {
		return std::nullopt;
	}
	// The pool forgets a task only once it is waited for.
	pool->wait_for_task_completion(*(*made)->task);
	Done done{ std::move((*made)->targets), std::move((*made)->file) };
	shots_.erase(made);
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
