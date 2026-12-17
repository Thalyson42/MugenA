#ifndef MUGEN_NET_EOS_H
#define MUGEN_NET_EOS_H
#include "netplay.h"
#define ROOM_DIGITS 8
void EosRoom_Start(int host, char code[ROOM_DIGITS+1], uint32_t now);
void EosRoom_Tick(uint32_t now);
const char *EosRoom_Status(void);
int EosRoom_Transport(NpTransport *out);
void EosRoom_Close(uint32_t now);
#endif
