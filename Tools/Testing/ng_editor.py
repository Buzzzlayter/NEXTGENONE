"""Local UE MCP client for NEXTGENONE. Only fixed editor operations are exposed."""
import json
from urllib.request import Request, build_opener, ProxyHandler

APP = "EditorToolset.EditorAppToolset"
PYTHON = "editor_toolset.toolsets.python_scripting.PythonScriptingTools"


class Editor:
    def __init__(self):
        self.http = build_opener(ProxyHandler({}))
        self.headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
        self.seq = 0
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "ng", "version": "1"}})
        self.rpc("notifications/initialized", {}, notify=True)

    def rpc(self, method, params, notify=False):
        self.seq += 1
        data = {"jsonrpc": "2.0", "method": method, "params": params}
        if not notify:
            data["id"] = self.seq
        req = Request("http://127.0.0.1:8000/mcp", json.dumps(data).encode(), self.headers)
        with self.http.open(req, timeout=5 if method == "initialize" else 60) as res:
            if res.headers.get("Mcp-Session-Id"):
                self.headers["Mcp-Session-Id"] = res.headers["Mcp-Session-Id"]
            if notify:
                return
            if res.headers.get_content_type() == "text/event-stream":
                for line in res:
                    if line.startswith(b"data:"):
                        msg = json.loads(line[5:])
                        if msg.get("id") == self.seq:
                            break
                else:
                    raise RuntimeError("MCP closed without a response")
            else:
                msg = json.load(res)
        if "error" in msg:
            raise RuntimeError(msg["error"])
        return msg["result"]

    def call(self, name, args=None, toolset=APP):
        result = self.rpc("tools/call", {"name": "call_tool", "arguments": {
            "toolset_name": toolset, "tool_name": name, "arguments": args or {}}})
        if result.get("isError"):
            raise RuntimeError(str(result["content"])[:1200])
        return result["content"]

    def execute(self, script):
        data = self.call("execute_python", {"script": {"content": script, "language": "Python"}}, PYTHON)
        return json.loads(data[0]["text"])["returnValue"]

    def inspect(self):
        state = json.loads(self.execute("""
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
bodies = []
for a in actors:
    if isinstance(a, unreal.NGPlayableAsteroid):
        get = a.get_editor_property
        meshes = [c.static_mesh for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh]
        bodies.append(dict(name=a.get_actor_label(), gravity=bool(get('gravity_source')),
            scale=get('surface_gravity_scale'), falloff=get('gravity_falloff_distance'),
            nanite=sorted({m.get_name() for m in meshes if m.has_valid_nanite_data()})))
dict(project=unreal.Paths.convert_relative_path_to_full(unreal.Paths.get_project_file_path()),
     level=world.get_path_name().split('.')[0], actors=len(actors), asteroids=bodies,
     dirty_maps=len(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()))
"""))
        state["pie"] = self.playing()
        return state

    def playing(self):
        return json.loads(self.call("IsPIERunning")[0]["text"])["returnValue"]

    def players(self):
        return json.loads(self.execute("""
samples = []
for world in unreal.EditorLevelLibrary.get_pie_worlds(False):
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if not pawn:
        continue
    movement = pawn.get_component_by_class(unreal.CharacterMovementComponent)
    if not movement:
        continue
    def xyz(v):
        return [v.x, v.y, v.z]
    samples.append(dict(world=world.get_path_name(), pawn=pawn.get_name(), authority=pawn.has_authority(),
        position=xyz(pawn.get_actor_location()), gravity=xyz(movement.get_gravity_direction()),
        grounded=movement.is_moving_on_ground(),
        centers=[xyz(a.get_actor_location()) for a in unreal.GameplayStatics.get_all_actors_of_class(
            world, unreal.NGPlayableAsteroid)]))
samples
"""))

    def move_to_equator(self):
        return json.loads(self.execute("""
targets = []
for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pawn and pawn.has_authority():
        bodies = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.NGPlayableAsteroid)
        if len(bodies) == 1:
            targets.append((pawn, bodies[0]))
if len(targets) != 1:
    raise RuntimeError("Expected one authoritative pawn and one asteroid in PIE")
pawn, body = targets[0]
get = body.get_editor_property
radius = abs(get('radii').x) * (1 + get('relief'))
offset = min(800.0, get('gravity_falloff_distance') * 0.4)
transform = body.get_actor_transform()
point = transform.transform_location(unreal.Vector(radius, 0, 0))
direction = point - body.get_actor_location()
target = point + direction * (offset / direction.length())
pawn.set_actor_location(target, False, True)
dict(target=[target.x, target.y, target.z], world=pawn.get_world().get_path_name())
"""))
