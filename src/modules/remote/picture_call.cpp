#include "modules/remote/picture_call.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "modules/remote/frame_drawer.h"
#include "modules/remote/window_picture.h"

namespace gubbins::remote {

namespace {

constexpr std::int64_t DEFAULT_SIDE = 1'024;
constexpr std::int64_t LEAST_SIDE = 64;
constexpr std::int64_t MOST_SIDE = 2'048;

class PictureWork : public Work {
public:
	explicit PictureWork(std::int32_t most_side) : most_side_(most_side) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			if (std::string problem = WindowPicture::why_none(); !problem.empty()) {
				refusal_ = Answer::refusal(code::NO_PICTURE, std::move(problem));
				return Progress::DONE;
			}
			drawer_.begin();
			return Progress::NEXT_FRAME;
		}
		if (!has_asked_) {
			has_asked_ = true;
			// A minimised or an unchanged game may draw no frame, and then its last one may be old.
			shown_frame_ = drawer_.draw_if_nobody_did();
			if (!picture_.ask()) {
				refusal_ = Answer::refusal(code::BUSY, "Another picture is under way. Ask again.");
				return Progress::DONE;
			}
			return Progress::NEXT_FRAME;
		}
		if (!picture_.is_over()) {
			drawer_.draw_if_nobody_did();
		}
		return picture_.look() ? Progress::DONE : Progress::NEXT_FRAME;
	}

	Answer answer() override { return refusal_.code.empty() ? answer_of(picture_.file(most_side_), { { "frame", shown_frame_ } }) : std::move(refusal_); }

private:
	const std::int32_t most_side_;
	bool has_begun_ = false;
	bool has_asked_ = false;
	FrameDrawer drawer_;
	/// The frame that the picture shows.
	std::int64_t shown_frame_ = 0;
	WindowPicture picture_{ WindowPicture::Purpose::AGENT };
	Answer refusal_;
};

} // namespace

Answer answer_of(const PictureFile &file, std::vector<std::pair<const char *, Answer::Value>> more) {
	if (!file.problem.empty()) {
		return Answer::refusal(code::NO_PICTURE, file.problem + (file.can_retry ? " Ask again." : ""));
	}
	Answer answer;
	answer.fields = std::move(more);
	answer.fields.insert(answer.fields.end(), { { "type", file.type }, { "width", std::int64_t{ file.size.width } }, { "height", std::int64_t{ file.size.height } },
														{ "view_width", std::int64_t{ file.view.width } }, { "view_height", std::int64_t{ file.view.height } }, { "stopped_us", file.stopped_us } });
	answer.block = file.bytes;
	return answer;
}

Call picture_call() {
	Call call;
	call.name = "picture";
	call.work = [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
		return std::make_unique<PictureWork>(static_cast<std::int32_t>(std::clamp(arguments.number("max_side").value_or(DEFAULT_SIDE), LEAST_SIDE, MOST_SIDE)));
	};
	call.needs = &Rights::picture;
	return call;
}

} // namespace gubbins::remote
