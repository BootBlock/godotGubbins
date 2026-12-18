#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace gubbins {

/// One fix a guidance offers, with what it costs to make: what to do (`action`) and its trade-off (`trade_off`), each
/// an English source string passed through `GubbinsHost.translate` when shown.
class GubbinsGuidanceFix : public godot::Resource {
	GDCLASS(GubbinsGuidanceFix, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_action(const godot::String &action) { action_ = action; }
	godot::String get_action() const { return action_; }
	void set_trade_off(const godot::String &trade_off) { trade_off_ = trade_off; }
	godot::String get_trade_off() const { return trade_off_; }

private:
	godot::String action_;
	godot::String trade_off_;
};

/// One documentation page a guidance links to: its title (an English source string, translated when shown) and its
/// address.
class GubbinsGuidanceLink : public godot::Resource {
	GDCLASS(GubbinsGuidanceLink, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_title(const godot::String &title) { title_ = title; }
	godot::String get_title() const { return title_; }
	void set_url(const godot::String &url) { url_ = url; }
	godot::String get_url() const { return url_; }

private:
	godot::String title_;
	godot::String url_;
};

/// What a rule's finding means and what to do about it, a text resource a rule names by its `id`
/// (`GubbinsRule.guidance_id`): what the finding means (`meaning`), its likely causes (`causes`), what to check first
/// (`first_checks`), the fixes each with its trade-off (`fixes`), documentation links, Godot's own first (`links`),
/// and how to verify a fix (`verify`).
///
/// `verify` is an expression of the trigger language over the same metrics as the rules, with an optional `for`
/// duration: what holds once the cause is fixed. A diagnosis compiles it once, with the rules, and after the rule's
/// finding resolves, verifies the finding once it has held for its sustain window (its own `for`, else the rule's).
/// A fault in it fails at load, reported with the guidance's id and the column. Every text is an English source
/// string, passed through `GubbinsHost.translate` when shown. A guidance pack is a folder of these.
class GubbinsGuidance : public godot::Resource {
	GDCLASS(GubbinsGuidance, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_id(const godot::StringName &id) { id_ = id; }
	godot::StringName get_id() const { return id_; }
	void set_title(const godot::String &title) { title_ = title; }
	godot::String get_title() const { return title_; }
	void set_meaning(const godot::String &meaning) { meaning_ = meaning; }
	godot::String get_meaning() const { return meaning_; }
	void set_causes(const godot::PackedStringArray &causes) { causes_ = causes; }
	godot::PackedStringArray get_causes() const { return causes_; }
	void set_first_checks(const godot::PackedStringArray &checks) { first_checks_ = checks; }
	godot::PackedStringArray get_first_checks() const { return first_checks_; }
	void set_fixes(const godot::TypedArray<GubbinsGuidanceFix> &fixes) { fixes_ = fixes; }
	godot::TypedArray<GubbinsGuidanceFix> get_fixes() const { return fixes_; }
	void set_links(const godot::TypedArray<GubbinsGuidanceLink> &links) { links_ = links; }
	godot::TypedArray<GubbinsGuidanceLink> get_links() const { return links_; }
	void set_verify(const godot::String &verify) { verify_ = verify; }
	godot::String get_verify() const { return verify_; }

private:
	godot::StringName id_;
	godot::String title_;
	godot::String meaning_;
	godot::PackedStringArray causes_;
	godot::PackedStringArray first_checks_;
	godot::TypedArray<GubbinsGuidanceFix> fixes_;
	godot::TypedArray<GubbinsGuidanceLink> links_;
	godot::String verify_;
};

} // namespace gubbins
