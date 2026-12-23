#ifndef MUGEN_LOBBY_VIEW_H
#define MUGEN_LOBBY_VIEW_H
#include "net_lobby.h"

typedef struct LobbyFormat {
    int width;
    const char *label;
} LobbyFormat;
enum { HOST_FORMAT_COUNT = 3 };
extern const LobbyFormat lobby_formats[HOST_FORMAT_COUNT];

typedef struct LobbyView {
    int browsing, list_index;
    int focus, prompt, yes, target, proposed;
    uint32_t target_nonce, note_until;
    const char *note;
    char address[48], code[9];
} LobbyView;

void LobbyText(const char *s, int x, int y, int width, int height, int bank);
const char *Lobby_ModeName(int mode);
void LobbyView_Draw(const LobbyView *view, const NpLobby *room, uint32_t now);
void LobbyView_Input(LobbyView *view, NpLobby *room, unsigned in, uint32_t now);
#endif
