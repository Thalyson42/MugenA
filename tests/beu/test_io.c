/* Host tests of the state visitor (src/beu/beu_io.c): round trip, hash, dry run, ranges, layout, byte order. */
#include "beu_io.h"
#include "beu_director.h"
#include "beu_pool.h"
#include "beu_item.h"
#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static unsigned char buf[16384], bent[16384];

static void Fill(BeuDirector *d, BeuPool *p, BeuWorld *w, BeuGear *g)
{
    int i;
    memset(d, 0, sizeof *d); memset(p, 0, sizeof *p); memset(w, 0, sizeof *w); memset(g, 0, sizeof *g);
    d->started = 1; d->section = 3; d->section_time = 120; d->level_time = 900; d->lock = 1; d->has_bound = 1;
    d->bound_x0 = -50; d->bound_x1 = 640; d->var[2] = -7; d->wave_fired[5] = 1; d->event_fired[3] = 1;
    BeuPool_Init(p, 0x2545F491u, 4, 2);
    BeuPool_AddSlot(p, 1); BeuPool_AddSlot(p, 2);
    BeuPool_Request(p, 1, 3, 10, 5, 2, 4, 0, 1.5, -2.25, 3.125);
    p->slot[1].state = BEU_SLOT_ALIVE; p->slot[1].brain.mode = BEU_AI_CIRCLE; p->slot[1].brain.strafe_dir = -1;
    p->tokens.holder[0] = 1;
    BeuWorld_Init(w, 0x1B873593u);
    BeuWorld_AddSlot(w, 0, 1);
    w->slot[0].state = BEU_WS_ITEM; w->slot[0].durability = -1; w->slot[0].age = 33;
    g->kind = 2; g->durability = 9; g->score = 1234;
    for (i = 0; i < BEU_LEVEL_VARS; ++i) d->var[i] += i;
}

static void Visit(BeuIO *io, BeuDirector *d, BeuPool *p, BeuWorld *w, BeuGear *g)
{
    BeuIO_Layout(io, p->slot_count);
    BeuIO_Director(io, d);
    BeuIO_Pool(io, p);
    BeuIO_World(io, w);
    BeuIO_Gear(io, g);
}

int main(void)
{
    BeuDirector d, d2; BeuPool p, p2; BeuWorld w, w2; BeuGear g, g2;
    BeuIO io;
    size_t n, k;
    uint32_t h;
    unsigned u = 0x01020304u;
    double dbl = 1.0;

    /* integers are little endian bytes whatever the host */
    BeuIO_Save(&io, buf, sizeof buf);
    BeuIO_Uint(&io, &u);
    CHECK(io.ok && io.pos == 4 && buf[0] == 4 && buf[1] == 3 && buf[2] == 2 && buf[3] == 1);
    BeuIO_Double(&io, &dbl);
    CHECK(io.pos == 12 && buf[11] == 0x3F && buf[10] == 0xF0);       /* 1.0 = 0x3FF0000000000000 */

    Fill(&d, &p, &w, &g);
    BeuIO_Count(&io); Visit(&io, &d, &p, &w, &g); n = io.pos;
    CHECK(n > 1000 && n < 12000);
    BeuIO_Save(&io, buf, sizeof buf); Visit(&io, &d, &p, &w, &g);
    CHECK(io.ok && io.pos == n);
    BeuIO_Save(&io, buf, n - 1); Visit(&io, &d, &p, &w, &g);
    CHECK(!io.ok);                                                    /* never writes past the buffer */

    /* round trip into other objects of the same layout */
    Fill(&d2, &p2, &w2, &g2);
    d2.section = 0; d2.var[2] = 99; p2.slot[1].brain.mode = 0; p2.queue[0].fz = 0; w2.slot[0].age = 0; g2.score = 0;
    BeuIO_Load(&io, buf, n, 0); Visit(&io, &d2, &p2, &w2, &g2);
    CHECK(io.ok && d2.section == 0 && g2.score == 0);                 /* dry run: nothing applied */
    BeuIO_Load(&io, buf, n, 1); Visit(&io, &d2, &p2, &w2, &g2);
    CHECK(io.ok && io.pos == n);
    CHECK(d2.section == 3 && d2.var[2] == -5 && d2.bound_x0 == -50 && d2.wave_fired[5] == 1 && d2.event_fired[3] == 1);
    CHECK(p2.slot[1].brain.mode == BEU_AI_CIRCLE && p2.slot[1].brain.strafe_dir == -1 && p2.queue[0].fz == 3.125 && p2.queue[0].fy == -2.25);
    CHECK(p2.tokens.holder[0] == 1 && w2.slot[0].age == 33 && g2.score == 1234 && g2.durability == 9);
    CHECK(p2.rng == p.rng);

    /* the hash is a function of the fields: same objects, same value; every changed field changes it */
    BeuIO_Hash(&io); Visit(&io, &d, &p, &w, &g); h = io.hash;
    BeuIO_Hash(&io); Visit(&io, &d2, &p2, &w2, &g2);
    CHECK(io.hash == h);
    d2.section_time++;
    BeuIO_Hash(&io); Visit(&io, &d2, &p2, &w2, &g2); CHECK(io.hash != h);
    d2.section_time--; p2.queue[0].fx += 0.5;
    BeuIO_Hash(&io); Visit(&io, &d2, &p2, &w2, &g2); CHECK(io.hash != h);
    p2.queue[0].fx -= 0.5; g2.score++;
    BeuIO_Hash(&io); Visit(&io, &d2, &p2, &w2, &g2); CHECK(io.hash != h);
    g2.score--;

    /* a value outside its range refuses the load; so does a snapshot of another layout */
    memcpy(bent, buf, n);
    for (k = 0, h = 0; k < n; ++k) {
        memcpy(bent, buf, n); bent[k] ^= 0x80;
        BeuIO_Load(&io, bent, n, 0); Visit(&io, &d2, &p2, &w2, &g2);
        if (!io.ok) ++h;
    }
    CHECK(h > 40);                                                    /* ranged and layout words are guarded */
    p2.slot_count = 1;
    BeuIO_Load(&io, buf, n, 1); Visit(&io, &d2, &p2, &w2, &g2);
    CHECK(!io.ok);                                                    /* another slot count: refused */
    p2.slot_count = p.slot_count;
    BeuIO_Load(&io, buf, n - 3, 1); Visit(&io, &d2, &p2, &w2, &g2);
    CHECK(!io.ok);                                                    /* short */

    printf("io: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
