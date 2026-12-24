// work graph version of terrain_cull.slang modes 0 and 1 (the late occlusion pass stays a compute dispatch).
// two nodes: one thread per chunk rejects whole chunks (frustum, radius), survivors launch one small grid over
// just their own section records. compiled with dxc -T lib_6_8; bindings match the compute pipeline layout so the
// graph shares its bind group, records and outputs. keep the record logic in step with terrain_cull.slang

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

struct ChunkRow
{
    uint start;
    uint count;
    int chunkX;
    int chunkZ;
    float minX;
    float minY;
    float minZ;
    uint flags;
    float maxX;
    float maxY;
    float maxZ;
    uint pad;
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

StructuredBuffer<SectionRecord> records : register(t0, space0);
StructuredBuffer<uint2> buckets : register(t1, space0);
StructuredBuffer<uint> caveBits : register(t2, space0);
RWStructuredBuffer<uint> visibility : register(u3, space0);
RWStructuredBuffer<uint> commandsEarly : register(u4, space0);
RWStructuredBuffer<uint> commandsLate : register(u5, space0);
RWStructuredBuffer<uint> counts : register(u6, space0);
RWStructuredBuffer<float> hiz : register(u7, space0);
ConstantBuffer<CullParams> params : register(b8, space0);
StructuredBuffer<ChunkRow> chunkTable : register(t9, space0);
ConstantBuffer<PushData> push : register(b0, space15);

static const uint kFlagLod = 1u;
static const uint kOptFaces = 1u;
static const uint kOptCave = 2u;
static const uint kOptLocalIndices = 8u;
static const uint kOptNearFirst = 16u;
static const uint kLocalIndexCount = 98298u;

bool boxInFrustum(float3 lo, float3 hi)
{
    for (uint i = 0; i < 6; i++)
    {
        float4 p = params.planes[i];
        float x = p.x >= 0.0f ? hi.x : lo.x;
        float y = p.y >= 0.0f ? hi.y : lo.y;
        float z = p.z >= 0.0f ? hi.z : lo.z;
        if (p.x * x + p.y * y + p.z * z + p.w < 0.0f)
            return false;
    }
    return true;
}

bool inRadius(int cx, int cz, uint flags)
{
    if ((flags & kFlagLod) != 0u || params.cullRadius <= 0)
        return true;
    int dx = cx - params.cameraChunkX;
    int dz = cz - params.cameraChunkZ;
    int reach = params.cullRadius;
    dx = max(0, abs(dx) - 1);
    dz = max(0, abs(dz) - 1);
    return dx < reach && dz < reach && dx * dx + dz * dz < reach * reach;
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

bool reserveCommands(SectionRecord r, uint needed, out uint at)
{
    uint2 b = buckets[r.bucket];
    bool isNear = false;
    if ((params.options & kOptNearFirst) != 0u && (r.bucket % 3u) == 0u)
    {
        float3 camera = params.camera.xyz;
        float3 delta = max(max(float3(r.minX, r.minY, r.minZ) - camera,
                               camera - float3(r.maxX, r.maxY, r.maxZ)), float3(0.0, 0.0, 0.0));
        isNear = dot(delta, delta) <= 1600.0f;
    }
    uint base = b.x + (isNear ? push.pad0 : 0u);
    uint slot;
    InterlockedAdd(counts[(isNear ? 3u * push.bucketCount : 0u) + r.bucket], needed, slot);
    at = base + slot;
    return slot <= b.y && needed <= b.y - slot;
}

void writeCommand(uint at, uint first, uint count, bool local)
{
    at *= 5u;
    commandsEarly[at + 0] = count;
    commandsEarly[at + 1] = 1u;
    commandsEarly[at + 2] = local ? 0u : first;
    commandsEarly[at + 3] = local ? (first / 6u) * 4u : 0u;
    commandsEarly[at + 4] = 0u;
}

void emit(SectionRecord r)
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
        if (reserveCommands(r, 1u, at))
            writeCommand(at, r.first, total, local);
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
    if (needed == 0u || !reserveCommands(r, needed, at))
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
                writeCommand(at++, offset - remaining, count, local);
                remaining -= count;
            }
        }
        offset += n;
    }
}

struct ChunkInput
{
    uint grid : SV_DispatchGrid;
    uint chunkCount;
};

struct SectionBatch
{
    uint grid : SV_DispatchGrid;
    uint first;
    uint count;
};

[Shader("node")]
[NodeIsProgramEntry]
[NodeLaunch("broadcasting")]
[NodeMaxDispatchGrid(65535, 1, 1)]
[NumThreads(64, 1, 1)]
void chunks(DispatchNodeInputRecord<ChunkInput> input, uint tid : SV_DispatchThreadID,
            [MaxRecords(64)] NodeOutput<SectionBatch> sections)
{
    bool keep = false;
    ChunkRow row = (ChunkRow)0;
    if (tid < input.Get().chunkCount)
    {
        row = chunkTable[tid];
        keep = row.count != 0u && inRadius(row.chunkX, row.chunkZ, row.flags) &&
               boxInFrustum(float3(row.minX, row.minY, row.minZ), float3(row.maxX, row.maxY, row.maxZ));
    }
    ThreadNodeOutputRecords<SectionBatch> batch = sections.GetThreadNodeOutputRecords(keep ? 1 : 0);
    if (keep)
    {
        batch.Get().grid = min((row.count + 31u) / 32u, 64u);
        batch.Get().first = row.start;
        batch.Get().count = row.count;
    }
    batch.OutputComplete();
}

[Shader("node")]
[NodeLaunch("broadcasting")]
[NodeMaxDispatchGrid(64, 1, 1)]
[NumThreads(32, 1, 1)]
void sections(DispatchNodeInputRecord<SectionBatch> input, uint tid : SV_DispatchThreadID)
{
    SectionBatch batch = input.Get();
    if (tid >= batch.count)
        return;
    uint i = batch.first + tid;
    if (push.mode == 1u && visibility[i] == 0u)
        return;
    SectionRecord r = records[i];
    if (r.bucket == 0xFFFFFFFFu)
        return;
    if ((params.options & kOptCave) != 0u && r.caveSlot != 0xFFFFFFFFu && r.caveBit < 32u &&
        (caveBits[r.caveSlot] & (1u << r.caveBit)) == 0u)
        return;
    if (!boxInFrustum(float3(r.minX, r.minY, r.minZ), float3(r.maxX, r.maxY, r.maxZ)))
        return;
    emit(r);
}
