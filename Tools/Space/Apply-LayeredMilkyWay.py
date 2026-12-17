from pathlib import Path
import runpy

import unreal


ROOT = "/Game/Space"
MATERIAL_NAME = "M_DeepSpaceCinematicLayered"
INSTANCE_NAME = "MI_DeepSpaceCinematicLayered"

LAYERS = """
struct FMilkyWayLayers
{
    float3 Tilt(float3 dir, float angle)
    {
        float s, c;
        sincos(angle, s, c);
        return float3(dir.x, c * dir.y - s * dir.z, s * dir.y + c * dir.z);
    }

    float3 DustDirection(float3 ray, float3 offset, float radius)
    {
        float3 origin = offset / max(radius, 1.0);
        origin *= rsqrt(1.0 + 5.0 * dot(origin, origin));
        float along = dot(origin, ray);
        float distance = sqrt(max(1.0 - dot(origin, origin) + along * along, 0.0)) - along;
        return normalize(origin + ray * distance);
    }

    float4 HashLattice(int4 keys)
    {
        uint4 v = asuint(keys);
        v = (v ^ (v >> 16)) * 0x7feb352du;
        v = (v ^ (v >> 15)) * 0x846ca68bu;
        v ^= v >> 16;
        return float4(v & 0x00ffffffu) * (1.0 / 16777216.0);
    }

    float Noise(float3 uv)
    {
        int3 cell = int3(floor(uv));
        float3 f = frac(uv);
        f = f * f * (3.0 - 2.0 * f);
        int key = cell.x + 8191 * cell.y + 131071 * cell.z;
        float4 lower = HashLattice(key + int4(0, 1, 8191, 8192));
        float4 upper = HashLattice(key + int4(131071, 131072, 139262, 139263));
        float2 rows = lerp(lerp(lower.xz, lower.yw, f.x), lerp(upper.xz, upper.yw, f.x), f.z);
        return lerp(rows.x, rows.y, f.y);
    }

    float3 Points(float2 uv, float footprint, float density, float3 tint)
    {
        int2 id = int2(floor(uv));
        float4 rnd = HashLattice(id.x + id.y*8191 + int4(0,3959,22193,58231));
        float2 delta = frac(uv) - (0.25 + 0.5*rnd.xy);
        float r2 = dot(delta,delta);
        float hot = pow(rnd.z,9.0);
        float variance = 0.0011 + 0.0045*hot;
        float filtered = variance + footprint*footprint*0.16;
        float core = exp2(-0.72*r2/filtered)*variance/filtered;
        float halo = exp2(-41.0*r2) * (0.029 + 0.16*hot);
        float fade = 1.0-smoothstep(0.046,0.0625,r2);
        float energy = step(rnd.w,density)*fade*(0.62+14.0*hot);
        return energy * (lerp(tint,1.0,hot*0.85)*core + tint*halo);
    }

    float3 VioletShell(float2 xy, float3 seed, float px)
    {
        float3 q = float3(xy * 3.9, 2.7) + seed;
        float2 flow = float2(Noise(q),Noise(q.zxy+17.1))-0.5;
        float3 p = q + float3(flow*0.68,flow.x-flow.y);
        float a = Noise(p*2.08)-0.5;
        float b = Noise(p.yzx*4.29 + a)-0.5;
        float c = Noise(p.zxy*8.81 + 0.8*b)-0.5;
        float d = Noise(p*18.6 + 0.64*c)-0.5;
        float f = (Noise(p.yzx*38.1 + 0.42*d)-0.5)*(1.0-smoothstep(0.55,1.55,px*149.0));
        float ripple = dot(float4(a,b,c,d),float4(0.092,0.056,0.031,0.018)) + 0.012*f;
        float2 uv = xy + 0.12*flow + float2(ripple,0.65*ripple+0.021*c);
        float2 oval = float2(uv.x+0.42*uv.y,uv.y-0.42*uv.x)*float2(0.79,1.23);
        float radius = length(oval);
        float fade = 1.0-smoothstep(0.68,1.22,radius+0.18*a);
        float2 hollow = (uv-float2(0.13,0.225))*float2(0.88,1.19);
        float rim = length(hollow) - 0.411 + ripple*0.38;
        float2 lower = (uv-float2(-0.02,-0.36))*float2(1.05,1.35);
        float fold = length(lower)-0.30+0.4*ripple;
        float lobe = abs(uv.x+0.18+0.52*uv.y+0.12*sin(uv.y*8.0)+ripple);
        float web = abs(flow.x*0.44 + ripple*1.6 + 0.042*sin(uv.y*13.0+2.0*a));
        float branch = min(abs(rim),min(abs(fold),lobe));
        float breaks = smoothstep(-0.15,0.19,a+0.50*b+0.38*c);
        float thread = exp2(-93.0*branch)*(0.12+0.88*breaks) + 0.57*exp2(-132.0*web);
        float wisps = exp2(-26.0*abs(web-0.025)) + exp2(-18.0*branch);
        float holes = smoothstep(0.18,0.51,length(hollow)+ripple);
        float mottling = exp2(2.6*a+2.35*b+2.7*c+2.2*d+1.6*f);
        float2 center = uv-float2(0.065,0.035);
        float diffuse = exp2(-5.4*dot(center,center));
        float3 gas = float3(0.182,0.119,0.64)*diffuse*(1.07+0.24*holes);
        gas += float3(0.15,0.085,0.50)*mottling*(0.105+0.23*wisps)*(0.58+holes);
        gas += float3(0.43,0.25,1.0)*thread*mottling*(0.42+0.26*holes);
        float braid = min(abs(uv.x+0.24*uv.y-0.08+0.12*a+0.06*b),abs(uv.x-0.52*uv.y+0.14+ripple));
        float split = abs(braid-0.23*abs(uv.y-0.23)+0.026*c);
        float fibers = exp2(-114.0*braid)+0.71*exp2(-130.0*split);
        gas += float3(0.52,0.31,1.0)*fibers*mottling*diffuse*(0.15+0.85*breaks);
        float belt = uv.y+0.104-0.75*uv.x*uv.x+0.105*sin(5.2*uv.x+0.2)+0.4*ripple;
        float gap = smoothstep(0.044,0.18,abs(uv.x-0.04));
        float ends = 1.0-smoothstep(0.31,0.59,abs(uv.x));
        float arc = exp2(-31.0*abs(belt))*gap*ends;
        float spur = exp2(-52.0*abs(fold))*smoothstep(0.08,0.24,-uv.y)
                   * smoothstep(0.09,0.23,abs(uv.x));
        float pink = 2.1*arc+1.32*spur+0.24*exp2(-49.0*abs(rim))*holes*breaks;
        float hot = pink*(0.23 + 0.92*mottling);
        gas += float3(1.0,0.024,0.29)*hot + float3(1.0,0.46,0.77)*hot*thread;
        gas += float3(0.62,0.065,0.48)*sqrt(arc+0.28*spur);
        return gas*fade + Points(xy*24.0+seed.xy,px*24.0,0.046,float3(0.52,0.56,1.0))*fade;
    }

    float3 Nursery(float2 xy, float2 starUV, float3 offset, float px, float starsGain)
    {
        float3 q = float3(xy*3.4,1.7) + offset;
        float2 warp = float2(Noise(q),Noise(q.zxy+12.3))-0.5;
        float3 t = q + float3(warp*0.47,0.51*(warp.x-warp.y));
        float n1 = Noise(t*2.03);
        float n2 = Noise(t.yzx*4.17 + n1);
        float n3 = Noise(t.zxy*8.51 + 0.61*n2);
        float n4 = Noise(t*17.53 + 0.47*n3);
        float n5 = Noise(t.yzx*36.7 + 0.38*n4);
        float small = lerp(0.5,n5,1.0-smoothstep(0.56,1.6,px*125.0));
        float cloud = dot(float4(n1,n2,n3,n4)-0.5,float4(0.26,0.15,0.076,0.043)) + 0.024*(small-0.5);
        float2 st = xy + 0.25*warp + cloud*float2(0.74,0.85);
        float2 cavity = (st-float2(0.18,0.22))*float2(0.90,1.08);
        float r = length(cavity) + cloud*0.39;
        float crescent = 1.0-smoothstep(-0.04,0.48,st.x+0.74*st.y);
        float dust = exp2(-5.3*abs(r-0.79));
        float front = exp2(-16.0*abs(r-0.62));
        float cold = 1.0-smoothstep(-0.69,0.07,st.x-0.76*st.y+cloud);
        float3 cobalt = lerp(float3(0.23,0.33,1.0),float3(0.46,0.85,1.0),saturate(0.6+n2-0.5));
        float3 copper = lerp(float3(0.95,0.15,0.034),float3(1.0,0.65,0.29),smoothstep(-0.16,0.12,cloud));
        float3 hue = lerp(copper,cobalt,cold);
        float3 pearl = lerp(hue,float3(1.0,0.91,0.89),0.52);
        float clumps = exp2(3.2*(n1-0.5)+2.4*(n2-0.5)+1.85*(n3-0.5)+1.4*(n4-0.5)+1.18*(small-0.5));
        float extinction = exp2(-3.2*smoothstep(0.085,0.19,cloud+0.075*(n4-0.5)));
        float threads = exp2(-92.0*abs(cloud-0.032+0.14*(r-0.71)));
        float3 dustLight = hue*(0.21*dust + 0.045)*smoothstep(0.38,0.87,r);
        dustLight += crescent*(hue*dust*1.95 + pearl*(front*1.85 + dust*threads*1.5));
        dustLight *= (0.19+0.81*clumps)*extinction;
        dustLight += float3(0.21,0.105,0.34)*cold*dust*(0.5+small);
        float2 core = starUV - float2(0.17,0.13);
        float2 crown = core - float2(-0.072,0.29);
        float compact = exp2(-165.0*dot(core,core)) + 0.46*exp2(-245.0*dot(crown,crown));
        float field = exp2(-11.0*dot(core,core)) + 0.48*exp2(-19.0*dot(crown,crown));
        float3 rose = float3(1.0,0.095,0.088);
        float3 cluster = rose*(0.065*field+0.39*compact)*(0.35+n3);
        cluster += float3(0.025,0.043,0.11)*exp2(-3.9*r*r);
        float3 points = Points(starUV*33.0+offset.xy,px*33.0,0.145+field*0.24,float3(0.28,0.51,1.0))*1.65;
        points += Points(starUV*93.0+offset.yz,px*93.0,saturate(0.018+0.58*field+compact),rose)*3.1;
        points += Points(starUV*53.0+offset.zx,px*53.0,saturate(0.16*field+compact),float3(1.0,0.66,0.47))*7.5;
        points += Points(starUV*18.0+offset.zy,px*18.0,0.049+0.34*field+0.55*compact,float3(0.48,0.64,1.0))*4.0;
        return dustLight + cluster + points*starsGain;
    }

};

FMilkyWayLayers layers;
FDeepSpaceStars stars;
float3 dir = normalize(-CameraVector);
float tilt = radians(GalaxyTilt);
float longitude = GalaxyLongitude / 360.0;
float3 gal = layers.Tilt(dir, tilt);
float radiusCm = max(1.0,DustRadiusKm)*100000.0;
float3 offset = CameraOffset*saturate(HazeParallax);
float3 farGas = layers.Tilt(layers.DustDirection(dir,offset,radiusCm*1.65),tilt);
float3 drift = layers.Tilt(layers.DustDirection(dir,offset,radiusCm*0.52),tilt);
float3 dustDir = layers.Tilt(layers.DustDirection(dir,offset,radiusCm*0.145),tilt);
float pixel = max(length(ddx(gal)), length(ddy(gal)));
float sn, cs;
sincos(longitude * 6.2831853, sn, cs);
float3 seedOffset = float3(cs, sn, sin(tilt * 3.0)) * 29.0;
float azimuth = radians(AccentLongitude);
float elevation = radians(AccentLatitude);
float3 anchor = layers.Tilt(float3(cos(azimuth)*cos(elevation),sin(azimuth)*cos(elevation),sin(elevation)),tilt);
float heading = atan2(anchor.y,anchor.x) + 0.115*sn;
float2 side = float2(cos(heading),sin(heading));
float3 axis = float3(side,0.0);
float3 across = float3(-side.y,side.x,0.0);
float3 center = normalize(-0.16*axis-across+float3(0,0,-0.09));
float3 violetPole = normalize(0.06*axis+across+float3(0,0,0.14));
float facing = dot(farGas,center);
float bulge = exp2(6.5 * (facing - 1.0));
float nucleus = exp2(42.0 * (facing - 1.0));
float coarse = layers.Noise(drift * 4.7 + seedOffset);
float knots = layers.Noise(farGas * 11.0 + seedOffset.yzx);
float latitude = farGas.z + 0.108 * (coarse - 0.5) + 0.034 * (knots - 0.5);
float width = 0.062 + 0.072 * bulge + 0.046 * coarse;
float scaleHeight = latitude / width;
float disk = exp2(-1.6 * scaleHeight * scaleHeight);
float envelope = exp2(-0.31 * scaleHeight * scaleHeight);
float band = disk;
float3 sky = 0.0;
float clearSky = 1.0-smoothstep(0.45,0.82,dot(gal,anchor));
float edge = (1.0 - smoothstep(0.40,0.60,abs(latitude))) * clearSky;
[branch] if (edge > 0.0)
{
    float3 p = drift * float3(10.0,10.0,21.0) + seedOffset;
    p.z += 2.4 * coarse + 1.3 * knots;
    p.xy += float2(knots,coarse) * 1.45;
    float a = layers.Noise(p);
    float b = layers.Noise(p.yzx * 2.17 + float3(13.4,8.7,2.1) + a);
    float c = layers.Noise(p.zxy * 4.93 + 2.1 * b);
    float d = layers.Noise(p * 10.37 + 1.7 * c);
    float e = layers.Noise(p.yzx * 23.41 + 0.8 * d);
    float detail = lerp(0.5,e,1.0-smoothstep(0.45,1.4,pixel * 390.0));
    float cloud = dot(float4(a,b,c,d),float4(0.39,0.26,0.18,0.11)) + 0.06 * detail;
    float spine = latitude + (a-0.5)*0.084 + (b-0.5)*0.038 + (c-0.5)*0.019;
    float lane = exp2(-spine*spine*1900.0);
    float veil = smoothstep(0.35,0.67,cloud + (d-0.5)*0.092);
    float trans = exp2(-MilkyWaySeparation * (lane*(0.6+3.8*veil) + 2.8*veil*envelope));
    float luminous = exp2(3.9*(knots-0.5) + 2.3*(b-0.5) + 1.9*(c-0.5) + 1.4*(d-0.5) + (detail-0.5));
    float3 blue = lerp(float3(0.34,0.46,0.78),CoolDustTint.rgb,0.25);
    float3 amber = lerp(float3(1.0,0.66,0.39),WarmDustTint.rgb,0.34);
    float3 color = lerp(blue,amber,saturate(bulge*0.92+0.38*coarse));
    color = lerp(float3(0.74,0.77,0.83),color,saturate(ColorContrast));
    float3 light = color * (0.024 * envelope + disk * (0.062 + 0.14*bulge)) * luminous;
    light += amber * (0.21*bulge*envelope + 0.52*nucleus*disk);
    light += blue * HazeIntensity * envelope * (0.08 + 0.32*cloud);
    float2 hubs = float2(dot(drift,violetPole),dot(drift,center));
    float region = smoothstep(0.85,0.96,max(hubs.x,hubs.y));
    float3 cells = gal * 570.0 + seedOffset;
    float speck = layers.Noise(cells);
    float unresolved = smoothstep(0.72,0.98,speck);
    float resolved = 1.0 - smoothstep(0.65,1.65,pixel*570.0);
    float sparkle = lerp(0.008,unresolved*unresolved,resolved);
    float3 clusters = lerp(blue, float3(1.0,0.89,0.74), 0.48 + 0.45*bulge)
        * (sparkle * 0.56*disk*luminous * StarIntensity);
    float strands = exp2(-48.0*abs(cloud-0.49 + 0.14*(knots-0.5)));
    float3 bridges = color * (0.025 + 0.30*strands) * envelope * smoothstep(0.33,0.76,coarse) * (1.0-region);
    float3 localSky = (light * 1.38 + clusters)*trans + bridges*sqrt(trans);
    float violetMask = smoothstep(0.868,0.937,hubs.x);
    [branch] if (violetMask > 0.0)
    {
        float3 right = normalize(cross(float3(0,0,1),violetPole));
        float3 up = cross(violetPole,right);
        float2 uv = float2(dot(drift,right),dot(drift,up))*3.14;
        float3 filamentsColor = layers.VioletShell(uv,seedOffset,pixel*3.14);
        localSky = lerp(localSky,filamentsColor+0.085*light*trans,violetMask);
        band *= 1.0-0.94*violetMask;
    }
    float3 east = normalize(cross(float3(0,0,1),center));
    float3 north = cross(center,east);
    float blend = smoothstep(0.873,0.959,hubs.y);
    [branch] if (blend > 0.0)
    {
        float2 xy = float2(dot(drift,east),dot(drift,north))*3.15;
        float2 starUV = float2(dot(farGas,east),dot(farGas,north))*3.15;
        float3 nursery = layers.Nursery(xy,starUV,seedOffset,pixel*3.15,StarIntensity);
        localSky = lerp(localSky,nursery,blend);
        band *= 1.0-0.8*blend;
    }
    float nearField = layers.Noise(dustDir*9.5+seedOffset.zxy);
    float streak = layers.Noise(dustDir*31.0+seedOffset+nearField*2.7);
    float fray = layers.Noise(dustDir*97.0+seedOffset.yzx+streak*1.8);
    float column = 0.56*nearField + 0.31*streak + 0.13*fray;
    float cover = saturate(envelope*1.4+region);
    float3 localPos = layers.Tilt(offset,tilt)/max(25000.0,radiusCm*0.006);
    float3 dustSample = (localPos+gal)*8.0+seedOffset;
    float closeDust = layers.Noise(dustSample);
    float wisps = layers.Noise(dustSample.zxy*3.7+closeDust*2.35);
    float dustVeil = smoothstep(0.47,0.79,0.64*closeDust+0.36*wisps);
    float opacity = cover*(smoothstep(0.43,0.79,column) + 0.38*dustVeil);
    float scatter = exp2(-58.0*abs(column-0.56))*cover*max(0.0,AccentIntensity);
    float3 foreground = lerp(blue,amber,streak)*scatter*(0.08+0.36*fray);
    sky += edge * GalaxyIntensity * (localSky*exp2(-2.2*opacity) + foreground);
    band *= lerp(1.0, trans * (0.55 + 1.35*knots), edge);
}
float starPatch = smoothstep(0.22,0.82,knots);
float density = lerp(1.0, lerp(0.45, 1.15, starPatch), saturate(StarVariation));
float glow = lerp(1.0, lerp(0.68, 1.40, starPatch), saturate(StarVariation));
float3 bright = stars.Sample(gal * 94.0 + 37.2, pixel * 94.0, 0.030 * density, 0.023, 0.067, 6.4 * glow);
float3 faint = stars.Sample(gal * 235.0 + 89.1, pixel * 235.0, (0.020 + 0.16 * band) * density, 0.035, 0.075, 0.42);
return sky + (bright + faint) * StarIntensity;
"""

