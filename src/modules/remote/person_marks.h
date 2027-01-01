#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/core/object_id.hpp>

#include "modules/remote/logic/mark_key.h"
#include "modules/remote/notice_card.h"

namespace gubbins::remote {

/// Hears the key with which the person at the game marks a moment, while a watch wants it, and tells them on a card which key
/// that is. Watches with the same key share one card. The game still gets each press. The main thread's.
class PersonMarks {
public:
	/// Set to anything, it lets a watch hear the key in a game without a window, for the tests.
	static constexpr const char *TEST_ENVIRONMENT = "GUBBINS_PITWALL_TEST_PERSON";

	struct Press {
		MarkKey key;
		std::int64_t at_usec = 0;
		/// The time of day.
		std::string time;
		/// That time, the scene and the camera.
		std::string text;
	};

	/// `on_press` is called at each press, before the game gets the event. So what the game does with it, such as another size
	/// of its window, comes after.
	explicit PersonMarks(std::function<void(const Press &)> on_press) : on_press_(std::move(on_press)) {}

	/// Shows in the project's settings which key it takes, and which ones the game reads itself.
	static void declare_settings();

	/// Holds the key `wanted`, or for none the one that is held, or else a free one. Nothing with the reason in `problem`.
	std::optional<MarkKey> hold(const std::string &wanted, std::string &problem);
	/// Takes back a `hold`.
	void release(const MarkKey &key);
	/// Whether a watch waits for a key.
	bool is_held() const { return !held_.empty(); }
	/// Says on the card of `press` that it is kept.
	void confirm(const Press &press);
	/// Four times a second: the cards follow the window and lose the word that a press is kept, and new windows are heard.
	void update(std::int64_t now_usec);

private:
	struct Held {
		MarkKey key;
		std::int64_t holders = 0;
		/// Until when the card says that a press is kept, or 0.
		std::int64_t confirms_until_usec = 0;
		NoticeCard card;

		void ask();
	};

	static void on_shared_input(const godot::Ref<godot::InputEvent> &event);
	void on_input(const godot::InputEvent &event);
	/// Hears each window that it does not hear yet.
	void listen();
	void stop_listening();

	/// That `on_shared_input` is for, or null while none listens.
	static PersonMarks *listening_;

	const std::function<void(const Press &)> on_press_;
	std::vector<std::unique_ptr<Held>> held_;
	/// Those of the game that the system shows, as far as they are heard. The key comes to the one with the focus.
	std::vector<godot::ObjectID> windows_;
};

} // namespace gubbins::remote
