import os
import unreal


DEFAULT_MAP = "/Game/Space/L_SolarSystemPrototype"


def main():
    map_path = os.environ.get("NG_ASTEROID_MAP", DEFAULT_MAP).strip() or DEFAULT_MAP
    actor_filter = os.environ.get("NG_ASTEROID_ACTOR", "").strip()
    no_save = os.environ.get("NG_ASTEROID_NO_SAVE", "").strip() in ("1", "true", "TRUE", "yes")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    unreal.log(f"[Bake-PlayableAsteroid] Loading map: {map_path}")
    if not level_sub.load_level(map_path):
        raise RuntimeError(f"Failed to load map: {map_path}")

    actors = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NGPlayableAsteroid)]
    if actor_filter:
        actors = [a for a in actors if actor_filter.lower() in a.get_actor_label().lower() or actor_filter.lower() in a.get_name().lower()]

    if not actors:
        raise RuntimeError(f"No ANGPlayableAsteroid actors found in {map_path} (filter='{actor_filter}')")

    baked_count = 0
    for actor in actors:
        unreal.log(f"[Bake-PlayableAsteroid] Baking {actor.get_actor_label()} ({actor.get_name()})...")
        actor.call_method("Bake")
        baked_count += 1

    if not no_save:
        unreal.log(f"[Bake-PlayableAsteroid] Saving level {map_path}...")
        if not level_sub.save_current_level():
            raise RuntimeError(f"Failed to save level: {map_path}")

    unreal.log(f"[Bake-PlayableAsteroid] Done. Baked {baked_count} asteroid(s).")


if __name__ == "__main__":
    main()
