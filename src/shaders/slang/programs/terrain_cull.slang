
struct SectionRecord
{
    float minX;
    float minY;
    float minZ;
    uint first;
    float maxX;
    float maxY;
    float maxZ;
    uint bucket;
    uint faces[7];
    uint flags;
    int chunkX;
    int chunkZ;
    uint caveSlot;
    uint caveBit;
};

struct CullParams
{
    float4 planes[6];
    float4 camera;
    float4 clipRow[4];
    uint recordCount;
    int cullRadius;
    int cameraChunkX;
    int cameraChunkZ;
    uint hizLevels;
    uint depthWidth;
    uint depthHeight;
    uint options;
    uint4 hizOffsets[4];
};

[[vk::binding(0, 0)]] StructuredBuffer<SectionRecord> records : register(t0, space0);
[[vk::binding(1, 0)]] StructuredBuffer<uint2> buckets : register(t1, space0);
[[vk::binding(2, 0)]] StructuredBuffer<uint> caveBits : register(t2, space0);
[[vk::binding(3, 0)]] RWStructuredBuffer<uint> visibility : register(u3, space0);
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> commandsEarly : register(u4, space0);
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> commandsLate : register(u5, space0);
[[vk::binding(6, 0)]] RWStructuredBuffer<Atomic<uint>> counts : register(u6, space0);
[[vk::binding(7, 0)]] RWStructuredBuffer<float> hiz : register(u7, space0);
[[vk::binding(8, 0)]] ConstantBuffer<CullParams> params : register(b8, space0);
[[vk::binding(10, 0)]] RWStructuredBuffer<uint> commandsShadow : register(u10, space0);

struct PushData
{
    uint mode;
    uint bucketCount;
    uint hizValid;
    uint chunkCount;
    uint sliceFirst;
    uint sliceEnd;
    uint pad0;
    uint pad1;
    float4 shadowPlanes[6];
};
[[vk::push_constant]] ConstantBuffer<PushData> push : register(b0, space15);

static const uint kFlagLod = 1u;
static const uint kOptFaces = 1u;
static const uint kOptCave = 2u;
static const uint kOptHiz = 4u;
static const uint kOptLocalIndices = 8u;
static const uint kOptNearFirst = 16u;
static const uint kOptReuseCoarse = 32u;
// Only the ordinary early compute dispatch uses these transient markers.
// A completed late pass normalizes history back to zero or one.
static const uint kEarlyAccepted = 2u;
static const uint kEarlyRejected = 3u;
static const uint kLocalIndexCount = 98298u;

bool insideFrustum(SectionRecord r)
{
    for (uint i = 0; i < 6; i++)
    {
        float4 p = params.planes[i];
        float x = p.x >= 0.0f ? r.maxX : r.minX;
        float y = p.y >= 0.0f ? r.maxY : r.minY;
        float z = p.z >= 0.0f ? r.maxZ : r.minZ;
        if (p.x * x + p.y * y + p.z * z + p.w < 0.0f)
            return false;
    }
    return true;
}

bool survivesCoarse(SectionRecord r)
{
    if (r.bucket == 0xFFFFFFFFu)
        return false;
    if ((r.flags & kFlagLod) == 0u && params.cullRadius > 0)
    {
        int dx = r.chunkX - params.cameraChunkX;
        int dz = r.chunkZ - params.cameraChunkZ;
        // Same rounded footprint as ChunkTrackingView.isInViewDistance in Java 26.3.
        int reach = params.cullRadius;
        dx = max(0, abs(dx) - 1);
        dz = max(0, abs(dz) - 1);
        if (dx >= reach || dz >= reach || dx * dx + dz * dz >= reach * reach)
            return false;
    }
    if ((params.options & kOptCave) != 0u && r.caveSlot != 0xFFFFFFFFu && r.caveBit < 32u)
    {
        if ((caveBits[r.caveSlot] & (1u << r.caveBit)) == 0u)
            return false;
    }
    return insideFrustum(r);
}

