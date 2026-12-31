#ifndef MUGEN_ONLINE_H
#define MUGEN_ONLINE_H

/*
 * Glue between the fight loop (Screen_Run / Round_Tick), the rollback session and the network.
 * Android build only (MUGEN_PLATFORM_ANDROID). While Online_Active() is 0 nothing here changes the game.
 *
 * Flow:
 *   menu:   Online_LanHost() / Online_LanJoin()  ->  NP_SELECT  ->  Online_Ready()
 *           (handshake: versions, rules, content, seed)  ->  start the match with Online_MatchSetup()'s values
 *   match:  Screen_Run calls Online_MatchLoaded() once the match is loaded, then Online_Frame() instead of
 *           Game_Tick(); Round_Tick takes its commands from Online_FeedPlayers().
 */

#include <stdint.h>
#include "netplay.h"

enum { GAMEFLOW_ONLINE = 21 };

struct ScreenLoop;

typedef struct OnlineMatchInfo {
    char char_name[2][NP_NAME_LEN];
    uint8_t pal[2];
    char stage[NP_NAME_LEN * 2];
    uint32_t seed;
    uint8_t rounds;
    uint8_t is_host;
} OnlineMatchInfo;

/* "Create LAN Match": listens on `port` and offers `cfg`. "Join by IP". Return 0 or a negative code. */
int Online_LanHost(uint16_t port, const NpMatchConfig *cfg);
int Online_LanJoin(const char *ip, uint16_t port, const NpMatchConfig *local, NpProbeFn probe, void *probe_user);
#ifdef MUGEN_EOS
int Online_Internet(int host, const NpMatchConfig *cfg, NpProbeFn probe, const NpTransport *tr);
#endif
/* Pump the handshake from the menu. Returns the NpState. */
int Online_Poll(void);
NpSession *Online_Selection(void);
const char *Online_ContentDetail(void);
/* Callbacks that name the file behind a content mismatch (online_menu.c). */
void Online_ContentHooks(NpContentHooks *hooks);
void Online_SetupTeams(void);
void Online_ApplyMatchRules(void);
void Online_CampaignLife(int save);
extern int g_onlineStage; /* local stage index preserved for rematches */
int Online_Ready(OnlineMatchInfo *out);     /* 1 once both sides agreed: start the match with these values */
void Online_Cancel(void);                   /* leaves the session, closes the socket */

/* Arm only after the VS presentation, immediately before entering the match loop. */
void Online_Arm(void);
int Online_Active(void);

/* Simple online screen (online_menu.c): returns the next gameflow state (4 title, 6 start the match). */
int OnlineMenu_Run(void);
int OnlineRematch_Run(void);
int Online_BeginRematch(void);
int Online_RematchPoll(int choice);
void Online_LobbyBackground(void);
int Online_CoopActive(void);
extern int g_onlineQuickVs;                 /* quick VS uses the two local roster indices from selection */
void Online_PrepareMatch(void);             /* shared frame and RNG state before loading assets */
int Online_WaitingForPeer(void);
void Online_DrawDiagnostics(void);
void Online_DrawPauseMenu(void);
int Online_QuitRequested(void);
void Online_DrawLastError(void);
int Online_MatchLoaded(struct ScreenLoop *screen);   /* 0: could not start, leave the match */
void Online_Frame(struct ScreenLoop *screen);        /* one real frame: input, network, simulation (with rollback) */
int Online_CanLeave(void);                  /* 0 while predicted frames could still be corrected */
void Online_FeedPlayers(void);              /* called by Round_Tick */
void Online_MatchEnded(void);

/* Text for the screen: state, ping (ms or -1), rollbacks, replayed frames, connection (0 ? 1 direct 2 relay). */
const char *Online_StatusText(void);
void Online_GetStats(int *rtt_ms, unsigned *rollbacks, unsigned *replayed, int *connection, int *desync_frame);

#endif