PARAMETERS = {
    "Galaxy Intensity": ("GalaxyIntensity", 0.35),
    "Galaxy Tilt": ("GalaxyTilt", 32.0),
    "Galaxy Longitude": ("GalaxyLongitude", 207.0),
    "Haze Parallax": ("HazeParallax", 0.74),
    "Haze Intensity": ("HazeIntensity", 0.24),
    "Dust Radius Km": ("DustRadiusKm", 41.0),
    "Star Intensity": ("StarIntensity", 1.0),
    "Star Variation": ("StarVariation", 0.68),
    "Color Contrast": ("ColorContrast", 0.78),
    "Milky Way Separation": ("MilkyWaySeparation", 0.96),
    "Accent Intensity": ("AccentIntensity", 0.084),
    "Accent Longitude": ("AccentLongitude", 133.0),
    "Accent Latitude": ("AccentLatitude", 13.0),
}

COLORS = {
    "Cool Dust Tint": ("CoolDustTint", (0.24, 0.66, 0.74)),
    "Warm Dust Tint": ("WarmDustTint", (1.0, 0.66, 0.34)),
}


def build():
    here = Path(__file__).parent
    helper = runpy.run_path(str(here / "Apply-LunarReference.py"))
    source = runpy.run_path(str(here / "Apply-DeepSpaceSky.py"))
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = helper["new_material"](MATERIAL_NAME, slot)
    edit = unreal.MaterialEditingLibrary
    if not create:
        edit.delete_all_material_expressions(material)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("is_sky", True)
    material.set_editor_property("two_sided", True)

    node = helper["node"]
    ray = node(material, unreal.MaterialExpressionCameraVectorWS, -640, -450)
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -900, -380)
    center = node(material, unreal.MaterialExpressionObjectPositionWS, -900, -285)
    offset = node(material, unreal.MaterialExpressionSubtract, -640, -335)
    helper["connect"](camera, "", offset, "A")
    helper["connect"](center, "", offset, "B")
    inputs = [("CameraVector", ray, ""), ("CameraOffset", offset, "")]
    for index, (label, (shader_name, value)) in enumerate(PARAMETERS.items()):
        scalar = node(material, unreal.MaterialExpressionScalarParameter, -640, 45 + index * 75,
                      parameter_name=unreal.Name(label), default_value=value)
        inputs.append((shader_name, scalar, ""))
    for index, (label, (shader_name, rgb)) in enumerate(COLORS.items()):
        color = node(material, unreal.MaterialExpressionVectorParameter, -350, 45 + index * 140,
                     parameter_name=unreal.Name(label), default_value=unreal.LinearColor(*rgb, 1.0))
        inputs.append((shader_name, color, ""))
    helper["output"](helper["shader"](material, source["STAR_FUNCTIONS"] + LAYERS, inputs), "", slot)
    helper["finish_material"](material)

    assets = unreal.EditorAssetLibrary
    folder = ROOT + "/Materials"
    instance_path = f"{folder}/{INSTANCE_NAME}"
    instance = assets.load_asset(instance_path) if assets.does_asset_exist(instance_path) else None
    if instance is None:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            INSTANCE_NAME, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if instance is None:
        raise RuntimeError(f"Could not create {instance_path}.")
    edit.set_material_instance_parent(instance, material)
    helper["save"](instance)
    return instance


if __name__ == "__main__":
    unreal.log(build().get_path_name())
