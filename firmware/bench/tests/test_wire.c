#include <assert.h>
#include "wire.h"

int main(void)
{
    assert(checksum("123456789") == 0x29b1);
    char frame[BG_FRAME_MAX];
    uint32_t seq;
    size_t n = pack(frame, '?', 0x102030ef, "status");
    assert(n == 22 && frame[n - 1] == '\n');
    frame[n - 1] = 0;
    assert(!unpack(frame, '!', &seq));
    for (size_t i = 0; i < n - 1; i++) {
        char copy[BG_FRAME_MAX];
        strcpy(copy, frame);
        copy[i] ^= 1;
        assert(!unpack(copy, '?', &seq));
    }
    assert(!strcmp(unpack(frame, '?', &seq), "status"));
    assert(seq == 0x102030ef);

    char body[BODY_MAX + 1];
    memset(body, 'a', BODY_MAX);
    body[BODY_MAX] = 0;
    assert(!pack(frame, '!', 0, body));
    body[BODY_MAX - 1] = 0;
    n = pack(frame, '!', 0xffffffff, body);
    assert(n == BG_FRAME_MAX - 1);
    frame[n - 1] = 0;
    assert(!strcmp(unpack(frame, '!', &seq), body));
    assert(seq == 0xffffffff);
    assert(!pack(frame, '?', 1, "status\nwrite"));
    assert(!pack(frame, '?', 1, "status*"));
    char truncated[] = "?0000";
    assert(!unpack(truncated, '?', &seq));

    uint8_t all[256], decoded[256];
    char hex[513];
    for (int i = 0; i < 256; ++i) all[i] = i;
    hex_encode(hex, all, sizeof(all));
    assert(hex_decode(decoded, hex, sizeof(decoded)));
    assert(!memcmp(all, decoded, sizeof(all)));
    assert(!hex_decode(decoded, "z0", 1));
    assert(!hex_decode(decoded, "0", 1));
    puts("wire tests passed");
}
