// Depth-only prepass for opaque vv terrain. Positions come from vvTerrainClip,
// exactly as in vv_terrain_solid.
#include "compat.slang"
#include "vv_resources.slang"
#include "vv_common.slang"
#include "vv_terrain_common.slang"

struct VsIn
{
    [[vk::location(0)]] vec3 a_position : TEXCOORD0;
    [[vk::location(2)]] vec4 a_color0 : TEXCOORD2;
    [[vk::location(4)]] vec2 a_texcoord0 : TEXCOORD4;
    [[vk::location(5)]] vec4 a_texcoord1 : TEXCOORD5;
};

[shader("vertex")]
float4 vsMain(VsIn input) : SV_Position
{
    vec3 relative;
    return vvTerrainClip(input.a_position, relative);
}

[shader("fragment")]
void fsMain()
{
}
