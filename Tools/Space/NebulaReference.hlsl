float radiusCm = max(1.0,DustRadiusKm)*100000.0;
float3 offset = CameraOffset*saturate(HazeParallax);
float azimuth = radians(AccentLongitude);
float elevation = radians(AccentLatitude);
float3 anchor = layers.Tilt(float3(cos(azimuth)*cos(elevation),sin(azimuth)*cos(elevation),sin(elevation)),tilt);
float heading = atan2(anchor.y,anchor.x) + 0.115*sin(longitude);
float3 axis = float3(cos(heading),sin(heading),0.0);
float3 across = float3(-axis.y,axis.x,0.0);
float3 violetPole = normalize(0.06*axis+across+float3(0,0,0.14));

float3 filamentDir = layers.Tilt(layers.DustDirection(dir,offset,radiusCm*1.65),tilt);
float3 cloudDir = layers.Tilt(layers.DustDirection(dir,offset,radiusCm*2.85),tilt);
float violetMask = smoothstep(0.835,0.947,dot(filamentDir,violetPole));
float3 right = normalize(cross(float3(0,0,1),violetPole));
float3 up = cross(violetPole,right);
float2 filamentsUV = float2(dot(filamentDir,right),-dot(filamentDir,up))*1.18+0.5;
float2 cloudUV = float2(dot(cloudDir,right),-dot(cloudDir,up))*1.00+float2(0.48,0.53);
float2 filamentDx = ddx(filamentsUV), filamentDy = ddy(filamentsUV);
float2 cloudDx = ddx(cloudUV), cloudDy = ddy(cloudUV);
float3 nebula = 0.0;
[branch] if (violetMask > 0.0)
{
    float3 filaments = NebulaFilaments.SampleGrad(NebulaFilamentsSampler,filamentsUV,filamentDx,filamentDy).rgb;
    float3 clouds = NebulaClouds.SampleGrad(NebulaCloudsSampler,cloudUV,cloudDx,cloudDy).rgb;
    nebula = (filaments*float3(2.29,2.04,2.38) + clouds*float3(0.34,0.34,0.48))*violetMask;
}
