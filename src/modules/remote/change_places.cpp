#include "modules/remote/change_places.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/quaternion.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector3i.hpp>
#include <godot_cpp/variant/vector4.hpp>
#include <godot_cpp/variant/vector4i.hpp>

#include "core/text.h"
#include "modules/remote/node_access.h"
#include "modules/remote/node_value.h"

namespace gubbins::remote {

namespace {

/// Whether `left` and `right` are one value, apart from the last digits that a sum of the engine rounds (a global position
/// that it makes from a local one).
bool is_near(const godot::Variant &left, const godot::Variant &right) {
	const Reading one = take_apart(left);
	const Reading other = take_apart(right);
	if (one.kind == ValueKind::NONE || one.kind != other.kind) {
		return left == right;
	}
	return std::equal(one.parts.begin(), one.parts.end(), other.parts.begin(), [](double a, double b) { return godot::Math::is_equal_approx(a, b); });
}

/// A property by the object that has it: the node, or a resource that the node holds. The object stays the same one where
/// the game gives the node another resource or takes the node out of the tree, because a shared resource lives on with
/// the changed value.
class PropertyPlace : public VariantPlace {
public:
	/// `owner` has the names of `value` from `depth` on. The names before lead from the node to it.
	PropertyPlace(NodeValue value, godot::Object *owner, std::size_t depth, std::string name) :
			value_(std::move(value)), owner_(owner->get_instance_id()), held_(godot::Object::cast_to<godot::RefCounted>(owner)), depth_(depth), name_(std::move(name)) {}

	std::string name() const override { return name_; }

	std::optional<godot::Variant> read() const override {
		godot::Object *owner = godot::ObjectDB::get_instance(owner_);
		if (owner == nullptr) {
			return std::nullopt;
		}
		return walked(owner, depth_, value_.names.size());
	}

	void write(const godot::Variant &value) override {
		godot::Object *owner = godot::ObjectDB::get_instance(owner_);
		if (owner == nullptr) {
			return;
		}
		// What holds each name, from the owner down. Each after it is a copy, so it goes back into what holds it.
		std::vector<godot::Variant> holders{ godot::Variant(owner) };
		holders.reserve(value_.names.size() - depth_);
		for (std::size_t index = depth_; index + 1 < value_.names.size(); ++index) {
			bool is_there = false;
			holders.push_back(holders.back().get_named(value_.names[index], is_there));
			if (!is_there) {
				return;
			}
		}
		godot::Variant part = value;
		for (std::size_t index = holders.size(); index-- > 0;) {
			bool is_taken = false;
			holders[index].set_named(value_.names[depth_ + index], part, is_taken);
			if (!is_taken) {
				return;
			}
			part = holders[index];
		}
	}

	bool is_in_use() const override {
		const godot::Node *node = value_.known();
		if (node == nullptr) {
			return false;
		}
		const std::optional<godot::Variant> found = walked(node, 0, depth_);
		const godot::Object *now = found.has_value() ? found->get_validated_object() : nullptr;
		return now != nullptr && godot::ObjectID(now->get_instance_id()) == owner_;
	}

	bool has(const godot::Variant &value) const override {
		const std::optional<godot::Variant> now = read();
		return now.has_value() && is_near(*now, value);
	}

private:
	/// What the names from `from` to before `to` lead to, or nothing where one is not there.
	std::optional<godot::Variant> walked(const godot::Object *start, std::size_t from, std::size_t to) const {
		godot::Variant value(start);
		bool is_there = true;
		for (std::size_t index = from; is_there && index < to; ++index) {
			value = value.get_named(value_.names[index], is_there);
		}
		return is_there ? std::optional(std::move(value)) : std::nullopt;
	}

	NodeValue value_;
	godot::ObjectID owner_;
	/// Keeps a resource until its value is back.
	godot::Ref<godot::RefCounted> held_;
	std::size_t depth_;
	std::string name_;
};

class GlobalParameterPlace : public VariantPlace {
public:
	GlobalParameterPlace(const std::string &name, godot::Variant back) : name_(name), parameter_(string_of(name)), last_(std::move(back)) {}

