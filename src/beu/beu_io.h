#ifndef MUGEN_BEU_IO_H
#define MUGEN_BEU_IO_H
/*
 * Beat 'em up mode: one visitor that writes, reads, hashes or measures the mode's simulation state (director, enemy pool,
 * items and props, run counters). The rollback code (online_state.c) uses it to put the mode in the snapshot, in the state
 * hash and in the resync export.
 *
 * Every field goes through its own call and is stored as explicit little-endian bytes, so struct padding, pointers and the
 * host's endianness never leak into a snapshot or a hash. The same visit function serves all four jobs, so a field that is
 * saved is always also loaded, hashed and counted: there is no second list to forget to update.
 *
 * Pure C, no engine headers.
 */
#include <stddef.h>
#include <stdint.h>

enum { BEU_IO_COUNT = 0, BEU_IO_SAVE, BEU_IO_LOAD, BEU_IO_HASH };

typedef struct BeuIO {
    int mode;
    int apply;                      /* LOAD only: 0 = read and check, change nothing (a dry run) */
    int ok;                         /* 0 after an overflow, a short buffer or a value out of range */
    unsigned char *buf;             /* SAVE: destination; LOAD: source (not modified) */
    size_t cap;
    size_t pos;                     /* bytes written, read or counted */
    uint32_t hash;                  /* HASH: FNV-1a of the bytes visited */
} BeuIO;

void BeuIO_Count(BeuIO *io);
void BeuIO_Save(BeuIO *io, void *buf, size_t cap);
void BeuIO_Load(BeuIO *io, const void *buf, size_t len, int apply);
void BeuIO_Hash(BeuIO *io);

/* Fields. `*v` is read when saving or hashing and written when loading (with apply). The ranged forms fail the load for a
 * value outside [lo, hi], so a corrupt or hostile snapshot cannot put an index out of bounds. */
void BeuIO_Int(BeuIO *io, int *v);
void BeuIO_IntR(BeuIO *io, int *v, int lo, int hi);
/* A value that describes the local setup, not the state (slot counts, level size): written as is, and a load fails when the
 * snapshot's value differs, so a snapshot of another layout is refused instead of applied. */
void BeuIO_Layout(BeuIO *io, int local);
void BeuIO_Uint(BeuIO *io, unsigned *v);
void BeuIO_Byte(BeuIO *io, unsigned char *v);
void BeuIO_Double(BeuIO *io, double *v);
void BeuIO_Float(BeuIO *io, float *v);
void BeuIO_Bytes(BeuIO *io, void *p, size_t n);     /* raw bytes (text); no padding concerns */

/* Whole structures. Each one visits every field; the ranges are the structure's own limits. */
struct BeuDirector; struct BeuDirOut; struct BeuPool; struct BeuWorld; struct BeuGear;
void BeuIO_Director(BeuIO *io, struct BeuDirector *d);
void BeuIO_DirOut(BeuIO *io, struct BeuDirOut *o);  /* scalars only: the action list holds pointers and never outlives a tick */
void BeuIO_Pool(BeuIO *io, struct BeuPool *p);
void BeuIO_World(BeuIO *io, struct BeuWorld *w);
void BeuIO_Gear(BeuIO *io, struct BeuGear *g);

#endif
