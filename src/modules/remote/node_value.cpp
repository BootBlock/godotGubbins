#include "modules/remote/node_value.h"

#include <algorithm>
#include <cmath>

#include "core/text.h"

namespace gubbins::remote {

Reading take_apart(const godot::Variant &value) {
	Reading reading;
	const auto fill = [&reading](ValueKind kind, const auto &vector, std::size_t count, bool has_length, Precision precision = Precision::MEASURED) {
		double squares = 0.0;
		for (std::size_t part = 0; part < count; ++part) {
			reading.parts[part] = static_cast<double>(vector[static_cast<int>(part)]);
			squares += reading.parts[part] * reading.parts[part];
		}
		if (has_length) {
			reading.parts[count] = std::sqrt(squares);
		}
		reading.kind = kind;
		reading.precision = precision;
	};
	switch (value.get_type()) {
		case godot::Variant::BOOL:
			reading = { ValueKind::NUMBER, { static_cast<bool>(value) ? 1.0 : 0.0 }, Precision::EXACT };
			break;
		case godot::Variant::INT:
			reading.whole = static_cast<std::int64_t>(value);
			reading.kind = ValueKind::NUMBER;
			reading.parts[0] = static_cast<double>(reading.whole);
			reading.precision = Precision::WHOLE;
			break;
		case godot::Variant::FLOAT:
			reading = { ValueKind::NUMBER, { static_cast<double>(value) } };
			break;
		case godot::Variant::VECTOR2:
			fill(ValueKind::VECTOR2, static_cast<godot::Vector2>(value), 2, true);
			break;
		case godot::Variant::VECTOR2I:
			fill(ValueKind::VECTOR2, static_cast<godot::Vector2i>(value), 2, true, Precision::EXACT);
			break;
		case godot::Variant::VECTOR3:
			fill(ValueKind::VECTOR3, static_cast<godot::Vector3>(value), 3, true);
			break;
		case godot::Variant::VECTOR3I:
			fill(ValueKind::VECTOR3, static_cast<godot::Vector3i>(value), 3, true, Precision::EXACT);
			break;
		case godot::Variant::VECTOR4:
			fill(ValueKind::VECTOR4, static_cast<godot::Vector4>(value), 4, true);
			break;
		case godot::Variant::VECTOR4I:
			fill(ValueKind::VECTOR4, static_cast<godot::Vector4i>(value), 4, true, Precision::EXACT);
			break;
		case godot::Variant::COLOR:
			fill(ValueKind::COLOUR, static_cast<godot::Color>(value), 4, false);
			break;
		case godot::Variant::QUATERNION:
			fill(ValueKind::QUATERNION, static_cast<godot::Quaternion>(value), 4, false);
			break;
		default:
			break;
	}
	return reading;
}

std::string part_advice(const std::string &property, godot::Variant::Type type) {
	switch (type) {
		case godot::Variant::TRANSFORM2D:
		case godot::Variant::TRANSFORM3D:
			return " Name a part of it, such as " + property + ":origin.";
		case godot::Variant::BASIS:
			return " Name a part of it, such as " + property + ":x.";
		case godot::Variant::RECT2:
		case godot::Variant::RECT2I:
		case godot::Variant::AABB:
			return " Name a part of it, such as " + property + ":position.";
		case godot::Variant::OBJECT:
			return " Name a property of the object, such as " + property + ":name_of_the_property.";
		default:
			return " A record takes numbers, yes or no, vectors, colours and quaternions.";
	}
}

NodeValue NodeValue::named(const std::string &path, const std::string &property) {
	NodeValue value;
	value.path = godot::NodePath(string_of(path));
	for (std::size_t at = 0; at <= property.size();) {
		const std::size_t end = std::min(property.find(':', at), property.size());
		value.names.emplace_back(string_of(property.substr(at, end - at)));
		at = end + 1;
	}
	return value;
}

} // namespace gubbins::remote