	std::string name() const override { return "global shader parameter " + name_; }
	std::optional<godot::Variant> read() const override { return last_; }
	bool is_readable() const override { return false; }
	void write(const godot::Variant &value) override {
		last_ = value;
		godot::RenderingServer::get_singleton()->global_shader_parameter_set(parameter_, value);
	}

private:
	std::string name_;
	godot::StringName parameter_;
	/// What it was given last, because the engine does not tell.
	godot::Variant last_;
};

/// How many numbers a value of `type` takes, or 0 for one that no row of numbers makes.
std::size_t parts_of(godot::Variant::Type type) {
	switch (type) {
		case godot::Variant::VECTOR2:
		case godot::Variant::VECTOR2I:
			return 2;
		case godot::Variant::VECTOR3:
		case godot::Variant::VECTOR3I:
			return 3;
		case godot::Variant::VECTOR4:
		case godot::Variant::VECTOR4I:
		case godot::Variant::QUATERNION:
		case godot::Variant::COLOR:
			return 4;
		default:
			return 0;
	}
}

/// The row `numbers` as a value of `type`, which takes so many.
godot::Variant row_as(const std::vector<double> &numbers, godot::Variant::Type type) {
	const auto real = [&numbers](std::size_t index) { return static_cast<godot::real_t>(numbers[index]); };
	const auto whole = [&numbers](std::size_t index) { return static_cast<std::int32_t>(std::lround(numbers[index])); };
	switch (type) {
		case godot::Variant::VECTOR2:
			return godot::Vector2(real(0), real(1));
		case godot::Variant::VECTOR2I:
			return godot::Vector2i(whole(0), whole(1));
		case godot::Variant::VECTOR3:
			return godot::Vector3(real(0), real(1), real(2));
		case godot::Variant::VECTOR3I:
			return godot::Vector3i(whole(0), whole(1), whole(2));
		case godot::Variant::VECTOR4:
			return godot::Vector4(real(0), real(1), real(2), real(3));
		case godot::Variant::VECTOR4I:
			return godot::Vector4i(whole(0), whole(1), whole(2), whole(3));
		case godot::Variant::QUATERNION:
			return godot::Quaternion(real(0), real(1), real(2), real(3));
		case godot::Variant::COLOR:
			return godot::Color(static_cast<float>(numbers[0]), static_cast<float>(numbers[1]), static_cast<float>(numbers[2]), static_cast<float>(numbers[3]));
		default:
			return {};
	}
}

std::string kind_text(godot::Variant::Type type) {
	return utf8_of(godot::Variant::get_type_name(type));
}

godot::Variant fitted_row(std::vector<double> numbers, const godot::Variant &like, std::string &problem) {
	godot::Variant::Type type = like.get_type();
	if (type == godot::Variant::NIL) {
		constexpr std::array<godot::Variant::Type, 5> BY_COUNT{ godot::Variant::NIL, godot::Variant::NIL, godot::Variant::VECTOR2, godot::Variant::VECTOR3, godot::Variant::VECTOR4 };
		type = numbers.size() < BY_COUNT.size() ? BY_COUNT[numbers.size()] : godot::Variant::NIL;
	}
	if (type == godot::Variant::COLOR && numbers.size() == 3) {
		numbers.push_back(1.0);
	}
	const std::size_t parts = parts_of(type);
	if (parts == 0 || parts != numbers.size()) {
		problem = "A row of " + std::to_string(numbers.size()) + " numbers does not fit: the value is now " + kind_text(like.get_type()) +
				(parts == 0 ? "." : ", which takes " + std::to_string(parts) + ".");
		return {};
	}
	return row_as(numbers, type);
}

godot::Variant fitted_number(double number, bool is_whole, const godot::Variant &like, std::string &problem) {
	switch (like.get_type()) {
		case godot::Variant::FLOAT:
			return number;
		case godot::Variant::NIL:
			return is_whole ? godot::Variant(static_cast<std::int64_t>(number)) : godot::Variant(number);
		case godot::Variant::INT:
			if (is_whole) {
				return static_cast<std::int64_t>(number);
			}
			problem = "The value is a whole number, so it takes no fraction.";
			return {};
		default:
			problem = "A number does not fit: the value is now " + kind_text(like.get_type()) + ".";
			return {};
	}
}

godot::Variant fitted_resource(const std::string &path, const godot::Variant &like, std::string &problem) {
	const auto *now = godot::Object::cast_to<godot::Resource>(like.get_validated_object());
	if (now == nullptr && like.get_type() != godot::Variant::NIL) {
		problem = "The value is an object of the game and no resource, so no path fits.";
		return {};
	}
	godot::ResourceLoader *loader = godot::ResourceLoader::get_singleton();
	const godot::Ref<godot::Resource> loaded = loader->exists(string_of(path)) ? loader->load(string_of(path)) : godot::Ref<godot::Resource>();
	if (loaded.is_null()) {
		problem = "There is no resource at " + path + ".";
		return {};
	}
	if (now != nullptr && !loaded->is_class(now->get_class())) {
		problem = path + " is " + utf8_of(loaded->get_class()) + ", and the value is now " + utf8_of(now->get_class()) + ".";
		return {};
	}
	return loaded;
}

godot::Variant fitted_text(const std::string &text, const godot::Variant &like, std::string &problem) {
	const godot::String given = string_of(text);
	switch (like.get_type()) {
		case godot::Variant::NIL:
			// A texture or a material that nobody has set yet. A text would take its place without an error.
			return names_resource(text) ? fitted_resource(text, like, problem) : godot::Variant(given);
		case godot::Variant::STRING:
			return given;
		case godot::Variant::STRING_NAME:
			return godot::StringName(given);
		case godot::Variant::NODE_PATH:
			return godot::NodePath(given);
		case godot::Variant::COLOR:
			if (godot::Color::html_is_valid(given)) {
				return godot::Color::html(given);
			}
			problem = "Give a colour as \"#rrggbb\" or as numbers from 0 to 1.";
			return {};
		case godot::Variant::OBJECT:
			return fitted_resource(text, like, problem);
		default:
			problem = "A text does not fit: the value is now " + kind_text(like.get_type()) + ".";
			return {};
	}
}

} // namespace

bool names_resource(const std::string &text) {
	return text.starts_with("res://") || text.starts_with("uid://");
}

AskedValue asked_value(const JsonObject &arguments, const char *name) {
	if (const std::optional<bool> flag = arguments.flag(name)) {
		return *flag;
	}
	if (const std::optional<std::int64_t> whole = arguments.number(name)) {
		return *whole;
	}
	if (const std::optional<double> number = arguments.real(name)) {
		return *number;
	}
	if (const std::optional<std::string_view> text = arguments.text(name)) {
		return std::string(*text);
	}
	if (std::vector<double> numbers = arguments.reals(name); !numbers.empty()) {
		return numbers;
	}
	return {};
}

godot::Variant fitted_value(const AskedValue &asked, const godot::Variant &like, std::string &problem) {
	if (const bool *flag = std::get_if<bool>(&asked)) {
		if (like.get_type() != godot::Variant::BOOL && like.get_type() != godot::Variant::NIL) {
			problem = "A truth value does not fit: the value is now " + kind_text(like.get_type()) + ".";
			return {};
		}
		return *flag;
	}
	if (const std::int64_t *whole = std::get_if<std::int64_t>(&asked)) {
		if (like.get_type() == godot::Variant::INT) {
			return *whole;
		}
		return fitted_number(static_cast<double>(*whole), true, like, problem);
	}
	if (const double *number = std::get_if<double>(&asked)) {
		return fitted_number(*number, false, like, problem);
	}
	if (const std::string *text = std::get_if<std::string>(&asked)) {
		return fitted_text(*text, like, problem);
	}
	if (const std::vector<double> *numbers = std::get_if<std::vector<double>>(&asked)) {
		return fitted_row(*numbers, like, problem);
	}
	problem = "Give `value`: a number, true or false, a text, or a row of 2 to 4 numbers.";
	return {};
}

std::unique_ptr<VariantPlace> property_place(const std::string &path, const std::string &property, std::string &problem) {
	Answer refusal;
	const godot::Node *node = node_at(path, refusal);
	if (node == nullptr) {
		problem = refusal.text;
		return nullptr;
	}
	NodeValue value = NodeValue::named(path, property);
	value.node = godot::ObjectID(node->get_instance_id());
	value.found_at = path_text(*node);
	// Each holder on the way, because a hidden field can lie behind a node that the property names.
	godot::Variant holder(node);
	godot::Object *owner = nullptr;
	std::size_t depth = 0;
	for (std::size_t index = 0; index < value.names.size(); ++index) {
		const godot::StringName &name = value.names[index];
		if (godot::Object *object = holder.get_validated_object()) {
			owner = object;
			depth = index;
		}
		if (is_hidden_entry(holder, utf8_of(godot::String(name)))) {
			problem = "This field hides what the person typed, so an agent cannot change it.";
			return nullptr;
		}
		bool is_there = false;
		holder = holder.get_named(name, is_there);
		if (!is_there) {
			problem = value.found_at + " has no property " + property + ". inspect with view node lists the properties.";
			return nullptr;
		}
	}
	if (owner == nullptr) {
		problem = "Name a property of " + value.found_at + ".";
		return nullptr;
	}
	std::string name = value.found_at + ":" + property;
	return std::make_unique<PropertyPlace>(std::move(value), owner, depth, std::move(name));
}

GlobalParameter global_parameter(const std::string &name, const AskedValue &back, std::string &problem) {
	GlobalParameter parameter;
	const godot::Variant entry = godot::ProjectSettings::get_singleton()->get_setting("shader_globals/" + string_of(name));
	if (entry.get_type() != godot::Variant::DICTIONARY) {
		problem = "The project's settings have no global shader parameter " + name + ".";
		return parameter;
	}
	parameter.start = static_cast<godot::Dictionary>(entry).get("value", godot::Variant());
	if (std::holds_alternative<std::monostate>(back)) {
		problem = "Godot lets no running game read a global shader parameter. Give `back`, the value that it gets at the undo.";
		return parameter;
	}
	const godot::Variant fitted = fitted_value(back, parameter.start, problem);
	if (!problem.empty()) {
		return parameter;
	}
	parameter.differs_from_start = fitted != parameter.start;
	parameter.place = std::make_unique<GlobalParameterPlace>(name, fitted);
	return parameter;
}

} // namespace gubbins::remote
