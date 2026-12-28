#include "modules/remote/gubbins_remote.h"

#include <godot_cpp/core/class_db.hpp>

#include "core/log_listener.h"
#include "core/text.h"
#include "modules/remote/remote_link.h"

namespace gubbins {

void GubbinsRemote::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsRemote", D_METHOD("is_open"), &GubbinsRemote::is_open);
	ClassDB::bind_static_method("GubbinsRemote", D_METHOD("get_session_id"), &GubbinsRemote::get_session_id);
	ClassDB::bind_static_method("GubbinsRemote", D_METHOD("has_log_listener"), &GubbinsRemote::has_log_listener);
}

bool GubbinsRemote::is_open() {
	return remote::RemoteLink::running() != nullptr;
}

godot::String GubbinsRemote::get_session_id() {
	const remote::RemoteLink *link = remote::RemoteLink::running();
	return link == nullptr ? godot::String() : string_of(link->session_id());
}

bool GubbinsRemote::has_log_listener() {
	return LogListener::is_added();
}

} // namespace gubbins
