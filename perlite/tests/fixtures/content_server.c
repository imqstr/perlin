#define PERLIN_DEFINE_RUNTIME
#include "perlin.h"

void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* a = d;
    const unsigned char* b = s;
    while (n--)
        *a++ = *b++;
    return d;
}
void* memset(void* d, int c, size_t n) {
    unsigned char* a = d;
    while (n--)
        *a++ = (unsigned char)c;
    return d;
}

PERLIN_EXPORT(perlin_event) uint32_t perlin_event(uint32_t id, const unsigned char* p, uint32_t len) {
    if (id == PERLIN_EVENT_LOAD)
        perlin_subscribe(PERLIN_EVENT_MODS_LOADED);
    if (id == PERLIN_EVENT_MODS_LOADED) {
        perlin_arena a = perlin_frame();
        PerlinContentItem sword = {0};
        sword.id = perlin_cstr("sample:sword");
        sword.base = perlin_cstr("diamond_sword");
        sword.displayName = perlin_cstr("Sample Sword");
        sword.icon = perlin_cstr("diamond_sword");
        sword.durability = 2400;
        sword.attack = 12;
        perlin_content_item_register(&sword, &a);
    }
    return 0;
}
