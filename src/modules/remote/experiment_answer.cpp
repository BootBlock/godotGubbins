#include "modules/remote/experiment_answer.h"

#include <godot_cpp/classes/multiplayer_peer.hpp>
#include <godot_cpp/classes/offline_multiplayer_peer.hpp>
#include <godot_cpp/classes/scene_tree.hpp>

#include "core/running_tree.h"

namespace gubbins::remote {

Answer told_answer(const ExperimentTold &told) {
	Answer answer;
	answer.fields = { { "is_running", told.state == ExperimentState::KEEPS || told.state == ExperimentState::MEASURES }, { "left_s", told.left_s } };
	answer.long_text = experiment_text(told);
	return answer;
}

bool is_connected(const godot::Ref<godot::MultiplayerAPI> &api) {
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return false;
	}
	const godot::Ref<godot::MultiplayerPeer> peer = api->get_multiplayer_peer();
	return peer.is_valid() && godot::Object::cast_to<godot::OfflineMultiplayerPeer>(peer.ptr()) == nullptr &&
			peer->get_connection_status() != godot::MultiplayerPeer::CONNECTION_DISCONNECTED;
}

bool is_game_connected() {
	const godot::SceneTree *tree = running_tree();
	return tree != nullptr && is_connected(tree->get_multiplayer());
}

} // namespace gubbins::remote
