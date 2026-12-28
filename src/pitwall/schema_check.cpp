#include "pitwall/schema_check.h"

#include <cstddef>
#include <cstdlib>
#include <string_view>

#include "modules/remote/logic/json.h"

namespace gubbins::pitwall {

namespace {

std::string_view text_of(yyjson_val *value) {
	return yyjson_is_str(value) ? std::string_view(yyjson_get_str(value), yyjson_get_len(value)) : std::string_view();
}

std::string named(const std::string &place) {
	return place.empty() ? std::string("The value") : "`" + place + "`";
}

bool is_of_type(yyjson_val *value, std::string_view type) {
	if (type == "object") {
		return yyjson_is_obj(value);
	}
	if (type == "array") {
		return yyjson_is_arr(value);
	}
	if (type == "string") {
		return yyjson_is_str(value);
	}
	if (type == "boolean") {
		return yyjson_is_bool(value);
	}
	if (type == "integer") {
		return remote::whole_number(value).has_value();
	}
	return type == "number" && yyjson_is_num(value);
}

/// `value` as a reader writes it: 3 and not 3.000000.
std::string number_text(yyjson_val *value) {
	char *text = yyjson_val_write(value, YYJSON_WRITE_NOFLAG, nullptr);
	std::string number = text == nullptr ? "" : text;
	std::free(text);
	return number;
}

std::string enum_fault(yyjson_val *allowed, yyjson_val *value, const std::string &place) {
	std::string list;
	std::size_t index = 0;
	std::size_t count = 0;
	yyjson_val *one = nullptr;
	yyjson_arr_foreach(allowed, index, count, one) {
		if (yyjson_equals(one, value)) {
			return {};
		}
		list += (list.empty() ? "" : ", ") + std::string(text_of(one));
	}
	return named(place) + " must be one of: " + list + ".";
}

std::string object_fault(yyjson_val *schema, yyjson_val *value, const std::string &place) {
	yyjson_val *properties = yyjson_obj_get(schema, "properties");
	std::size_t index = 0;
	std::size_t count = 0;
	yyjson_val *required = nullptr;
	yyjson_arr_foreach(yyjson_obj_get(schema, "required"), index, count, required) {
		if (yyjson_obj_getn(value, yyjson_get_str(required), yyjson_get_len(required)) == nullptr) {
			return named(place) + " needs `" + std::string(text_of(required)) + "`.";
		}
	}
	yyjson_val *name = nullptr;
	yyjson_val *part = nullptr;
	yyjson_obj_foreach(value, index, count, name, part) {
		const std::string inner = (place.empty() ? "" : place + ".") + std::string(text_of(name));
		yyjson_val *known = yyjson_obj_getn(properties, yyjson_get_str(name), yyjson_get_len(name));
		if (known != nullptr) {
			if (std::string fault = schema_fault(known, part, inner); !fault.empty()) {
				return fault;
			}
		} else if (yyjson_is_false(yyjson_obj_get(schema, "additionalProperties"))) {
			std::string names;
			std::size_t at = 0;
			std::size_t most = 0;
			yyjson_val *one = nullptr;
			yyjson_val *ignored = nullptr;
			yyjson_obj_foreach(properties, at, most, one, ignored) {
				names += (names.empty() ? "" : ", ") + std::string(text_of(one));
			}
			return "`" + inner + "` is not a parameter. The parameters are: " + names + ".";
		}
	}
	return {};
}

std::string array_fault(yyjson_val *schema, yyjson_val *value, const std::string &place) {
	const std::size_t size = yyjson_arr_size(value);
	yyjson_val *least = yyjson_obj_get(schema, "minItems");
	yyjson_val *most = yyjson_obj_get(schema, "maxItems");
	if (least != nullptr && size < yyjson_get_uint(least)) {
		return named(place) + " needs at least " + number_text(least) + " entries.";
	}
	if (most != nullptr && size > yyjson_get_uint(most)) {
		return named(place) + " takes at most " + number_text(most) + " entries.";
	}
	yyjson_val *items = yyjson_obj_get(schema, "items");
	std::size_t index = 0;
	std::size_t count = 0;
	yyjson_val *entry = nullptr;
	yyjson_arr_foreach(value, index, count, entry) {
		if (std::string fault = schema_fault(items, entry, place + "[" + std::to_string(index) + "]"); !fault.empty()) {
			return fault;
		}
	}
	return {};
}

} // namespace

std::string schema_fault(yyjson_val *schema, yyjson_val *value, const std::string &place) {
	const std::string_view type = text_of(yyjson_obj_get(schema, "type"));
	if (!type.empty() && !is_of_type(value, type)) {
		return named(place) + " must be of the type " + std::string(type) + ".";
	}
	if (yyjson_val *allowed = yyjson_obj_get(schema, "enum"); allowed != nullptr) {
		return enum_fault(allowed, value, place);
	}
	if (yyjson_is_num(value)) {
		yyjson_val *least = yyjson_obj_get(schema, "minimum");
		yyjson_val *most = yyjson_obj_get(schema, "maximum");
		if (least != nullptr && yyjson_get_num(value) < yyjson_get_num(least)) {
			return named(place) + " must be " + number_text(least) + " or more.";
		}
		if (most != nullptr && yyjson_get_num(value) > yyjson_get_num(most)) {
			return named(place) + " must be " + number_text(most) + " or less.";
		}
	}
	if (yyjson_is_obj(value)) {
		return object_fault(schema, value, place);
	}
	return yyjson_is_arr(value) ? array_fault(schema, value, place) : std::string();
}

} // namespace gubbins::pitwall
