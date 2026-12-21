## Work that is already the engine's (not worth a rewrite): 256 bodies made on the physics server, each pulled to the
## centre and its place handed to the rendering server on every physics step. Almost every operation of the loop is a
## call into the engine, which a rewrite in any language would still make.
extends "res://diagnose/proof_scene.gd"

const BODIES := 256
const RADIUS := 0.2
const SPREAD := 8.0
const PULL := 2.0

var _bodies: Array[RID] = []
var _instances: Array[RID] = []
var _shape: RID
var _mesh: SphereMesh


func _ready() -> void:
	add_camera(Vector3(0, 4, 18), Vector3.ZERO)
	_mesh = SphereMesh.new()
	_mesh.radius = RADIUS
	_mesh.height = RADIUS * 2.0
	_shape = PhysicsServer3D.sphere_shape_create()
	PhysicsServer3D.shape_set_data(_shape, RADIUS)
	var world := get_world_3d()
	var random := RandomNumberGenerator.new()
	random.seed = 11
	for index in BODIES:
		var at := Transform3D(Basis.IDENTITY, Vector3(random.randf_range(-SPREAD, SPREAD),
				random.randf_range(-SPREAD, SPREAD), random.randf_range(-SPREAD, SPREAD)))
		var body := PhysicsServer3D.body_create()
		PhysicsServer3D.body_add_shape(body, _shape)
		PhysicsServer3D.body_set_space(body, world.space)
		# The bodies touch nothing: the scene shows the calls, not a pile.
		PhysicsServer3D.body_set_collision_layer(body, 0)
		PhysicsServer3D.body_set_collision_mask(body, 0)
		PhysicsServer3D.body_set_param(body, PhysicsServer3D.BODY_PARAM_GRAVITY_SCALE, 0.0)
		PhysicsServer3D.body_set_state(body, PhysicsServer3D.BODY_STATE_CAN_SLEEP, false)
		PhysicsServer3D.body_set_state(body, PhysicsServer3D.BODY_STATE_TRANSFORM, at)
		_bodies.append(body)
		_instances.append(RenderingServer.instance_create2(_mesh.get_rid(), world.scenario))


func _physics_process(_delta: float) -> void:
	GubbinsScope.begin(&"bodies.sync")
	GubbinsScope.elements(BODIES)
	for index in BODIES:
		var at: Transform3D = PhysicsServer3D.body_get_state(_bodies[index], PhysicsServer3D.BODY_STATE_TRANSFORM)
		PhysicsServer3D.body_apply_central_force(_bodies[index], at.origin * -PULL)
		RenderingServer.instance_set_transform(_instances[index], at)
	GubbinsScope.end()


func _exit_tree() -> void:
	super()
	for instance in _instances:
		RenderingServer.free_rid(instance)
	for body in _bodies:
		PhysicsServer3D.free_rid(body)
	if _shape.is_valid():
		PhysicsServer3D.free_rid(_shape)
	_instances.clear()
	_bodies.clear()
	_shape = RID()
