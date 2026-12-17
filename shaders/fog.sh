// Fog shared by the world's fragment shaders: water absorption, where the view
// ray travels through water, then distance fog towards the edge of the world.
#ifndef EKRIXI_FOG_SH
#define EKRIXI_FOG_SH

// x: Y of the water surface (a very low value when there is no water to fog
//    with), yzw: camera position.
uniform vec4 u_water;
// x: horizontal distance in blocks at which the distance fog starts, y: where
// nothing but fog is left.
uniform vec4 u_fog;

// Per-channel absorption per block: red dies first, blue last.
#define WATER_ABSORPTION vec3(0.25, 0.09, 0.04)
// What the water scatters back: the colour everything fades into. Keep in
// step with Game::onRender, which clears to it while the camera is submerged.
#define WATER_DEEP_COLOR vec3(0.02, 0.12, 0.30)
// What the distance fog fades into: the sky. Keep in step with kSky in
// Game::updateWater.
#define SKY_COLOR vec3(0.529, 0.808, 0.922)

// Blocks of water on the straight line from the camera to `position`, for
// water filling everything below the plane y = u_water.x.
float waterPath(vec3 position)
{
    vec3 camera = u_water.yzw;
    float lo = min(camera.y, position.y);
    float hi = max(camera.y, position.y);
    float below = hi <= u_water.x ? 1.0
                : lo >= u_water.x ? 0.0
                : (u_water.x - lo) / (hi - lo);
    return length(position - camera) * below;
}

vec3 applyWaterFog(vec3 color, vec3 position)
{
    vec3 transmittance = exp(-waterPath(position) * WATER_ABSORPTION);
    return color * transmittance + WATER_DEEP_COLOR * (1.0 - transmittance);
}

vec3 applyFog(vec3 color, vec3 position)
{
    float away = length(position.xz - u_water.yw);
    float fog = smoothstep(u_fog.x, max(u_fog.y, u_fog.x + 0.001), away);
    return mix(applyWaterFog(color, position), SKY_COLOR, fog);
}

#endif // EKRIXI_FOG_SH
