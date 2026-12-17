from pathlib import Path
import runpy
import unreal

helpers = runpy.run_path(str(Path(__file__).with_name("Apply-LunarReference.py")))
node = helpers["node"]
shader = helpers["shader"]
output = helpers["output"]

CODE = """
float3 n = normalize(GeoNormal);
float3 p = (Position - Center) * 0.002;
float3 axes = pow(abs(n), 5.0);
axes /= max(0.001, axes.x + axes.y + axes.z);
float3 stone = Texture2DSample(Stone, StoneSampler, p.yz).rgb * axes.x
             + Texture2DSample(Stone, StoneSampler, p.xz).rgb * axes.y
             + Texture2DSample(Stone, StoneSampler, p.xy).rgb * axes.z;
float3 soil = Texture2DSample(Soil, SoilSampler, p.yz * 1.6).rgb * axes.x
            + Texture2DSample(Soil, SoilSampler, p.xz * 1.6).rgb * axes.y
            + Texture2DSample(Soil, SoilSampler, p.xy * 1.6).rgb * axes.z;
float3 sand = Texture2DSample(Sand, SandSampler, p.yz * 2.3).rgb * axes.x
            + Texture2DSample(Sand, SandSampler, p.xz * 2.3).rgb * axes.y
            + Texture2DSample(Sand, SandSampler, p.xy * 2.3).rgb * axes.z;
float3 radial = normalize(p);
float slope = saturate(1.0 - dot(n,radial));
float field = sin(p.x * 0.63 + sin(p.z * 1.7)) * cos(p.y * 0.74 - p.z * 0.54);
float3 w = Masks.rgb;
float total = w.x + w.y + w.z;
if (total > 1.1 || total < 0.9) w = float3(0,0,1);
float roadNoise = dot(sand, float3(0.299,0.587,0.114)) - 0.5;
float road = smoothstep(0.25,0.9,w.y + roadNoise * 0.08);
float rock = saturate(w.x + smoothstep(0.01,0.12,slope) * 0.82 + smoothstep(0.22,0.85,field)*0.55) * (1.0 - road);
float dust = saturate(w.y + smoothstep(0.25,0.9,-field)*0.55) * (1.0 - rock);
float2 dx = Texture2DSample(Detail, DetailSampler, p.yz).rg * 2.0 - 1.0;
float2 dy = Texture2DSample(Detail, DetailSampler, p.xz).rg * 2.0 - 1.0;
float2 dz = Texture2DSample(Detail, DetailSampler, p.xy).rg * 2.0 - 1.0;
float3 bump = float3(0,dx) * axes.x + float3(dy.x,0,dy.y) * axes.y + float3(dz,0) * axes.z;
GroundNormal = normalize(n + (bump - dot(bump,n)*n) * (0.28 + rock * 0.62) * (1.0 - road * 0.9));
GroundRoughness = lerp(0.89 - 0.18 * rock + 0.06 * dust, 0.94, road);
float3 color = lerp(lerp(soil,stone,rock),sand,dust);
float3 shadedColor = lerp(color,dot(color,float3(0.299,0.587,0.114)).xxx,0.48) * (0.9 + 0.1 * field);
float3 packedSand = sand * float3(1.16,1.08,0.88) * 3.0;
return lerp(shadedColor,packedSand,road);
"""


def create_terrain():
    prop = unreal.MaterialProperty
    material, create = helpers["new_material"]("M_AsteroidRegolith", prop.MP_BASE_COLOR)
    if not create:
        return material
    material.set_editor_property("tangent_space_normal", False)
    vertex = node(material, unreal.MaterialExpressionVertexNormalWS, -1120, -460)
    normal = node(material, unreal.MaterialExpressionVertexInterpolator, -850, -460)
    helpers["connect"](vertex, "", normal, "")
    sources = [
        ("GeoNormal", normal, ""),
        ("Position", node(material, unreal.MaterialExpressionWorldPosition, -850, -290), ""),
        ("Center", node(material, unreal.MaterialExpressionActorPositionWS, -850, -115), ""),
        ("Masks", node(material, unreal.MaterialExpressionVertexColor, -850, 50), ""),
    ]
    layers = [("Stone", "Bedrock"), ("Soil", "Soil"), ("Sand", "Graysand"), ("Detail", "Bedrock")]
    for index, (key, layer) in enumerate(layers):
        suffix = "normal" if key == "Detail" else "basecolor"
        texture = unreal.load_asset(f"/Game/ModularSciFi/Textures/{layer}/T_{layer}_{suffix}")
        if not texture:
            raise RuntimeError(f"Missing {layer} {suffix}")
        types = unreal.MaterialSamplerType
        sampler = types.SAMPLERTYPE_NORMAL if key == "Detail" else types.SAMPLERTYPE_COLOR
        tex = node(material, unreal.MaterialExpressionTextureObject, -850, 320 + index * 205,
                   texture=texture, sampler_type=sampler)
        sources.append((key, tex, ""))
    outputs = [("GroundNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3),
               ("GroundRoughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1)]
    main = shader(material, CODE, sources, outputs)
    output(main, "", prop.MP_BASE_COLOR)
    output(main, "GroundNormal", prop.MP_NORMAL)
    output(main, "GroundRoughness", prop.MP_ROUGHNESS)
    helpers["finish_material"](material)
    return material


if __name__ == "__main__":
    unreal.log(create_terrain().get_path_name())
