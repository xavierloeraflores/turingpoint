// Direction-space sky projected onto two drifting cloud layers. No panorama seam at the poles.
struct CloudNoise
{
    float hash(float2 p)
    {
        float3 a = frac(p.xyx * float3(.1031, .1030, .0973));
        a += dot(a, a.yzx + 33.33);
        return frac((a.x + a.y) * a.z);
    }
    float value(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f*f*(3-2*f);
        return lerp(lerp(hash(i), hash(i+float2(1,0)), f.x),
                    lerp(hash(i+float2(0,1)), hash(i+1), f.x), f.y);
    }
    float field(float2 p)
    {
        float result = 0, weight = .52;
        [unroll] for (int i = 0; i < 5; ++i)
        {
            result += value(p) * weight;
            p = float2(1.64*p.x - 1.18*p.y, 1.18*p.x + 1.64*p.y) + 7.13;
            weight *= .5;
        }
        return result;
    }
};
CloudNoise n;
float3 ray = -normalize(ViewRay);
float altitude = saturate(ray.z);
float3 sky = lerp(Horizon, Zenith, pow(altitude, .57));
float2 p = 2.8 * ray.xy / (.19 + altitude);
p.x /= Stretch;
p += Clock * Speed * float2(-1, -.18);
float density = n.field(p + .55 * n.value(p*.59));
float cloud = smoothstep(.95 - Coverage * .82, 1.12 - Coverage * .82, density);
float relief = saturate(.55 + 2.9 * (n.field(p + normalize(SunDir).xy*.19) - density));
float veil = smoothstep(.46, .75, n.field(p*float2(.9, 4.0) + float2(21, Clock*Speed*.32)));
float aboveHorizon = smoothstep(-.06, .10, ray.z);
float sun = saturate(dot(ray, normalize(SunDir)));
sky += (pow(sun, 48)*.55 + smoothstep(.99983, .99996, sun)*7) * float3(1,.84,.57) * (1-Coverage);
sky = lerp(sky, Cloud, veil * .25 * aboveHorizon);
sky = lerp(sky, Cloud * (.55 + relief*.7), cloud * aboveHorizon);
if (Flash > 0)
{
    float2 axis = float2(cos(Bearing), sin(Bearing));
    float side = dot(ray.xy, float2(-axis.y, axis.x));
    float zig = (n.value(float2(ray.z*72, Bearing))-.5)*.035 + .09*ray.z;
    float bolt = (1 - smoothstep(.001, .004, abs(side-zig))) * step(.76, dot(ray.xy,axis));
    bolt *= smoothstep(.01,.07,ray.z) * (1-smoothstep(.20,.32,ray.z));
    sky += Flash * float3(.62,.76,1) * (.45 + cloud*1.3 + bolt*9);
}
return max(sky * Radiance, 0);
