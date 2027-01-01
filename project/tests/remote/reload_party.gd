## A game for tools/pitwall_reload_check.py: only its node Guest has a connection to other computers.
extends Node

## Keeps the file loaded, because one that nobody uses cannot load again.
const Boat := preload("res://tests/remote/reload/boat.gd")


func _ready() -> void:
	var peer := ENetMultiplayerPeer.new()
	# Nobody outside this computer reaches it, and the system gives a free port.
	peer.set_bind_ip("127.0.0.1")
	var error := peer.create_server(0, 1)
	if error != OK:
		push_error("No server: %s" % error_string(error))
		return
	var party := MultiplayerAPI.create_default_interface()
	get_tree().set_multiplayer(party, ^"/root/ReloadParty/Guest")
	party.multiplayer_peer = peer