float4 toClip(float3 p)
{
    float4 v = float4(p, 1.0f);
    return float4(dot(params.clipRow[0], v), dot(params.clipRow[1], v), dot(params.clipRow[2], v),
                  dot(params.clipRow[3], v));
}

bool occluded(SectionRecord r)
{
    float3 c = params.camera.xyz;
    if (c.x >= r.minX && c.x <= r.maxX && c.y >= r.minY && c.y <= r.maxY && c.z >= r.minZ && c.z <= r.maxZ)
        return false;
    float2 lo = float2(1.0f, 1.0f);
    float2 hi = float2(0.0f, 0.0f);
    float nearest = 0.0f;
    for (uint i = 0; i < 8; i++)
    {
        float3 p = float3((i & 1u) != 0u ? r.maxX : r.minX, (i & 2u) != 0u ? r.maxY : r.minY,
                          (i & 4u) != 0u ? r.maxZ : r.minZ);
        float4 clip = toClip(p);
        if (clip.w <= 1e-3f)
            return false;
        float3 ndc = clip.xyz / clip.w;
        float2 uv = float2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);
        lo = min(lo, uv);
        hi = max(hi, uv);
        nearest = max(nearest, ndc.z);
    }
    if (hi.x < 0.0f || hi.y < 0.0f || lo.x > 1.0f || lo.y > 1.0f)
        return false;
    lo = saturate(lo);
    hi = saturate(hi);
    float2 size = float2(float(params.depthWidth), float(params.depthHeight));
    int2 p0 = max(int2(lo * size) - 1, int2(0, 0));
    int2 p1 = min(int2(hi * size) + 1, int2(params.depthWidth, params.depthHeight) - 1);
    int extent = max(p1.x - p0.x, p1.y - p0.y) + 1;
    // Smallest mip whose footprint covers the rectangle, capped by the
    // actual pyramid. firstbithigh is defined for the positive argument.
    uint level = min(uint(firstbithigh(uint(max(extent - 1, 1)))), params.hizLevels - 1u);
    int shift = int(level) + 1;
    uint w = ((params.depthWidth - 1u) >> shift) + 1u;
    uint h = ((params.depthHeight - 1u) >> shift) + 1u;
    int x0 = min(p0.x >> shift, int(w) - 1);
    int y0 = min(p0.y >> shift, int(h) - 1);
    int x1 = min(p1.x >> shift, int(w) - 1);
    int y1 = min(p1.y >> shift, int(h) - 1);
    // The old min reduction read every sample, even if the first already
    // proved the box potentially visible. Preserve the strict reversed-Z
    // comparison and err on the visible side for non-finite depth values.
    if (!(nearest < 1.0f)) return false;
    uint at = params.hizOffsets[level >> 2][level & 3u] + uint(y0) * w + uint(x0);
    // At the selected mip a projected rectangle normally touches one or
    // two texels on each axis. Keep each access conditional at odd edges.
    if (x1 - x0 <= 1 && y1 - y0 <= 1)
    {
        if (!(nearest < hiz[at])) return false;
        if (x1 != x0)
            if (!(nearest < hiz[at + 1u])) return false;
        if (y1 == y0) return true;
        at += w;
        if (!(nearest < hiz[at])) return false;
        if (x1 != x0)
            if (!(nearest < hiz[at + 1u])) return false;
        return true;
    }
    // A capped pyramid may leave a larger footprint. Cover it completely.
    for (int y = y0; y <= y1; ++y)
    {
        for (int x = x0; x <= x1; ++x)
            if (!(nearest < hiz[at + uint(x - x0)])) return false;
        at += w;
    }
    return true;
}

