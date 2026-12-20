"""Run in a fresh two-client PIE session on Gameplay or L_SolarSystemPrototype near the north pole.

Both players must be idle in third person. The test drives their cameras in opposite
directions and checks foot movement relative to both the mesh and the ground.
"""
import unreal


def verify_turn(ue):
    clients = []
    for world in ue.EditorLevelLibrary.get_pie_worlds(False):
        characters = ue.GameplayStatics.get_all_actors_of_class(world, ue.Character)
        local = [a for a in characters if a.get_local_role() == ue.NetRole.ROLE_AUTONOMOUS_PROXY]
        remote = [a for a in characters if a.get_local_role() == ue.NetRole.ROLE_SIMULATED_PROXY]
        if len(local) == 1 and len(remote) == 1:
            clients.append((local[0], remote[0]))
    if len(clients) != 2:
        raise RuntimeError("Expected two clients with one remote character each")

    def feet(mesh):
        return [mesh.get_socket_transform(name, ue.RelativeTransformSpace.RTS_COMPONENT).translation
                for name in ("foot_l", "foot_r")]

    for owner, proxy in clients:
        for actor in (owner, proxy):
            if actor.get_velocity().length() > 1 or actor.get_editor_property("movement_state") != ue.ALSMovementState.GROUNDED:
                raise RuntimeError("Both players must be idle and grounded")

    initial = [feet(proxy.mesh) for _, proxy in clients]
    sockets = ("foot_l", "foot_r")
    previous = [[proxy.mesh.get_socket_location(name) for name in sockets] for _, proxy in clients]
    support_path = [0., 0.]
    swing_path = [0., 0.]
    forwards = [proxy.get_actor_forward_vector() for _, proxy in clients]
    up = [proxy.get_actor_up_vector() for _, proxy in clients]
    curves = [0., 0.]
    travel = [0., 0.]
    elapsed = 0.

    def sample(dt):
        nonlocal elapsed
        elapsed += dt
        try:
            complete = True
            for index, (_, proxy) in enumerate(clients):
                mesh = proxy.mesh
                curve = mesh.get_anim_instance().get_curve_value("RotationAmount")
                curves[index] = max(curves[index], abs(curve))
                for start, current in zip(initial[index], feet(mesh)):
                    travel[index] = max(travel[index], (current - start).length())
                # With a rigid spin both feet sweep similar arcs. During a step one
                # foot should cover much less ground than the other, alternating sides.
                positions = [mesh.get_socket_location(name) for name in sockets]
                if abs(curve) > 0.1:
                    distances = []
                    for old, new in zip(previous[index], positions):
                        delta = new - old
                        tangent = delta - up[index] * up[index].dot(delta)
                        distances.append(tangent.length())
                    support_path[index] += min(distances)
                    swing_path[index] += max(distances)
                previous[index] = positions
                # The other client's camera rotates in the opposite direction.
                sign = -1 if index == 0 else 1
                cross = forwards[index].cross(proxy.get_actor_forward_vector())
                turned = sign * up[index].dot(cross) > 0.75
                stepping = swing_path[index] > 4 and support_path[index] < 0.5 * swing_path[index]
                if not (turned and stepping and curves[index] > 0.1 and travel[index] > 4 and abs(curve) < 0.01):
                    complete = False
            if complete:
                ue.log(f"ProxyTurn PASS. Support/swing paths in cm {support_path} / {swing_path}")
                ue.unregister_slate_post_tick_callback(handle)
            elif elapsed > 6:
                raise AssertionError(f"ProxyTurn timeout. Curves {curves}, support/swing paths in cm {support_path} / {swing_path}")
        except Exception:
            ue.unregister_slate_post_tick_callback(handle)
            raise

    for index, (owner, _) in enumerate(clients):
        controller = owner.get_controller()
        view = controller.get_control_rotation()
        view.yaw += 110 if index == 0 else -110
        controller.set_control_rotation(view)
    handle = ue.register_slate_post_tick_callback(sample)


verify_turn(unreal)
