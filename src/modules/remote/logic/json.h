#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <yyjson.h>

namespace gubbins::remote {

struct FreeJson {
	void operator()(yyjson_doc *document) const { yyjson_doc_free(document); }
	void operator()(yyjson_mut_doc *document) const { yyjson_mut_doc_free(document); }
	void operator()(char *text) const { std::free(text); }
};
using JsonDocument = std::unique_ptr<yyjson_doc, FreeJson>;
using JsonDraft = std::unique_ptr<yyjson_mut_doc, FreeJson>;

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
		yyjson_val *value = yyjson_obj_get(object_, name);
		// Above the largest signed number, the value would come back below 0.
		const bool fits = yyjson_is_sint(value) || (yyjson_is_uint(value) && yyjson_get_uint(value) <= INT64_MAX);
		return fits ? std::optional(yyjson_get_sint(value)) : std::nullopt;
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
	// A text of the game that is not whole UTF-8 goes out as it is, rather than no reply at all.
	const std::unique_ptr<char, FreeJson> text(
			yyjson_mut_write(draft.get(), YYJSON_WRITE_ALLOW_INVALID_UNICODE, &size));
	return text == nullptr ? std::string() : std::string(text.get(), size);
}

} // namespace gubbins::remote
