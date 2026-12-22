#ifndef MUGEN_NET_EOS_H
#define MUGEN_NET_EOS_H
#include "net_lobby.h"
void EosRoom_Sync(NpLobby *l, uint32_t now);
#define ROOM_DIGITS 8
typedef struct EosListing {
    char code[ROOM_DIGITS+1];
    int mode, members, capacity;
} EosListing;
void EosRoom_Start(int host, char code[ROOM_DIGITS+1], int mode, int seats, uint32_t now);
int EosRoom_Count(void);
const EosListing *EosRoom_Result(int index);
int EosRoom_Choose(int index, char code[ROOM_DIGITS+1], uint32_t now);
void EosRoom_Refresh(uint32_t now);
NpRoutes EosRoom_Routes(void);
void EosRoom_Tick(uint32_t now);
const char *EosRoom_Status(void);
int EosRoom_Transport(NpTransport *out);
void EosRoom_Close(uint32_t now);
#endif
