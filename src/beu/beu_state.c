#include "beu_state.h"
#include "beu_io.h"
#include "beu_run.h"
#include "beu_actor.h"
#include "beu_world.h"
#include "online_state.h"

#define BEU_STATE_VERSION 1u

static void Visit(BeuIO *io)
{
    BeuIO_Layout(io, (int)BEU_STATE_VERSION);      /* another version of the block is refused, not guessed at */
    Beu_Run_Visit(io);
    Beu_Actors_Visit(io);
    Beu_World_Visit(io);
}

size_t Beu_State_Size(void)
{
    BeuIO io;
    BeuIO_Count(&io);
    Visit(&io);
    return io.pos;
}

int Beu_State_Save(void *buf, size_t cap, size_t *written)
{
    BeuIO io;
    BeuIO_Save(&io, buf, cap);
    Visit(&io);
    if (!io.ok) return -1;
    if (written != NULL) *written = io.pos;
    return 0;
}

int Beu_State_Load(const void *buf, size_t len, int apply)
{
    BeuIO io;
    BeuIO_Load(&io, buf, len, apply);
    Visit(&io);
    /* Trailing bytes mean the writer had more fields than this reader: another version of the mode. */
    return io.ok && io.pos == len ? 0 : -1;
}

uint32_t Beu_State_Hash(void)
{
    BeuIO io;
    BeuIO_Hash(&io);
    Visit(&io);
    return io.hash;
}

static const OnlineModeHooks s_hooks = {
    Beu_Run_Active, Beu_State_Size, Beu_State_Save, Beu_State_Load, Beu_State_Hash
};

void Beu_State_Register(void)
{
    OnlineState_SetModeHooks(&s_hooks);
}
