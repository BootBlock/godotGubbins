#include "modules/remote/picture_call.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rd_texture_format.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include "core/running_tree.h"
#include "modules/remote/logic/picture.h"

namespace gubbins::remote {

namespace {

constexpr std::int64_t DEFAULT_SIDE = 1'024;
constexpr std::int64_t LEAST_SIDE = 64;
constexpr std::int64_t MOST_SIDE = 2'048;
/// The frames in which the picture must come. It comes after the engine's frame queue, two frames by default.
constexpr int MOST_FRAMES = 120;
/// A PNG file past this size becomes a WebP file, which loses a little: a client has a limit for a picture.
constexpr std::int64_t MOST_PNG_BYTES = std::int64_t{ 2 } << 20;
constexpr float WEBP_QUALITY = 0.9F;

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

/// Where the render thread puts the picture. The engine's callbacks take only its own values, so a picture has a number,
/// and one that nobody waits for any more is let go.
class Letterbox {
public:
	/// The number for one more picture, or 0 while another one is under way.
	std::int64_t open() {
		const std::lock_guard lock(mutex_);
		if (is_open_) {
			return 0;
		}
		is_open_ = true;
		taken_ = Taken();
		return ++number_;
	}
	void close() {
		const std::lock_guard lock(mutex_);
		is_open_ = false;
		taken_ = Taken();
	}
	/// Lets `change` change the picture `number`, if somebody still waits for it.
	template <typename Change>
	void put(std::int64_t number, Change change) {
		const std::lock_guard lock(mutex_);
		if (is_open_ && number == number_) {
			change(taken_);
		}
	}
	/// The picture once it is over.
	std::optional<Taken> take() {
		const std::lock_guard lock(mutex_);
		return taken_.is_over ? std::optional(std::move(taken_)) : std::nullopt;
	}

private:
	std::mutex mutex_;
	bool is_open_ = false;
	std::int64_t number_ = 0;
	Taken taken_;
};

/// Never destroyed: a picture may come while the library ends.
Letterbox &letterbox() {
	static auto *box = new Letterbox;
	return *box;
}

/// The render thread's: the bytes of the picture `number`.
void on_bytes(const godot::PackedByteArray &bytes, std::int64_t number) {
	letterbox().put(number, [&bytes](Taken &taken) {
		taken.bytes = bytes;
		taken.is_over = true;
	});
}

/// The render thread's: asks the graphics card for the picture `number` of the viewport's texture.
void ask_for_bytes(const godot::RID &texture, std::int64_t number) {
	const auto fail = [number](std::string problem) {
		letterbox().put(number, [&problem](Taken &taken) {
			taken.problem = std::move(problem);
			taken.is_over = true;
		});
	};
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	godot::RenderingDevice *device = server->get_rendering_device();
	const godot::RID on_card = server->texture_get_rd_texture(texture);
	if (!on_card.is_valid()) {
		fail("The window has no picture yet. Ask again.");
		return;
	}
	const godot::Ref<godot::RDTextureFormat> format = device->texture_get_format(on_card);
	const godot::RenderingDevice::DataFormat pixels = format->get_format();
	const bool is_half = pixels == godot::RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
	if (!is_half && pixels != godot::RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM) {
		fail("The window's picture has the unknown form " + std::to_string(static_cast<int>(pixels)) + ".");
		return;
	}
	letterbox().put(number, [&format, is_half](Taken &taken) {
		taken.form = is_half ? PixelForm::RGBA16F : PixelForm::RGBA8;
		taken.size = { static_cast<std::int32_t>(format->get_width()), static_cast<std::int32_t>(format->get_height()) };
	});
	if (device->texture_get_data_async(on_card, 0, callable_mp_static(&on_bytes).bind(number)) != godot::OK) {
		fail("The graphics card did not give the picture. Ask again.");
	}
}

class PictureWork : public Work {
public:
	explicit PictureWork(std::int32_t most_side) : most_side_(most_side) {}
	~PictureWork() override {
		if (number_ != 0) {
			letterbox().close();
		}
	}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			return begin();
		}
		// A minimised or an unchanged game may draw no frame, and then its last one may be old.
		draw_if_nobody_did();
		if (!has_asked_) {
			has_asked_ = true;
			shown_frame_ = drawn_frame_;
			return ask();
		}
		if (std::optional<Taken> taken = letterbox().take()) {
			taken_ = std::move(*taken);
			return Progress::DONE;
		}
		if (++frames_ > MOST_FRAMES) {
			taken_.problem = "The picture did not come in " + std::to_string(MOST_FRAMES) + " frames. Ask again, and read the logs if it does not come then.";
			return Progress::DONE;
		}
		return Progress::NEXT_FRAME;
	}

