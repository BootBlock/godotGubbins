#include "core/gubbins_probes.h"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace gubbins {

godot::Ref<GubbinsProbes> GubbinsProbes::shared_;

namespace {

void set_measure_render_time(const godot::RID &viewport, bool on) {
	godot::RenderingServer::get_singleton()->viewport_set_measure_render_time(viewport, on);
}

} // namespace

void GubbinsProbes::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsProbes", D_METHOD("get_shared"), &GubbinsProbes::get_shared);
	ClassDB::bind_method(D_METHOD("acquire_sampler"), &GubbinsProbes::acquire_sampler);
	ClassDB::bind_method(D_METHOD("release_sampler"), &GubbinsProbes::release_sampler);
	ClassDB::bind_method(D_METHOD("is_sampler_on"), &GubbinsProbes::is_sampler_on);
	ClassDB::bind_method(D_METHOD("acquire_render_time", "viewport"), &GubbinsProbes::acquire_render_time);
	ClassDB::bind_method(D_METHOD("release_render_time", "viewport"), &GubbinsProbes::release_render_time);
	ClassDB::bind_method(D_METHOD("is_render_time_on", "viewport"), &GubbinsProbes::is_render_time_on);
	ClassDB::bind_method(D_METHOD("get_render_time_viewport_count"), &GubbinsProbes::get_render_time_viewport_count);
	ClassDB::bind_method(D_METHOD("acquire_census"), &GubbinsProbes::acquire_census);
	ClassDB::bind_method(D_METHOD("release_census"), &GubbinsProbes::release_census);
	ClassDB::bind_method(D_METHOD("is_census_on"), &GubbinsProbes::is_census_on);
	ClassDB::bind_method(D_METHOD("get_revision"), &GubbinsProbes::get_revision);
	ClassDB::bind_method(D_METHOD("is_any_on"), &GubbinsProbes::is_any_on);
}

GubbinsProbes::GubbinsProbes() {
	sampler_.instantiate();
	census_.instantiate();
}

GubbinsProbes::~GubbinsProbes() {
	turn_everything_off();
}

godot::Ref<GubbinsProbes> GubbinsProbes::get_shared() {
	if (shared_.is_null()) {
		shared_.instantiate();
	}
	return shared_;
}

void GubbinsProbes::free_shared() {
	if (shared_.is_valid()) {
		shared_->turn_everything_off();
		shared_.unref();
	}
}

void GubbinsProbes::turn_everything_off() {
	if (sampler_holders_.on()) {
		sampler_->stop();
		sampler_holders_.clear();
	}
	for (std::size_t index = 0; index < render_time_holders_.keys_on(); ++index) {
		set_measure_render_time(render_time_holders_.key_at(index), false);
	}
	render_time_holders_.clear();
	if (census_holders_.on()) {
		census_->stop();
		census_holders_.clear();
	}
}

godot::Ref<GubbinsSampler> GubbinsProbes::acquire_sampler() {
	if (sampler_holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		sampler_->clear();
		sampler_->start();
		++revision_;
	}
	return sampler_;
}

void GubbinsProbes::release_sampler() {
	const logic::ProbeChange change = sampler_holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"GubbinsProbes: the sampler was released more often than it was acquired.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		sampler_->stop();
		sampler_->clear();
		++revision_;
	}
}

void GubbinsProbes::acquire_render_time(const godot::RID &viewport) {
	ERR_FAIL_COND_MSG(!viewport.is_valid(), "GubbinsProbes.acquire_render_time: the viewport RID is not valid.");
	if (render_time_holders_.acquire(viewport) == logic::ProbeChange::TURNED_ON) {
		set_measure_render_time(viewport, true);
		++revision_;
	}
}

void GubbinsProbes::release_render_time(const godot::RID &viewport) {
	const logic::ProbeChange change = render_time_holders_.release(viewport);
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"GubbinsProbes: a viewport's render time was released more often than it was acquired.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		set_measure_render_time(viewport, false);
		++revision_;
	}
}

godot::Ref<GubbinsCensus> GubbinsProbes::acquire_census() {
	if (census_holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		census_->start();
		++revision_;
	}
	return census_;
}

void GubbinsProbes::release_census() {
	const logic::ProbeChange change = census_holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"GubbinsProbes: the census was released more often than it was acquired.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		census_->stop();
		++revision_;
	}
}

bool GubbinsProbes::is_render_time_on(const godot::RID &viewport) const {
	return render_time_holders_.on(viewport);
}
int64_t GubbinsProbes::get_render_time_viewport_count() const {
	return static_cast<int64_t>(render_time_holders_.keys_on());
}

bool GubbinsProbes::is_any_on() const {
	return sampler_holders_.on() || render_time_holders_.keys_on() > 0 || census_holders_.on();
}

} // namespace gubbins