uint visibleFaces(SectionRecord r)
{
    if ((params.options & kOptFaces) == 0u)
        return 0x7Fu;
    float3 c = params.camera.xyz;
    float m = params.camera.w;
    uint mask = 1u << 3;
    if (c.x > r.minX - m)
        mask |= 1u << 0;
    if (c.y > r.minY - m)
        mask |= 1u << 1;
    if (c.z > r.minZ - m)
        mask |= 1u << 2;
    if (c.z < r.maxZ + m)
        mask |= 1u << 4;
    if (c.y < r.maxY + m)
        mask |= 1u << 5;
    if (c.x < r.maxX + m)
        mask |= 1u << 6;
    return mask;
}

bool reserveCommands(SectionRecord r, bool late, uint needed, out uint at)
{
    uint2 b = buckets[r.bucket];
    bool isNear = false;
    if ((params.options & kOptNearFirst) != 0u && (r.bucket % 3u) == 0u && !late)
    {
        float3 camera = params.camera.xyz;
        float3 delta = max(max(float3(r.minX, r.minY, r.minZ) - camera,
                               camera - float3(r.maxX, r.maxY, r.maxZ)), float3(0.0, 0.0, 0.0));
        isNear = dot(delta, delta) <= 1600.0f;
    }
    uint base = b.x + (isNear ? push.pad0 : 0u);
    uint slot = counts[(isNear ? 3u * push.bucketCount : late ? push.bucketCount : 0u) + r.bucket].add(needed);
    at = base + slot;
    return slot <= b.y && needed <= b.y - slot;
}

void writeCommand(uint at, uint first, uint count, bool local, bool late)
{
    at *= 5u;
    uint firstIndex = local ? 0u : first;
    uint vertexBase = local ? (first / 6u) * 4u : 0u;
    if (late)
    {
        commandsLate[at + 0] = count;
        commandsLate[at + 1] = 1u;
        commandsLate[at + 2] = firstIndex;
        commandsLate[at + 3] = vertexBase;
        commandsLate[at + 4] = 0u;
    }
    else
    {
        commandsEarly[at + 0] = count;
        commandsEarly[at + 1] = 1u;
        commandsEarly[at + 2] = firstIndex;
        commandsEarly[at + 3] = vertexBase;
        commandsEarly[at + 4] = 0u;
    }
}

void emit(SectionRecord r, bool late)
{
    uint mask = visibleFaces(r);
    uint total = r.flags >> 8;
    uint occupied = (r.flags >> 1) & 0x7Fu;
    uint visible = occupied & mask;
    if (total != 0u && visible == 0u)
        return;
    bool local = (params.options & kOptLocalIndices) != 0u;
    // A completely visible section normally fits a single draw.
    if (total != 0u && visible == occupied && (!local || total <= kLocalIndexCount))
    {
        uint at;
        if (reserveCommands(r, late, 1u, at))
            writeCommand(at, r.first, total, local, late);
        return;
    }

    // Count runs before reserving the contiguous command range. An empty
    // group never splits a run. Adding a bit just after each visible group
    // carries across consecutive empty bits until the next occupied group.
    uint needed = 0u;
    if (total != 0u && (!local || total <= kLocalIndexCount))
    {
        uint empty = 0x7fu ^ occupied;
        uint filled = visible | (empty & ~(empty + (visible << 1u)));
        needed = countbits(filled & ~(filled << 1u));
    }
    else
    {
        // Legacy records lack a certified mask. Large local runs may also
        // need more than one draw to stay inside the shared index buffer.
        uint length = 0u;
        [unroll] for (uint g = 0u; g < 7u; ++g)
        {
            uint n = r.faces[g];
            if ((mask & (1u << g)) != 0u)
                length += n;
            else if (n != 0u)
            {
                needed += local ? (length + kLocalIndexCount - 1u) / kLocalIndexCount : uint(length != 0u);
                length = 0u;
            }
        }
        needed += local ? (length + kLocalIndexCount - 1u) / kLocalIndexCount : uint(length != 0u);
    }
    uint at;
    if (needed == 0u || !reserveCommands(r, late, needed, at))
        return;

    // Stream each run directly. A sentinel closes the last one without
    // per-thread arrays of start offsets and lengths.
    uint offset = r.first;
    uint remaining = 0u;
    for (uint g = 0u; g <= 7u; ++g)
    {
        uint n = g < 7u ? r.faces[min(g, 6u)] : 0u;
        if (g < 7u && (mask & (1u << g)) != 0u)
            remaining += n;
        else if (n != 0u || g == 7u)
        {
            while (remaining != 0u)
            {
                uint count = local ? min(remaining, kLocalIndexCount) : remaining;
                writeCommand(at++, offset - remaining, count, local, late);
                remaining -= count;
            }
        }
        offset += n;
    }
}

