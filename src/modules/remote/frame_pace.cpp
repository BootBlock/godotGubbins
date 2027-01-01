#include "modules/remote/frame_pace.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>

namespace gubbins::remote {

namespace {

using godot::DisplayServer;
using godot::Variant;

/// A value that one of the engine's own objects has.
class EnginePlace : public logic::ChangePlace<Variant> {
public:
	using Read = std::function<std::optional<Variant>()>;
	using Write = std::function<void(const Variant &)>;

	EnginePlace(std::string name, Read read, Write write) : name_(std::move(name)), read_(std::move(read)), write_(std::move(write)) {}

	std::string name() const override { return name_; }
	std::optional<Variant> read() const override { return read_(); }
	void write(const Variant &value) override { write_(value); }

private:
	std::string name_;
	Read read_;
	Write write_;
};

} // namespace

void add_free_pace(logic::ChangeJournal<Variant> &journal) {
	const godot::PackedInt32Array windows = DisplayServer::get_singleton()->get_window_list();
	for (std::int64_t index = 0; index < windows.size(); ++index) {
		const std::int32_t window = windows[index];
		if (window == DisplayServer::INVALID_WINDOW_ID) {
			// On Windows the list has a helper window with this number. The Compatibility renderer does not know it, and the
			// engine ends the game when somebody asks for its vertical sync.
			continue;
		}
		const auto read = [window]() -> std::optional<Variant> {
			DisplayServer *display = DisplayServer::get_singleton();
			if (!display->get_window_list().has(window)) {
				return std::nullopt;
			}
			return Variant(static_cast<std::int64_t>(display->window_get_vsync_mode(window)));
		};
		const auto write = [window](const Variant &mode) {
			DisplayServer::get_singleton()->window_set_vsync_mode(static_cast<DisplayServer::VSyncMode>(static_cast<std::int64_t>(mode)), window);
		};
		journal.add(std::make_unique<EnginePlace>("the vertical sync of a window", read, write), static_cast<std::int64_t>(DisplayServer::VSYNC_DISABLED));
	}
	journal.add(std::make_unique<EnginePlace>("Engine.max_fps", [] { return std::optional(Variant(godot::Engine::get_singleton()->get_max_fps())); },
						[](const Variant &most) { godot::Engine::get_singleton()->set_max_fps(static_cast<std::int32_t>(static_cast<std::int64_t>(most))); }),
			std::int64_t{ 0 });
	journal.add(std::make_unique<EnginePlace>("OS.low_processor_usage_mode", [] { return std::optional(Variant(godot::OS::get_singleton()->is_in_low_processor_usage_mode())); },
						[](const Variant &is_on) { godot::OS::get_singleton()->set_low_processor_usage_mode(static_cast<bool>(is_on)); }),
			false);
}

} // namespace gubbins::remote
