from pathlib import Path
import runpy

import unreal


STARS = """
struct FDeepSpaceStars
{
    float Seed(float3 cell)
    {
        cell = frac(cell * 0.1031);
        cell += dot(cell, cell.yzx + 33.33);
        return frac((cell.x + cell.y) * cell.z);
    }

    float3 screenX;
    float3 screenY;

    float ScreenDistanceSq(float3 offset)
    {
        float2 pixels = float2(dot(offset,screenX),dot(offset,screenY));
        return dot(pixels,pixels);
    }

    float3 Sample(float3 ray, float frequency, float shift, float density, float gain, float time, float amount)
    {
        float3 coords = ray * frequency + shift;
        float3 cell = floor(coords);
        [branch] if (Seed(cell) < 1.0 - density) return float3(0,0,0);
        float3 jitter = float3(Seed(cell + 17.0), Seed(cell + 39.0), Seed(cell + 71.0));
        float3 center = cell + (0.32 + 0.36 * jitter) - shift;
        float distanceToShell = length(center);
        float depth = abs(distanceToShell - frequency);
        [branch] if (depth > 0.22) return float3(0,0,0);
        float3 offset = center / distanceToShell - ray;
        float d2 = ScreenDistanceSq(offset);
        float luminosity = Seed(cell + 211.0);
        float peak = smoothstep(0.90, 1.0, luminosity);
        float shell = exp2(-180.0 * depth * depth);
        float window = 1.0 - smoothstep(0.038, 0.098, dot(offset,offset) * frequency * frequency);
        float core = 1.7 * exp2(-7.5 * d2);
        float halo = 0.002 * peak * exp2(-1.35 * d2);
        float profile = (core + halo) * window * shell;
        float phase = Seed(cell + 307.0) * 6.2831853;
        float speed = lerp(0.72, 2.75, Seed(cell + 421.0));
        float wave = 0.68 * sin(time * speed + phase) + 0.32 * sin(time * speed * 1.73 - phase);
        float twinkle = exp2(wave * saturate(amount) * (0.40 + jitter.z + 0.28 * peak));
        float magnitude = 0.075 + 1.45 * pow(luminosity, 2.8) + 8.0 * pow(peak, 4.0);
        float temperature = Seed(cell + 143.0);
        float3 tint = lerp(float3(1.0, 0.63, 0.35), float3(1.0, 0.95, 0.86), smoothstep(0.02, 0.48, temperature));
        tint = lerp(tint, float3(0.54, 0.74, 1.0), smoothstep(0.57, 0.97, temperature));
        return tint * profile * magnitude * gain * twinkle;
    }

    float3 LuminousStars(float3 ray, float time, float amount)
    {
        float3 coords = ray * 16.0 + 41.7;
        float3 cell = floor(coords);
        float rank = Seed(cell + 127.0);
        [branch] if (rank < 0.88) return float3(0,0,0);
        float3 jitter = float3(Seed(cell + 61.0), Seed(cell + 19.0), Seed(cell + 83.0));
        float3 center = cell + (0.32 + 0.36 * jitter) - 41.7;
        float distanceToShell = length(center);
        float3 offset = center / distanceToShell - ray;
        float mask = (1.0 - smoothstep(0.10, 0.26, abs(distanceToShell - 16.0)))
                   * (1.0 - smoothstep(0.00012, 0.00035, dot(offset,offset)));
        [branch] if (mask <= 0.0) return float3(0,0,0);
        float d2 = ScreenDistanceSq(offset);
        float brilliance = saturate((rank - 0.88) / 0.12);
        float highlight = smoothstep(0.73, 1.0, brilliance);
        float core = (95.0 + 220.0 * highlight) * exp2(-8.9 * d2);
        float wing = rcp(1.0 + 1.25 * d2);
        float halo = (0.18 + 0.54 * highlight) * wing * wing + 0.021 * highlight * exp2(-0.14 * d2);
        float phase = Seed(cell + 251.0) * 6.2831853;
        float cycle = time * (0.72 + 1.65 * jitter.z);
        float pulse = exp2(saturate(amount) * (0.52 * sin(cycle + phase) + 0.32 * sin(cycle * 1.79 - phase)));
        float flux = 0.045 + 2.3 * pow(brilliance, 4.0);
        float3 tint = lerp(float3(1.0,0.68,0.43), float3(0.47,0.71,1.0), smoothstep(0.15,0.82,jitter.x));
        return mask * flux * pulse * (core * lerp(tint,1.0,0.42) + tint * halo);
    }
};

"""

