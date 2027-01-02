import unreal


SOURCE_ICON = "s:/NEXTGENONE/Content/Gameplay/Inventory/SourceIcons/T_Icon_Battery_ZnLi.jpg"
DEST_ICON_DIR = "/Game/Gameplay/Inventory/Icons"
DEST_ICON_NAME = "T_Icon_Battery_ZnLi"


def import_battery_icon():
    existing = unreal.load_asset(f"{DEST_ICON_DIR}/{DEST_ICON_NAME}")
    if not existing:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", SOURCE_ICON)
        task.set_editor_property("destination_path", DEST_ICON_DIR)
        task.set_editor_property("destination_name", DEST_ICON_NAME)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        existing = unreal.load_asset(f"{DEST_ICON_DIR}/{DEST_ICON_NAME}")

    if existing:
        existing.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        existing.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        unreal.EditorAssetLibrary.save_loaded_asset(existing)

        bat_bp = unreal.load_asset("/Game/Gameplay/Inventory/ID_Battery_ZnLi")
        if bat_bp:
            cdo = unreal.get_default_object(bat_bp.generated_class())
            cdo.set_editor_property("icon", existing)
            unreal.BlueprintEditorLibrary.compile_blueprint(bat_bp)
            unreal.EditorAssetLibrary.save_loaded_asset(bat_bp)
    return existing.get_path_name() if existing else None


def place_test_station():
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = actor_sub.get_all_level_actors() if w else []
    loaded_map = False
    if not any(isinstance(a, unreal.NGPlayableAsteroid) for a in actors):
        if level_sub.load_level("/Game/Space/L_SolarSystemPrototype"):
            loaded_map = True
            w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            actors = actor_sub.get_all_level_actors()
    if not w:
        return {"error": "No editor world open"}
    starts = [a for a in actors if a.get_class().get_name() == "PlayerStart"]
    asts = [a for a in actors if isinstance(a, unreal.NGPlayableAsteroid)]
    if not starts or not asts:
        return {"error": "Need PlayerStart and NGPlayableAsteroid in open level"}

    ps = starts[0]
    ast = asts[0]
    origin = ast.get_actor_location()
    ps_loc = ps.get_actor_location()
    up = (ps_loc - origin).normal()
    fwd = ps.get_actor_forward_vector()
    fwd = (fwd - up * fwd.dot(up)).normal()
    right = up.cross(fwd).normal()

    def snap_to_surface(world_pt):
        d = (world_pt - origin).normal()
        hit = unreal.SystemLibrary.line_trace_single(
            w, world_pt + d * 1500.0, world_pt - d * 2500.0,
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        if hit:
            r = hit.to_tuple()
            return r[4], r[6].normal()
        return world_pt, d

    # 1. Test Battery + Periodic Elements Cache (5m in front-left of PlayerStart)
    cache_label = "NG_Test_BatteryCache"
    cache = next((a for a in actors if a.get_actor_label() == cache_label), None)
    cache_pt, cache_n = snap_to_surface(ps_loc + fwd * 450.0 - right * 200.0)
    if not cache:
        cache = actor_sub.spawn_actor_from_class(unreal.NGInventoryBox, cache_pt + cache_n * 15.0)
        cache.set_actor_label(cache_label)
    else:
        cache.set_actor_location(cache_pt + cache_n * 15.0, False, True)

    cache.set_editor_property("title", unreal.Text("Test Power Cache (Zn-Li + Al/Si/Cu)"))
    crate_mesh = unreal.load_asset("/Game/ModularSciFi/StaticMeshes/HardSurfaceEnvironment/CargoContainer_1/SM_CargoContainer_1_Merged")
    if crate_mesh:
        cache.get_editor_property("mesh").set_static_mesh(crate_mesh)
        cache.set_actor_scale3d(unreal.Vector(0.45, 0.45, 0.45))

    slot_specs = [
        ("/Game/Gameplay/Inventory/ID_Battery_ZnLi", 4),
        ("/Game/Gameplay/Inventory/Resources/ID_Elem_Aluminum", 6),
        ("/Game/Gameplay/Inventory/Resources/ID_Elem_Silicon", 6),
        ("/Game/Gameplay/Inventory/Resources/ID_Elem_Copper", 4),
        ("/Game/Gameplay/Inventory/Resources/ID_Elem_Zinc", 4),
    ]
    slots = []
    for path, cnt in slot_specs:
        bp = unreal.load_asset(path)
        if bp:
            s = unreal.NGInventorySlotState()
            item_state = unreal.NGItemState()
            item_state.set_editor_property("item_class", bp.generated_class())
            item_state.set_editor_property("count", cnt)
            s.set_editor_property("item", item_state)
            slots.append(s)
    cache.set_editor_property("initial_contents", slots)

    # 2. Test Induction Transformer (5m in front-right of PlayerStart)
    tr_label = "NG_Test_InductionTransformer"
    tr = next((a for a in actors if a.get_actor_label() == tr_label), None)
    tr_pt, tr_n = snap_to_surface(ps_loc + fwd * 450.0 + right * 260.0)
    if not tr:
        tr = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, tr_pt + tr_n * 10.0)
        tr.set_actor_label(tr_label)
    else:
        tr.set_actor_location(tr_pt + tr_n * 10.0, False, True)

    tr_mesh = unreal.load_asset("/Game/ModularSciFi/StaticMeshes/HardSurfaceEnvironment/Box_1/SM_Box_1") or crate_mesh
    if tr_mesh:
        tr.static_mesh_component.set_static_mesh(tr_mesh)

    charger_cls = unreal.load_class(None, "/Script/NEXTGENONE.NGInductionChargerComponent")
    has_charger = False
    if charger_cls:
        existing_comp = tr.get_component_by_class(charger_cls)
        if not existing_comp:
            sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
            handles = sub.k2_gather_subobject_data_for_instance(tr)
            if handles:
                params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=charger_cls)
                sub.add_new_subobject(params)
                existing_comp = tr.get_component_by_class(charger_cls)
        if existing_comp:
            existing_comp.set_editor_property("charge_radius", 700.0)
            existing_comp.set_editor_property("charge_rate_per_second", 18.0)
            has_charger = True

    if loaded_map:
        level_sub.save_current_level()

    return {
        "cache": cache.get_actor_label(),
        "cache_items": len(slots),
        "transformer": tr.get_actor_label(),
        "transformer_has_induction_charger": has_charger,
    }


def main():
    return {
        "icon": import_battery_icon(),
        "test_station": place_test_station(),
    }


if __name__ == "__main__":
    print(main())
