#include "string_building/string_building.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace calibration {

namespace {

/// The decimal text of one whole number, in a buffer of its own: 20 characters hold any 64-bit value and its sign.
class Digits {
public:
	explicit Digits(int64_t value) :
			end_(std::to_chars(text_.data(), text_.data() + text_.size(), value).ptr) {}
	Digits(const Digits &) = delete;
	Digits &operator=(const Digits &) = delete;

	const char *begin() const { return text_.data(); }
	const char *end() const { return end_; }
	int64_t size() const { return end() - begin(); }

private:
	std::array<char, 20> text_{};
	const char *end_;
};

} // namespace

void CalibrationStringBuilding::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("run", "names", "values"), &CalibrationStringBuilding::run);
}

godot::String CalibrationStringBuilding::run(
		const godot::PackedStringArray &names, const godot::PackedInt64Array &values) const {
	const int64_t count = names.size();
	ERR_FAIL_COND_V_MSG(values.size() < count, godot::String(),
			"CalibrationStringBuilding.run: there are fewer values than names.");
	if (count == 0) {
		return godot::String();
	}
	const godot::String *name_data = names.ptr();
	const int64_t *value_data = values.ptr();

	int64_t length = 0;
	for (int64_t index = 0; index < count; ++index) {
		length += name_data[index].length() + Digits(value_data[index]).size() + 2; // The "=" and the ";".
	}

	godot::String text;
	// A String's size counts its terminator, which is written below as any other character.
	ERR_FAIL_COND_V_MSG(text.resize(length + 1) != godot::OK, godot::String(),
			"CalibrationStringBuilding.run: there is no memory for the text.");
	char32_t *out = text.ptrw();
	for (int64_t index = 0; index < count; ++index) {
		const godot::String &name = name_data[index];
		out = std::copy_n(name.ptr(), name.length(), out);
		*out++ = U'=';
		for (const char digit : Digits(value_data[index])) {
			*out++ = static_cast<char32_t>(digit);
		}
		*out++ = U';';
	}
	*out = U'\0';
	return text;
}

} // namespace calibration
