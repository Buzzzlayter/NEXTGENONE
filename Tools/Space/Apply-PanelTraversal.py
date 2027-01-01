import unreal


MAP = "/Game/Space/L_SolarSystemPrototype"
PANEL_MESH = "/Game/ModularSciFi/StaticMeshes/HardSurfaceEnvironment/Panel_1/SM_Panel_1_Merged.SM_Panel_1_Merged"


def main(save=True):
    if unreal.EditorLevelLibrary.get_pie_worlds(True):
        raise RuntimeError("End PIE before editing panel traversal.")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world.get_path_name().split(".", 1)[0] != MAP:
        raise RuntimeError(f"Open {MAP} before applying panel traversal.")

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    panels = {
        actor.get_actor_label(False): actor
        for actor in actors
        if isinstance(actor, unreal.StaticMeshActor)
        and actor.get_component_by_class(unreal.StaticMeshComponent).static_mesh
        and actor.get_component_by_class(unreal.StaticMeshComponent).static_mesh.get_path_name() == PANEL_MESH
    }
    platform_panel = panels["SM_Panel_1_Merged4"]
    terrain_panel = panels["SM_Panel_1_Merged152"]
    component = platform_panel.get_component_by_class(unreal.StaticMeshComponent)
    slope = component.get_walkable_slope_override()
    slope_angle = slope.get_editor_property("walkable_slope_angle")
    increase = unreal.WalkableSlopeBehavior.WALKABLE_SLOPE_INCREASE
    if slope.get_editor_property("walkable_slope_behavior") != increase or slope_angle not in (50.0, 65.0):
        raise RuntimeError("The slope override on SM_Panel_1_Merged4 differs from the audited setup.")

    start = unreal.Vector(203583.198497, -919164.540039, -45753.715195)
    target = unreal.Vector(203581.061024, -919163.820358, -45795.523170)
    start_rotation = unreal.Rotator(-0.73183, 57.69502, 90.000001)
    target_rotation = unreal.Rotator(-0.73183, 57.69502, 84.000001)
    location = terrain_panel.get_actor_location()
    rotation = terrain_panel.get_actor_rotation()
    has_original_pose = (location - start).length() < 0.1 and rotation.equals(start_rotation, 0.01)
    has_adjusted_pose = (location - target).length() < 0.1 and rotation.equals(target_rotation, 0.01)
    if not (has_original_pose or has_adjusted_pose):
        raise RuntimeError("The transform on SM_Panel_1_Merged152 differs from the audited setup.")

    if slope_angle == 65.0 and has_adjusted_pose:
        return "Panel traversal settings already applied."

    with unreal.ScopedEditorTransaction("Tune panel traversal"):
        if slope_angle != 65.0:
            platform_panel.modify()
            component.modify()
            slope.set_editor_property("walkable_slope_angle", 65.0)
            component.set_walkable_slope_override(slope)
        if has_original_pose:
            terrain_panel.modify()
            terrain_panel.get_component_by_class(unreal.StaticMeshComponent).modify()
            if not terrain_panel.set_actor_location_and_rotation(target, target_rotation, False, True):
                raise RuntimeError("Couldn't adjust SM_Panel_1_Merged152.")

    if save and not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level():
        raise RuntimeError("Couldn't save the solar system map.")
    return "Panel traversal settings applied."


if __name__ == "__main__":
    unreal.log(main())
