#ifndef MUGEN_NET_LOBBY_H
#define MUGEN_NET_LOBBY_H
#include "netplay.h"

#define LOBBY_DEFAULT_NAME "PLAYER NAME"

enum { LOBBY_MAX_DELAY = 8 };
enum { LOBBY_NAME = 17, LOBBY_CPU = 9, LOBBY_REQUEST_BYTES = 26 + LOBBY_NAME };
enum { LOBBY_OPEN, LOBBY_STARTING, LOBBY_PLAY, LOBBY_KICKED, LOBBY_FULL,
       LOBBY_CLOSED, LOBBY_TIMEOUT, LOBBY_VERSION };

/* Member IDs are transport routes, stable until departure. Fighters are
 * interleaved except in campaigns, where all seats belong to team one.
 * A slot contains zero, route+1, or LOBBY_CPU. */
typedef struct NpLobby {
    NpTransport tr;
    NpRoutes routes;
    void (*kick)(int id);
    int host, me, capacity, limit, mode, width, delay, phase; /* delay -1 selects automatic input delay */
    char name[8][LOBBY_NAME], local[LOBBY_NAME];
    uint8_t slots[8], route[8];
    uint32_t session, engine, nonce[8], last[8], sent, sequence, seen[8];
    uint32_t action, applied[8], launch, ack[8], retired[8];
    unsigned retired_next;
    int target;
} NpLobby;

int Lobby_NameValid(const char *name);
void Lobby_Init(NpLobby *l, NpSession *s, NpRoutes routes, const char *name,
                int capacity, uint32_t token, uint32_t now);
int Lobby_Count(const NpLobby *l);
int Lobby_Team(const NpLobby *l, int id);
int Lobby_Fighters(const NpLobby *l, int team);
int Lobby_Free(const NpLobby *l, int team);
int Lobby_Join(NpLobby *l, int team);
int Lobby_Bot(NpLobby *l, int team);
int Lobby_Remove(NpLobby *l, int slot);
int Lobby_Mode(NpLobby *l, int mode);
int Lobby_SetCpuCount(NpLobby *l, int count);
int Lobby_SetLimit(NpLobby *l, int capacity);
int Lobby_SetDelay(NpLobby *l, int frames);
int Lobby_SetFormat(NpLobby *l, int width);
void Lobby_Depart(NpLobby *l, int id);
void Lobby_Kick(NpLobby *l, int id);
void Lobby_Leave(NpLobby *l);
int Lobby_Ready(const NpLobby *l);
int Lobby_Start(NpLobby *l);
void Lobby_Update(NpLobby *l, NpSession *s, uint32_t now);
void Lobby_Reopen(NpLobby *l, NpSession *s, uint32_t now);
int Lobby_WaitForReturn(NpLobby *l, uint32_t now);
#endif