	Answer answer() override {
		if (!refusal_.code.empty()) {
			return std::move(refusal_);
		}
		const PictureSize size = fitted(taken_.size, most_side_);
		const std::optional<std::string> shown = taken_.problem.empty()
				? shrunk(taken_.bytes.ptr(), static_cast<std::size_t>(taken_.bytes.size()), taken_.form, taken_.size, size)
				: std::nullopt;
		if (!shown.has_value()) {
			return Answer::refusal(code::NO_PICTURE, taken_.problem.empty() ? "The window has no picture. Ask again." : taken_.problem);
		}
		godot::PackedByteArray pixels;
		pixels.resize(static_cast<std::int64_t>(shown->size()));
		std::copy(shown->begin(), shown->end(), pixels.ptrw());
		const godot::Ref<godot::Image> image = godot::Image::create_from_data(size.width, size.height, false, godot::Image::FORMAT_RGB8, pixels);
		godot::PackedByteArray file = image->save_png_to_buffer();
		const bool is_png = file.size() <= MOST_PNG_BYTES;
		if (!is_png) {
			file = image->save_webp_to_buffer(true, WEBP_QUALITY);
		}
		Answer answer;
		answer.fields = { { "type", std::string(is_png ? "image/png" : "image/webp") }, { "width", std::int64_t{ size.width } },
			{ "height", std::int64_t{ size.height } }, { "view_width", std::int64_t{ taken_.size.width } },
			{ "view_height", std::int64_t{ taken_.size.height } }, { "stopped_us", stopped_us_ }, { "frame", shown_frame_ } };
		answer.block.assign(reinterpret_cast<const char *>(file.ptr()), static_cast<std::size_t>(file.size()));
		return answer;
	}

private:
	Progress begin() {
		const godot::SceneTree *tree = running_tree();
		if (tree == nullptr || godot::DisplayServer::get_singleton()->get_name() == godot::String("headless")) {
			refusal_ = Answer::refusal(code::NO_PICTURE, "This game draws nothing. Start it without `headless`.");
			return Progress::DONE;
		}
		const godot::Engine *engine = godot::Engine::get_singleton();
		last_drawn_ = engine->get_frames_drawn();
		last_frame_ = static_cast<std::int64_t>(engine->get_process_frames());
		return Progress::NEXT_FRAME;
	}

	/// Asks for the picture of the frame that was just drawn.
	Progress ask() {
		const godot::SceneTree *tree = running_tree();
		if (tree == nullptr) {
			refusal_ = Answer::refusal(code::NO_PICTURE, "The game ends. Read its logs.");
			return Progress::DONE;
		}
		const godot::Ref<godot::ViewportTexture> texture = tree->get_root()->get_texture();
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		if (server->get_rendering_device() == nullptr) {
			take_with_a_wait(**texture);
			return Progress::DONE;
		}
		number_ = letterbox().open();
		if (number_ == 0) {
			refusal_ = Answer::refusal(code::BUSY, "Another picture is under way. Ask again.");
			return Progress::DONE;
		}
		server->call_on_render_thread(callable_mp_static(&ask_for_bytes).bind(texture->get_rid(), number_));
		return Progress::NEXT_FRAME;
	}

	/// The Compatibility renderer gives a picture only to who waits for it.
	void take_with_a_wait(const godot::ViewportTexture &texture) {
		const auto began = std::chrono::steady_clock::now();
		const godot::Ref<godot::Image> image = texture.get_image();
		if (image.is_valid() && !image->is_empty()) {
			image->convert(godot::Image::FORMAT_RGBA8);
			taken_.bytes = image->get_data();
			taken_.size = { image->get_width(), image->get_height() };
		}
		stopped_us_ = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count();
	}

	/// The picture also comes only as further frames are drawn. Where the engine left out one of the frames since the last
	/// look, the last drawn one may be any of them, so this draws one too, and its number is always known.
	void draw_if_nobody_did() {
		const godot::Engine *engine = godot::Engine::get_singleton();
		const auto frame = static_cast<std::int64_t>(engine->get_process_frames());
		const std::int64_t drawn = engine->get_frames_drawn() - last_drawn_;
		// The engine draws a frame at its end, and its number goes up after that.
		drawn_frame_ = frame - 1;
		if (drawn <= 0 || drawn < frame - last_frame_) {
			godot::RenderingServer::get_singleton()->force_draw(false);
			drawn_frame_ = frame;
		}
		last_drawn_ = engine->get_frames_drawn();
		last_frame_ = frame;
	}

	const std::int32_t most_side_;
	bool has_begun_ = false;
	bool has_asked_ = false;
	std::int64_t number_ = 0;
	std::int32_t last_drawn_ = 0;
	std::int64_t last_frame_ = 0;
	std::int64_t drawn_frame_ = 0;
	/// The frame that the picture shows.
	std::int64_t shown_frame_ = 0;
	int frames_ = 0;
	std::int64_t stopped_us_ = 0;
	Taken taken_;
	Answer refusal_;
};

} // namespace

Call picture_call() {
	Call call;
	call.name = "picture";
	call.work = [](const JsonObject &arguments, Answer &) -> std::unique_ptr<Work> {
		return std::make_unique<PictureWork>(static_cast<std::int32_t>(std::clamp(arguments.number("max_side").value_or(DEFAULT_SIDE), LEAST_SIDE, MOST_SIDE)));
	};
	call.is_picture = true;
	return call;
}

} // namespace gubbins::remote