STAR_LAYERS = """
float starTime = StarSeconds * max(0.0, TwinkleSpeed);
float3 tangentX = cross(ddy(gal), gal);
float3 tangentY = cross(gal, ddx(gal));
float invArea = rcp(max(abs(dot(ddx(gal), tangentX)), 1e-12));
stars.screenX = tangentX * invArea;
stars.screenY = tangentY * invArea;
float3 bright = stars.Sample(gal, 94.0, 37.2, 0.026 * density, 5.0 * glow, starTime, TwinkleAmount);
float3 faint = stars.Sample(gal, 235.0, 89.1, (0.024 + 0.14 * band) * density, 0.095, starTime, TwinkleAmount * 0.7);
float3 luminous = stars.LuminousStars(gal, starTime, TwinkleAmount);
return sky + (luminous + bright + faint) * StarIntensity;
"""


def install_stars(material, sky, time, helper):
    code = sky.get_editor_property("code")
    start = code.index("struct FDeepSpaceStars")
    layers = code.index("struct FMilkyWayLayers", start)
    bright = code.index("float3 bright = stars.Sample", layers)
    end = code.index("float starTime = ", layers, bright) if "float starTime = " in code[layers:bright] else bright
    pins = list(sky.get_editor_property("inputs"))
    names = {str(pin.get_editor_property("input_name")) for pin in pins}
    sources = {"StarSeconds": time}
    for i, (name, label, value) in enumerate([
        ("TwinkleAmount", "Star Twinkle Amount", 0.85),
        ("TwinkleSpeed", "Star Twinkle Speed", 1.0),
    ]):
        if name not in names:
            sources[name] = helper["node"](material, unreal.MaterialExpressionScalarParameter,
                                           -640, 1370 + 130 * i, parameter_name=label, default_value=value)
    missing = [name for name in sources if name not in names]
    for name in missing:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    if missing:
        sky.set_editor_property("inputs", pins)
        for name in missing:
            helper["connect"](sources[name], "", sky, name)
    sky.set_editor_property("code", code[:start] + STARS.lstrip() + code[layers:end] + STAR_LAYERS.lstrip())


def build():
    here = Path(__file__).parent
    edit = unreal.MaterialEditingLibrary
    assets = unreal.EditorAssetLibrary
    helper = runpy.run_path(str(here / "Apply-LunarReference.py"))
    optics = runpy.run_path(str(here / "BlackHole.py"))
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR

    def variant(prefix):
        base = "/Game/Space/Materials/" + prefix
        path = base + "AccretionSky"
        if assets.does_asset_exist(path):
            return assets.load_asset(path)
        return assets.duplicate_asset(base + "DeepSpaceCinematicLayered", path)

    material = variant("M_")
    root = edit.get_material_property_input_node(material, slot)

    def inputs(expr):
        return dict(zip(edit.get_material_expression_input_names(expr),
                        edit.get_inputs_for_material_expression(material, expr), strict=True))

    if "SkyColor" in inputs(root):
        sky = inputs(root)["SkyColor"]
        time = inputs(root)["Seconds"]
        lens = inputs(sky)["CameraVector"]
        lens.set_editor_property("code", optics["LENS"])
        root.set_editor_property("code", optics["SHADER"])
    else:
        sky = root
        ray = inputs(root)["CameraVector"]
        node = helper["node"]
        direction = node(material, unreal.MaterialExpressionVectorParameter, -1480, -960,
                         parameter_name="Hole Direction", default_value=unreal.LinearColor(-0.74, 0.61, 0.28, 1))
        shared = [("CameraVector", ray, ""), ("HoleDirection", direction, "")]
        disk = []
        for i, (name, label, value) in enumerate([
            ("HorizonSin", "Horizon Sine", 0.21), ("Intensity", "Hole Intensity", 1.0),
            ("Phase", "Disk Phase", 0.45), ("Tilt", "Disk Tilt", 0.36),
            ("Inclination", "Disk Inclination", 0.21),
        ]):
            param = node(material, unreal.MaterialExpressionScalarParameter, -1480, -750 + i * 120,
                         parameter_name=label, default_value=value)
            (shared if i < 2 else disk).append((name, param, ""))
        lens = helper["shader"](material, optics["LENS"], shared)
        lens.set_editor_property("material_expression_editor_x", -950)
        lens.set_editor_property("material_expression_editor_y", -800)
        helper["connect"](lens, "", root, "CameraVector")
        time = node(material, unreal.MaterialExpressionTime, -590, -700)
        result = helper["shader"](material, optics["SHADER"],
                                  [("SkyColor", root, "")] + shared + disk + [("Seconds", time, "")])
        result.set_editor_property("material_expression_editor_y", -950)
        helper["output"](result, "", slot)
    install_stars(material, sky, time, helper)
    helper["finish_material"](material)
    instance = variant("MI_")
    if instance.get_editor_property("parent") != material:
        edit.set_material_instance_parent(instance, material)
    edit.update_material_instance(instance)
    if instance.get_editor_property("parent") != material or not assets.save_loaded_asset(instance, False):
        raise RuntimeError("Could not save MI_AccretionSky with M_AccretionSky as its parent.")
    return instance


if __name__ == "__main__":
    unreal.log(build().get_path_name())
