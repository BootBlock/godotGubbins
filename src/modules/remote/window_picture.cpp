#include "modules/remote/window_picture.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <map>
#include <mutex>
#include <optional>
#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rd_texture_format.hpp>
#include <godot_cpp/classes/rendering_device.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins::remote {

namespace {

/// The frames in which the picture must come. It comes after the engine's frame queue, two frames by default.
constexpr int MOST_FRAMES = 120;
/// A PNG file past this size becomes a WebP file, which loses a little: a client has a limit for a picture.
constexpr std::int64_t MOST_PNG_BYTES = std::int64_t{ 2 } << 20;
constexpr float WEBP_QUALITY = 0.9F;

using Taken = WindowPicture::Taken;

/// Where the render thread puts the pictures. The engine's callbacks take only its own values, so a picture has a number,
/// and one that nobody waits for any more is let go.
class Letterbox {
public:
	/// The number for one more picture, or 0 while too many of its purpose are under way.
	std::int64_t open(WindowPicture::Purpose purpose) {
		const std::lock_guard lock(mutex_);
		if (static_cast<std::size_t>(std::count_if(open_.begin(), open_.end(), [purpose](const auto &one) { return one.second.purpose == purpose; })) >= WindowPicture::most_under_way(purpose)) {
			return 0;
		}
		open_.try_emplace(++number_, Open{ purpose, {} });
		return number_;
	}
	void close(std::int64_t number) {
		const std::lock_guard lock(mutex_);
		open_.erase(number);
	}
	/// Lets `change` change the picture `number`, if somebody still waits for it.
	template <typename Change>
	void put(std::int64_t number, Change change) {
		const std::lock_guard lock(mutex_);
		if (const auto found = open_.find(number); found != open_.end()) {
			change(found->second.taken);
		}
	}
	/// The picture `number` once it is over, which closes it.
	std::optional<Taken> take(std::int64_t number) {
		const std::lock_guard lock(mutex_);
		const auto found = open_.find(number);
		if (found == open_.end() || !found->second.taken.is_over) {
			return std::nullopt;
		}
		std::optional<Taken> taken(std::move(found->second.taken));
		open_.erase(found);
		return taken;
	}

private:
	struct Open {
		WindowPicture::Purpose purpose;
		Taken taken;
	};
	std::mutex mutex_;
	std::int64_t number_ = 0;
	std::map<std::int64_t, Open> open_;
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
	const auto fail = [number](std::string problem, bool can_retry) {
		letterbox().put(number, [&problem, can_retry](Taken &taken) {
			taken.problem = std::move(problem);
			taken.can_retry = can_retry;
			taken.is_over = true;
		});
	};
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	godot::RenderingDevice *device = server->get_rendering_device();
	const godot::RID on_card = server->texture_get_rd_texture(texture);
	if (!on_card.is_valid()) {
		fail("The window had no picture yet.", true);
		return;
	}
	const godot::Ref<godot::RDTextureFormat> format = device->texture_get_format(on_card);
	const godot::RenderingDevice::DataFormat pixels = format->get_format();
	const bool is_half = pixels == godot::RenderingDevice::DATA_FORMAT_R16G16B16A16_SFLOAT;
	if (!is_half && pixels != godot::RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM) {
		fail("The window's picture has the unknown form " + std::to_string(static_cast<int>(pixels)) + ".", false);
		return;
	}
	letterbox().put(number, [&format, is_half](Taken &taken) {
		taken.form = is_half ? PixelForm::RGBA16F : PixelForm::RGBA8;
		taken.size = { static_cast<std::int32_t>(format->get_width()), static_cast<std::int32_t>(format->get_height()) };
	});
	if (device->texture_get_data_async(on_card, 0, callable_mp_static(&on_bytes).bind(number)) != godot::OK) {
		fail("The graphics card did not give the picture.", true);
	}
}

} // namespace

WindowPicture::~WindowPicture() {
	if (number_ != 0) {
		letterbox().close(number_);
	}
}

std::string WindowPicture::why_none() {
	return running_tree() == nullptr || godot::DisplayServer::get_singleton()->get_name() == godot::String("headless") ? "This game draws nothing. Start it without `headless`." : "";
}

bool WindowPicture::ask() {
	const godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		taken_.problem = "The game ends. Read its logs.";
		taken_.is_over = true;
		return true;
	}
	const godot::Ref<godot::ViewportTexture> texture = tree->get_root()->get_texture();
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (server->get_rendering_device() == nullptr) {
		take_with_a_wait(**texture);
		return true;
	}
	number_ = letterbox().open(purpose_);
	if (number_ == 0) {
		return false;
	}
	drawer_.begin();
	server->call_on_render_thread(callable_mp_static(&ask_for_bytes).bind(texture->get_rid(), number_));
	return true;
}

bool WindowPicture::look() {
	if (taken_.is_over) {
		return true;
	}
	// The picture comes only as further frames are drawn.
	drawer_.draw_if_nobody_did();
	if (std::optional<Taken> taken = letterbox().take(number_)) {
		taken_ = std::move(*taken);
	} else if (++frames_ > MOST_FRAMES) {
		taken_.problem = "The picture did not come in " + std::to_string(MOST_FRAMES) + " frames. The logs may say why.";
		taken_.can_retry = true;
		taken_.is_over = true;
	}
	return taken_.is_over;
}

void WindowPicture::take_with_a_wait(const godot::ViewportTexture &texture) {
	const auto began = std::chrono::steady_clock::now();
	const godot::Ref<godot::Image> image = texture.get_image();
	if (image.is_valid() && !image->is_empty()) {
		image->convert(godot::Image::FORMAT_RGBA8);
		taken_.bytes = image->get_data();
		taken_.size = { image->get_width(), image->get_height() };
	}
	taken_.is_over = true;
	stopped_us_ = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count();
}

PictureFile WindowPicture::file(std::int32_t most_side) const {
	PictureFile made;
	made.view = taken_.size;
	made.stopped_us = stopped_us_;
	made.size = fitted(taken_.size, most_side);
	const std::optional<std::string> shown = taken_.problem.empty()
			? shrunk(taken_.bytes.ptr(), static_cast<std::size_t>(taken_.bytes.size()), taken_.form, taken_.size, made.size)
			: std::nullopt;
	if (!shown.has_value()) {
		made.problem = taken_.problem.empty() ? "The window had no picture." : taken_.problem;
		made.can_retry = taken_.problem.empty() || taken_.can_retry;
		return made;
	}
	godot::PackedByteArray pixels;
	pixels.resize(static_cast<std::int64_t>(shown->size()));
	std::copy(shown->begin(), shown->end(), pixels.ptrw());
	const godot::Ref<godot::Image> image = godot::Image::create_from_data(made.size.width, made.size.height, false, godot::Image::FORMAT_RGB8, pixels);
	godot::PackedByteArray bytes = image->save_png_to_buffer();
	made.type = "image/png";
	if (bytes.size() > MOST_PNG_BYTES) {
		bytes = image->save_webp_to_buffer(true, WEBP_QUALITY);
		made.type = "image/webp";
	}
	made.bytes.assign(reinterpret_cast<const char *>(bytes.ptr()), static_cast<std::size_t>(bytes.size()));
	return made;
}

} // namespace gubbins::remote
