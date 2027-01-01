    float3 VioletShell(float2 xy, float3 seed, float px, float2 depthShift)
    {
        float2 uv = float2(xy.x+0.29*xy.y,xy.y-0.29*xy.x)*float2(0.86,1.15);
        float3 p = float3(uv,0.27)+seed;
        float2 flow = float2(Noise(p*3.1),Noise(p.yzx*3.6))-0.5;
        float3 q = float3(uv+0.13*flow,0.37)+seed.zxy;
        float a = Noise(q*6.7)-0.5;
        float b = Noise(q.yzx*14.3+0.52*a)-0.5;
        float c = Noise(q.zxy*29.1+0.54*b)-0.5;
        float d = Noise(q*61.7+0.37*c)-0.5;
        float e = (Noise(q.yzx*130.3+0.34*d)-0.5)*(1.0-smoothstep(0.53,1.35,px*130.3));
        float f = (Noise(q.zxy*267.1+0.31*e)-0.5)*(1.0-smoothstep(0.52,1.24,px*267.1));
        float corrugation = dot(float4(a,b,c,d),float4(0.13,0.068,0.037,0.018))+0.011*e+0.006*f;
        float grain = 0.94*c + 0.83*d + 0.68*e + 0.49*f;
        float2 shellUV = uv+0.22*flow+float2(0.63,-0.83)*corrugation;
        float dustLane = a+0.59*b+0.28*c+0.15*d+0.074*e+0.038*f;
        float shoal = smoothstep(0.08,0.44,b+0.48*c-0.64*flow.x);
        float fissures = exp2(-48.0*abs(dustLane-0.068))*shoal;
        float3 light = 0;
        float transmission = 1;
        float last = 1.0;
        float lastInner = 1.0;
        [loop] for(int i=0;i<20;i++)
        {
            float z = (float(i)-9.5)*0.103;
            float3 pos = float3(shellUV+depthShift*z,z);
            float3 field = pos+seed.yzx;
            float n = Noise(field*3.75)-0.5;
            float m = Noise(field.zxy*8.6+0.6*n)-0.5;
            float v = Noise(field.yzx*18.3+0.55*m)-0.5;
            float turbulence = 0.37*n+0.18*m+0.095*v;
            float radius = length(pos*float3(1.0,1.06,0.94));
            float wall = radius-0.685+turbulence+corrugation;
            float inner = length((pos-float3(0.08,0.11,0.02))*float3(1.1,1.18,1.0))
                        -0.472+0.74*turbulence-0.68*corrugation;
            float2 dist = float2(wall,inner);
            float2 prior = float2(last,lastInner);
            float2 width = float2(0.013,0.009)+0.62*px;
            float2 path = max(abs(dist-prior),0.000001);
            float2 shell = abs(saturate(0.5+dist/width)-saturate(0.5+prior/width))*width/path;
            last=wall;
            lastInner=inner;
            float clumps = exp2(3.9*m+3.1*v+1.85*grain+1.45*b);
            float dust = smoothstep(0.115,0.36,n+0.45*m+0.27*v+0.18*grain)
                       * (1.0-smoothstep(0.56,0.94,radius));
            float absorb = exp2(-1.14*dust);
            float3 oxygen = float3(0.285,0.159,1.0);
            float3 hydrogen = float3(1.0,0.046,0.31);
            float excite = smoothstep(-0.15,0.38,-pos.y+0.34*pos.x+0.68*m+0.29*a);
            float3 spectrum = lerp(oxygen,hydrogen,excite);
            float3 gas = oxygen*0.036*exp2(-7.3*abs(wall));
            gas += (spectrum+float3(0.12,0.09,0.23))*shell.x*0.49;
            gas += (spectrum+float3(0.15,0.055,0.22))*shell.y*1.05;
            gas += float3(0.067,0.095,0.42)*0.013*exp2(-5.4*radius*radius);
            float knot = smoothstep(0.06,0.55,m+0.52*b+0.32*grain);
            float strands = exp2(-34.0*abs(v+0.48*m+0.29*grain));
            float front = exp2(-19.0*abs(inner))*knot;
            gas += float3(1.0,0.34,0.66)*front*(0.064+1.32*strands+1.12*shell.y);
            gas += float3(0.22,0.18,0.83)*exp2(-6.3*radius*radius)*(0.021+0.052*strands);
            light += transmission*sqrt(absorb)*gas*clumps;
            transmission *= absorb;
        }
        float fade = 1.0-smoothstep(0.79,1.17,length(uv)+0.11*a);
        float3 stars = Points(xy*36.0+seed.xy,px*36.0,0.054,float3(0.56,0.63,1.0));
        stars += Points(xy*72.0+seed.yz,px*72.0,0.043,float3(0.87,0.66,0.54))*1.28;
        float3 radiance = light*1.76*exp2(-1.26*fissures);
        return (radiance+stars*lerp(0.22,1.0,transmission))*fade;
    }
