import unreal


DECAL_PATH = "/Game/ModularSciFi/Materials/OffroadDecal/MI_OffroadDecal"
DUST_PATH = "/Game/Effects/Particles/Impacts/NS_ImpactConcrete"
OUT_DIR = "/Game/Gameplay/Character"


def get_or_create_data_asset(package_dir, asset_name, asset_class):
    full_path = f"{package_dir}/{asset_name}"
    existing = unreal.load_asset(full_path)
    if existing:
        return existing
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", asset_class)
    return asset_tools.create_asset(asset_name, package_dir, asset_class, factory)


def assign_feedback_to_bp(bp_path, definition):
    bp = unreal.load_asset(bp_path)
    if not bp:
        raise RuntimeError(f"Blueprint not found: {bp_path}")
    gen_class = bp.generated_class()
    if not gen_class:
        raise RuntimeError(f"Generated class missing: {bp_path}")
    cdo = unreal.get_default_object(gen_class)
    comp = cdo.get_editor_property("footstep_feedback")
    if not comp:
        raise RuntimeError(f"FootstepFeedback component missing on CDO: {bp_path}")
    comp.set_editor_property("feedback_definition", definition)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    return bp_path


def main():
    def_class = unreal.load_class(None, "/Script/NEXTGENONE.NGFootstepFeedbackDefinition")
    if not def_class:
        raise RuntimeError("Class NGFootstepFeedbackDefinition not found. Build C++ first.")

    decal_mat = unreal.load_asset(DECAL_PATH)
    dust_fx = unreal.load_asset(DUST_PATH)

    mech_da = get_or_create_data_asset(OUT_DIR, "DA_Footstep_Mech", def_class)
    mech_da.set_editor_property("footprint_decal_material", decal_mat)
    mech_da.set_editor_property("footprint_decal_size", unreal.Vector(16.0, 26.0, 38.0))
    mech_da.set_editor_property("footprint_lifetime", 35.0)
    mech_da.set_editor_property("footprint_fade_duration", 8.0)
    mech_da.set_editor_property("min_softness_for_decal", 0.20)
    mech_da.set_editor_property("regolith_dust_fx", dust_fx)
    mech_da.set_editor_property("dust_scale", 1.35)
    mech_da.set_editor_property("min_softness_for_dust", 0.14)
    mech_da.set_editor_property("min_step_interval", 0.16)
    unreal.EditorAssetLibrary.save_loaded_asset(mech_da)

    bot_da = get_or_create_data_asset(OUT_DIR, "DA_Footstep_Bot", def_class)
    bot_da.set_editor_property("footprint_decal_material", decal_mat)
    bot_da.set_editor_property("footprint_decal_size", unreal.Vector(10.0, 11.0, 22.0))
    bot_da.set_editor_property("footprint_lifetime", 24.0)
    bot_da.set_editor_property("footprint_fade_duration", 6.0)
    bot_da.set_editor_property("min_softness_for_decal", 0.22)
    bot_da.set_editor_property("regolith_dust_fx", dust_fx)
    bot_da.set_editor_property("dust_scale", 0.75)
    bot_da.set_editor_property("min_softness_for_dust", 0.18)
    bot_da.set_editor_property("min_step_interval", 0.14)
    bot_da.set_editor_property("foot_contact_height_threshold", 14.0)
    bot_da.set_editor_property("foot_lift_height_threshold", 20.0)
    unreal.EditorAssetLibrary.save_loaded_asset(bot_da)

    updated = [
        assign_feedback_to_bp("/Game/Gameplay/AI/Characters/Mech/BP_NGBot_Mech", mech_da),
        assign_feedback_to_bp("/Game/Gameplay/AI/BP_NGBotCharacter", bot_da),
        assign_feedback_to_bp("/Game/Gameplay/BP_NextgenoneCharacter", bot_da),
    ]
    return {
        "mech_da": mech_da.get_path_name(),
        "bot_da": bot_da.get_path_name(),
        "decal": decal_mat.get_path_name() if decal_mat else None,
        "dust": dust_fx.get_path_name() if dust_fx else None,
        "updated_blueprints": updated,
    }


if __name__ == "__main__":
    print(main())