bool insideShadow(SectionRecord r)
{
    for (uint i = 0; i < 6; i++)
    {
        float4 p = push.shadowPlanes[i];
        float x = p.x >= 0.0f ? r.maxX : r.minX;
        float y = p.y >= 0.0f ? r.maxY : r.minY;
        float z = p.z >= 0.0f ? r.maxZ : r.minZ;
        if (p.x * x + p.y * y + p.z * z + p.w < 0.0f)
            return false;
    }
    return true;
}

void emitShadow(SectionRecord r)
{
    uint total = r.flags >> 8;
    if (total == 0u)
        for (uint g = 0; g < 7; g++)
            total += r.faces[g];
    if (total == 0u)
        return;
    bool local = (params.options & kOptLocalIndices) != 0u;
    uint needed = local ? (total + kLocalIndexCount - 1u) / kLocalIndexCount : 1u;
    uint2 b = buckets[r.bucket];
    uint slot = counts[push.bucketCount * 2u + r.bucket].add(needed);
    if (slot + needed > b.y)
        return;
    uint first = r.first;
    do
    {
        uint count = local ? min(total, kLocalIndexCount) : total;
        uint at = (b.x + slot++) * 5u;
        commandsShadow[at + 0] = count;
        commandsShadow[at + 1] = 1u;
        commandsShadow[at + 2] = local ? 0u : first;
        commandsShadow[at + 3] = local ? (first / 6u) * 4u : 0u;
        commandsShadow[at + 4] = 0u;
        total -= count;
        first += count;
    } while (total != 0u);
}

[numthreads(64, 1, 1)]
void csMain(uint3 id : SV_DispatchThreadID)
{
    uint i = id.x;
    if (push.mode == 3u)
    {
        i += push.sliceFirst;
        if (i >= push.sliceEnd || i >= params.recordCount)
            return;
        SectionRecord sr = records[i];
        if (sr.bucket != 0xFFFFFFFFu && insideShadow(sr))
            emitShadow(sr);
        return;
    }
    if (i >= params.recordCount)
        return;
    // The early occlusion pass only emits previously visible sections.
    // Read the compact history first, before fetching an 80-byte record
    // or testing its radius, cave visibility and frustum.
    if (push.mode == 1u && visibility[i] == 0u)
        return;
    bool reuseCoarse = (params.options & kOptReuseCoarse) != 0u;
    uint was = 0u;
    if (push.mode == 2u && reuseCoarse)
    {
        was = visibility[i];
        // The same frame's early dispatch already rejected this record.
        // Neither the record nor its cave/frustum data needs to be read again.
        if (was == kEarlyRejected)
        {
            visibility[i] = 0u;
            return;
        }
    }
    SectionRecord r = records[i];
    bool alive = true;
    if (!(push.mode == 2u && reuseCoarse && was == kEarlyAccepted))
        alive = survivesCoarse(r);
    if (push.mode == 0u || push.mode == 1u)
    {
        if (push.mode == 1u && reuseCoarse)
            visibility[i] = alive ? kEarlyAccepted : kEarlyRejected;
        if (alive)
            emit(r, false);
        return;
    }
    if (!alive)
    {
        visibility[i] = 0u;
        return;
    }
    bool seen = (params.options & kOptHiz) == 0u || push.hizValid == 0u || !occluded(r);
    if (!reuseCoarse)
        was = visibility[i];
    visibility[i] = seen ? 1u : 0u;
    if (seen && was == 0u)
        emit(r, true);
}
