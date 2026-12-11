// SPDX-License-Identifier: MIT
/* The sprite pack on the host: the same file, all of it in the test binary. */
#include "chr_director.h"
#include "chr_pack_host.h"
#include "chr_raster.h"
#include "chr_room.h"

__asm__(".section .rodata\n"
        ".balign 4\n"
        ".globl xiaotai_character_pack_start\n"
        "xiaotai_character_pack_start:\n"
        ".incbin \"" XIAOTAI_CHARACTER_PACK "\"\n"
        ".globl xiaotai_character_pack_end\n"
        "xiaotai_character_pack_end:\n"
        ".previous\n");

extern const unsigned char xiaotai_character_pack_start[], xiaotai_character_pack_end[];

/* Her room, where the build has one for the page (XIAOTAI_CHARACTER_ROOM). */
#ifdef XIAOTAI_CHARACTER_ROOM
__asm__(".section .rodata\n"
        ".balign 4\n"
        ".globl xiaotai_character_room_start\n"
        "xiaotai_character_room_start:\n"
        ".incbin \"" XIAOTAI_CHARACTER_ROOM "\"\n"
        ".globl xiaotai_character_room_end\n"
        "xiaotai_character_room_end:\n"
        ".previous\n");
extern const unsigned char xiaotai_character_room_start[], xiaotai_character_room_end[];

static const uint8_t *read_room(void *ctx, unsigned reader, uint32_t at, size_t bytes)
{
    (void)ctx;
    (void)reader;
    const size_t size = (size_t)(xiaotai_character_room_end - xiaotai_character_room_start);
    return at <= size && bytes <= size - at ? xiaotai_character_room_start + at : NULL;
}

bool chr_room_carried(uint16_t width, uint16_t height) { return chr_room_open(read_room, NULL, 0, width, height); }
#else
bool chr_room_carried(uint16_t width, uint16_t height)
{
    (void)width;
    (void)height;
    return false;
}
#endif

const void *chr_host_pack(size_t *size)
{
    *size = (size_t)(xiaotai_character_pack_end - xiaotai_character_pack_start);
    return xiaotai_character_pack_start;
}

const struct chr_pack *chr_pack_carried(void)
{
    static chr_pack_t pack;
    size_t size = 0;
    const void *data = chr_host_pack(&size);
    return chr_pack_open(&pack, data, size) ? &pack : NULL;
}

void chr_pack_carried_close(void) { chr_room_close(); }

void chr_pack_carried_report(char *line, size_t capacity)
{
    (void)line;
    (void)capacity;
}
