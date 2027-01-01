#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <yyjson.h>

#include "modules/remote/logic/valid_text.h"

namespace gubbins::remote {

struct FreeJson {
	void operator()(yyjson_doc *document) const { yyjson_doc_free(document); }
	void operator()(yyjson_mut_doc *document) const { yyjson_mut_doc_free(document); }
	void operator()(char *text) const { std::free(text); }
};
using JsonDocument = std::unique_ptr<yyjson_doc, FreeJson>;
using JsonDraft = std::unique_ptr<yyjson_mut_doc, FreeJson>;

/// A whole number that fits, also where its writer gave it a point: 3.0 is 3.
inline std::optional<std::int64_t> whole_number(yyjson_val *value) {
	if (yyjson_is_real(value)) {
		// Doubles have no 2^63 - 1, so the limit itself is out.
		constexpr double LIMIT = 9223372036854775808.0;
		const double real = yyjson_get_real(value);
		return real >= -LIMIT && real < LIMIT && std::trunc(real) == real ? std::optional(static_cast<std::int64_t>(real)) : std::nullopt;
	}
	// Above the largest signed number, the value would come back below 0.
	const bool fits = yyjson_is_sint(value) || (yyjson_is_uint(value) && yyjson_get_uint(value) <= INT64_MAX);
	return fits ? std::optional(yyjson_get_sint(value)) : std::nullopt;
}

/// The values of a JSON object by their names. Its views end with the document.
class JsonObject {
public:
	JsonObject() = default;
	explicit JsonObject(yyjson_val *object) : object_(object) {}

	bool is_there() const { return yyjson_is_obj(object_); }
	std::optional<std::string_view> text(const char *name) const {
		yyjson_val *value = yyjson_obj_get(object_, name);
		return yyjson_is_str(value) ? std::optional(std::string_view(yyjson_get_str(value), yyjson_get_len(value)))
									: std::nullopt;
	}
	/// A whole number.
	std::optional<std::int64_t> number(const char *name) const {
		return whole_number(yyjson_obj_get(object_, name));
	}
	std::optional<bool> flag(const char *name) const {
		yyjson_val *value = yyjson_obj_get(object_, name);
		return yyjson_is_bool(value) ? std::optional(yyjson_get_bool(value)) : std::nullopt;
	}
	/// The texts of an array, or none where the value is no array. Any other entry comes as an empty text.
	std::vector<std::string_view> texts(const char *name) const {
		std::vector<std::string_view> texts;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *entry = nullptr;
		yyjson_arr_foreach(yyjson_obj_get(object_, name), index, count, entry) {
			texts.push_back(yyjson_is_str(entry) ? std::string_view(yyjson_get_str(entry), yyjson_get_len(entry)) : std::string_view());
		}
		return texts;
	}
	JsonObject object(const char *name) const { return JsonObject(yyjson_obj_get(object_, name)); }
	/// Any number.
	std::optional<double> real(const char *name) const {
		yyjson_val *value = yyjson_obj_get(object_, name);
		return yyjson_is_num(value) ? std::optional(yyjson_get_num(value)) : std::nullopt;
	}
	/// The numbers of an array, or none where the value is no array or has an entry of another kind.
	std::vector<double> reals(const char *name) const {
		std::vector<double> numbers;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *entry = nullptr;
		yyjson_arr_foreach(yyjson_obj_get(object_, name), index, count, entry) {
			if (!yyjson_is_num(entry)) {
				return {};
			}
			numbers.push_back(yyjson_get_num(entry));
		}
		return numbers;
	}
	/// The objects of an array, or none where the value is no array. Any other entry comes as an empty object.
	std::vector<JsonObject> objects(const char *name) const {
		std::vector<JsonObject> objects;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *entry = nullptr;
		yyjson_arr_foreach(yyjson_obj_get(object_, name), index, count, entry) {
			objects.emplace_back(entry);
		}
		return objects;
	}
	bool has(const char *name) const { return yyjson_obj_get(object_, name) != nullptr; }
	/// The numbers of an array, or none where the value is no array or has anything else in it.
	std::vector<double> reals(const char *name) const {
		std::vector<double> reals;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *entry = nullptr;
		yyjson_arr_foreach(yyjson_obj_get(object_, name), index, count, entry) {
			if (!yyjson_is_num(entry)) {
				return {};
			}
			reals.push_back(yyjson_get_num(entry));
		}
		return reals;
	}
	/// The JSON of each entry of an array, for a reader that outlives the document.
	std::vector<std::string> json_texts(const char *name) const {
		std::vector<std::string> texts;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *entry = nullptr;
		yyjson_arr_foreach(yyjson_obj_get(object_, name), index, count, entry) {
			const std::unique_ptr<char, FreeJson> text(yyjson_val_write(entry, YYJSON_WRITE_NOFLAG, nullptr));
			texts.emplace_back(text == nullptr ? "" : text.get());
		}
		return texts;
	}
	/// The names of its values.
	std::vector<std::string_view> names() const {
		std::vector<std::string_view> names;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *key = nullptr;
		yyjson_val *value = nullptr;
		yyjson_obj_foreach(object_, index, count, key, value) {
			names.emplace_back(yyjson_get_str(key), yyjson_get_len(key));
		}
		return names;
	}
	/// Gives `target` the value `name` as it is here, where there is one.
	void copy(const char *name, JsonDraft &draft, yyjson_mut_val *target) const {
		if (yyjson_val *value = yyjson_obj_get(object_, name); value != nullptr) {
			yyjson_mut_obj_add_val(draft.get(), target, name, yyjson_val_mut_copy(draft.get(), value));
		}
	}

private:
	yyjson_val *object_ = nullptr;
};

inline JsonDocument read_json(std::string_view text) {
	return JsonDocument(yyjson_read(text.data(), text.size(), YYJSON_READ_NOFLAG));
}

/// A new JSON object to fill, as the root of its draft.
inline yyjson_mut_val *start_object(JsonDraft &draft) {
	draft.reset(yyjson_mut_doc_new(nullptr));
	yyjson_mut_val *root = yyjson_mut_obj(draft.get());
	yyjson_mut_doc_set_root(draft.get(), root);
	return root;
}

/// Adds a text, which must stay until the draft is written. `name` must stay too.
inline void add_text(const JsonDraft &draft, yyjson_mut_val *object, const char *name, std::string_view text) {
	yyjson_mut_obj_add_strn(draft.get(), object, name, text.data(), text.size());
}

inline std::string written(const JsonDraft &draft) {
	std::size_t size = 0;
	std::unique_ptr<char, FreeJson> text(yyjson_mut_write(draft.get(), YYJSON_WRITE_NOFLAG, &size));
	if (text != nullptr) {
		return std::string(text.get(), size);
	}
	// A text in it is not UTF-8. Only the inside of a text has bytes above ASCII, so the JSON around it stays whole.
	text.reset(yyjson_mut_write(draft.get(), YYJSON_WRITE_ALLOW_INVALID_UNICODE, &size));
	return text == nullptr ? std::string() : valid_text(std::string(text.get(), size));
}

} // namespace gubbins::remote
