#include "modules/remote/value_text.h"

#include <cstddef>
#include <cstdint>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/secrets.h"
#include "core/text.h"
#include "modules/remote/logic/node_text.h"

namespace gubbins::remote {

namespace {

constexpr auto MOST_CHARACTERS = static_cast<std::int64_t>(SHOWN_CHARACTERS);
/// Lists in lists past this level show only their size.
constexpr int MOST_LEVELS = 3;

/// Writes one value until its text has its full length.
class Writer {
public:
	void write(const godot::Variant &value, int level) {
		switch (value.get_type()) {
			case godot::Variant::NIL:
				text_ += "null";
				break;
			case godot::Variant::STRING:
			case godot::Variant::STRING_NAME:
			case godot::Variant::NODE_PATH:
				write_string(value, level);
				break;
			case godot::Variant::OBJECT:
				text_ += object_text(value.get_validated_object());
				break;
			case godot::Variant::CALLABLE:
				write_callable(value);
				break;
			case godot::Variant::DICTIONARY:
				write_dictionary(value, level);
				break;
			case godot::Variant::ARRAY:
				write_list(value, static_cast<godot::Array>(value).size(), level);
				break;
			default:
				if (value.get_type() >= godot::Variant::PACKED_BYTE_ARRAY) {
					godot::Variant list = value;
					write_list(value, list.call("size"), level);
				} else {
					text_ += utf8_of(value.stringify());
				}
		}
	}
	std::string take() { return std::move(text_) + note_; }

private:
	bool is_full() const { return static_cast<std::int64_t>(text_.size()) >= MOST_CHARACTERS; }

	void write_string(const godot::String &text, int level) {
		const std::int64_t length = text.length();
		constexpr auto MOST_READ = static_cast<std::int64_t>(READ_CHARACTERS);
		text_ += marked_string(utf8_of(length <= MOST_READ ? text : text.substr(0, MOST_READ)), length > MOST_READ);
		if (length > MOST_CHARACTERS) {
			note(length, "characters", level);
		}
	}

	void write_callable(const godot::Callable &callable) {
		text_ += object_text(callable.get_object()) + "." + utf8_of(godot::String(callable.get_method()));
	}

	void write_list(const godot::Variant &list, std::int64_t size, int level) {
		if (level == MOST_LEVELS && size > 0) {
			text_ += "[... " + std::to_string(size) + " values]";
			return;
		}
		text_ += '[';
		for (std::int64_t index = 0; index < size; ++index) {
			text_ += index == 0 ? "" : ", ";
			if (is_full()) {
				text_ += "...";
				note(size, "values", level);
				break;
			}
			bool is_valid = false;
			bool is_out = false;
			write(list.get_indexed(index, is_valid, is_out), level + 1);
		}
		text_ += ']';
	}

	void write_dictionary(const godot::Dictionary &dictionary, int level) {
		const std::int64_t size = dictionary.size();
		if (level == MOST_LEVELS && size > 0) {
			text_ += "{... " + std::to_string(size) + " entries}";
			return;
		}
		// Its own iterator: `keys` would copy every key.
		const godot::Variant values = dictionary;
		godot::Variant place;
		bool is_valid = false;
		text_ += '{';
		bool is_first = true;
		for (bool goes_on = values.iter_init(place, is_valid); goes_on && is_valid; goes_on = values.iter_next(place, is_valid)) {
			text_ += is_first ? "" : ", ";
			is_first = false;
			if (is_full()) {
				text_ += "...";
				note(size, "entries", level);
				break;
			}
			const godot::Variant key = values.iter_get(place, is_valid);
			write(key, level + 1);
			text_ += ": ";
			const godot::Variant::Type type = key.get_type();
			if ((type == godot::Variant::STRING || type == godot::Variant::STRING_NAME || type == godot::Variant::NODE_PATH) && logic::is_secret_name(utf8_of(godot::String(key)))) {
				text_ += "<secret>";
			} else {
				write(values.get_keyed(key, is_valid), level + 1);
			}
		}
		text_ += '}';
	}

	/// Tells the full length of the value itself, not of one inside it.
	void note(std::int64_t length, const char *what, int level) {
		if (level == 0) {
			note_ = " (" + std::to_string(length) + " " + what + ")";
		}
	}

	std::string text_;
	std::string note_;
};

} // namespace

std::string value_text(const godot::Variant &value) {
	Writer writer;
	writer.write(value, 0);
	return writer.take();
}

std::string object_text(const godot::Object *object) {
	if (object == nullptr) {
		return "null";
	}
	const std::string name = utf8_of(object->get_class());
	if (name == "GDScriptFunctionState") {
		// What an `await` leaves in the variable of its caller. The engine does not tell which function it is. The
		// signal that it waits for is connected to this object, and a second wait of the function gets another object.
		return object->get_incoming_connections().is_empty() ?
				"<a function that went on after its first wait, so it may have ended, see `session` status with `waits`>" :
				"<a function that waits for a signal, see `session` status with `waits`>";
	}
	std::string text = "<" + name;
	if (const auto *node = godot::Object::cast_to<godot::Node>(object)) {
		text += " " + utf8_of(node->is_inside_tree() ? godot::String(node->get_path()) : godot::String(node->get_name()) + " outside the tree");
	} else if (const auto *resource = godot::Object::cast_to<godot::Resource>(object)) {
		const godot::String path = resource->get_path();
		text += path.is_empty() ? "" : " " + utf8_of(path);
	}
	return text + ">";
}

} // namespace gubbins::remote
