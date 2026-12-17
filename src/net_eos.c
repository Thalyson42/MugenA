/* All SDK operations and callbacks run on the screen loop thread, outside rollback. */
#include "net_eos.h"
#include "client.h"
#include "eos_sdk.h"
#include "Android/eos_Android.h"
#include "eos_connect.h"
#include "eos_lobby.h"
#include "eos_p2p.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum Phase { OFF, LOGIN, OPENING, WAITING, DIALING, LINKED, FAILED, CLOSING, DONE };
static struct {
    enum Phase phase;
    uint32_t since, checked;
    int host, joined, network;
    const char *status;
    char id[48];
    EOS_HPlatform platform;
    EOS_HConnect connect;
    EOS_HLobby lobby;
    EOS_HLobbySearch search;
    EOS_HP2P p2p;
    EOS_ProductUserId me, peer;
    EOS_NotificationId established, requested;
} room;
static const EOS_P2P_SocketId socket_id = { EOS_P2P_SOCKETID_API_LATEST, "MugenA" };

static void Fail(const char *status, EOS_EResult error)
{
    room.phase = FAILED;
    room.status = status;
    fprintf(stderr, "EOS %s (%s)\n", status, EOS_EResult_ToString(error));
}

static void EOS_CALL Created(const EOS_Lobby_CreateLobbyCallbackInfo *info)
{
    if (room.phase != OPENING) return;
    if (info->ResultCode != EOS_Success) { Fail("CREATE ROOM FAILED", info->ResultCode); return; }
    room.joined = 1;
    room.phase = WAITING;
    room.status = "WAITING FOR P2";
}

static void EOS_CALL Joined(const EOS_Lobby_JoinLobbyCallbackInfo *info)
{
    if (room.phase != OPENING) return;
    if (info->ResultCode != EOS_Success) { Fail("CANNOT JOIN ROOM", info->ResultCode); return; }
    room.joined = 1;
    room.phase = WAITING;
    room.status = "CONNECTING";
}

static void EOS_CALL Found(const EOS_LobbySearch_FindCallbackInfo *info)
{
    if (room.phase != OPENING) return;
    EOS_HLobbyDetails details = NULL;
    EOS_LobbySearch_CopySearchResultByIndexOptions copy = {
        .ApiVersion = EOS_LOBBYSEARCH_COPYSEARCHRESULTBYINDEX_API_LATEST };
    EOS_EResult r = info->ResultCode;
    if (r == EOS_Success) r = EOS_LobbySearch_CopySearchResultByIndex(room.search, &copy, &details);
    EOS_LobbySearch_Release(room.search);
    room.search = NULL;
    if (r != EOS_Success) { Fail("ROOM NOT FOUND", r); return; }
    EOS_Lobby_JoinLobbyOptions join = { .ApiVersion = EOS_LOBBY_JOINLOBBY_API_LATEST,
        .LocalUserId = room.me, .LobbyDetailsHandle = details };
    EOS_Lobby_JoinLobby(room.lobby, &join, NULL, Joined);
    EOS_LobbyDetails_Release(details);
}

static void OpenRoom(EOS_ProductUserId user)
{
    room.me = user;
    room.phase = OPENING;
    if (room.host) {
        room.status = "CREATING ROOM";
        EOS_Lobby_CreateLobbyOptions o = { .ApiVersion = EOS_LOBBY_CREATELOBBY_API_LATEST,
            .LocalUserId = user, .MaxLobbyMembers = 2, .LobbyId = room.id,
            .BucketId = "MugenA1v1", .bDisableHostMigration = EOS_TRUE,
            .PermissionLevel = EOS_LPL_PUBLICADVERTISED };
        EOS_Lobby_CreateLobby(room.lobby, &o, NULL, Created);
    } else {
        room.status = "FINDING ROOM";
        EOS_Lobby_CreateLobbySearchOptions search = {
            .ApiVersion = EOS_LOBBY_CREATELOBBYSEARCH_API_LATEST, .MaxResults = 1 };
        EOS_LobbySearch_SetLobbyIdOptions id = {
            .ApiVersion = EOS_LOBBYSEARCH_SETLOBBYID_API_LATEST, .LobbyId = room.id };
        EOS_LobbySearch_FindOptions find = {
            .ApiVersion = EOS_LOBBYSEARCH_FIND_API_LATEST, .LocalUserId = user };
        EOS_EResult r = EOS_Lobby_CreateLobbySearch(room.lobby, &search, &room.search);
        if (r == EOS_Success) r = EOS_LobbySearch_SetLobbyId(room.search, &id);
        if (r != EOS_Success) { Fail("SEARCH FAILED", r); return; }
        EOS_LobbySearch_Find(room.search, &find, NULL, Found);
    }
}

static void EOS_CALL UserCreated(const EOS_Connect_CreateUserCallbackInfo *info)
{
    if (room.phase != LOGIN) return;
    if (info->ResultCode != EOS_Success) { Fail("NEW USER FAILED", info->ResultCode); return; }
    OpenRoom(info->LocalUserId);
}

static void EOS_CALL LoggedIn(const EOS_Connect_LoginCallbackInfo *info)
{
    if (room.phase != LOGIN) return;
    if (info->ResultCode == EOS_InvalidUser && info->ContinuanceToken) {
        EOS_Connect_CreateUserOptions o = { .ApiVersion = EOS_CONNECT_CREATEUSER_API_LATEST,
            .ContinuanceToken = info->ContinuanceToken };
        EOS_Connect_CreateUser(room.connect, &o, NULL, UserCreated);
    } else if (info->ResultCode == EOS_Success) OpenRoom(info->LocalUserId);
    else Fail("LOGIN FAILED", info->ResultCode);
}

static void EOS_CALL DeviceReady(const EOS_Connect_CreateDeviceIdCallbackInfo *info)
{
    if (room.phase != LOGIN) return;
    if (info->ResultCode != EOS_Success && info->ResultCode != EOS_DuplicateNotAllowed) {
        Fail("DEVICE ID FAILED", info->ResultCode);
        return;
    }
    EOS_Connect_Credentials c = { .ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST,
        .Type = EOS_ECT_DEVICEID_ACCESS_TOKEN };
    EOS_Connect_UserLoginInfo user = { .ApiVersion = EOS_CONNECT_USERLOGININFO_API_LATEST,
        .DisplayName = "Player" };
    EOS_Connect_LoginOptions login = { .ApiVersion = EOS_CONNECT_LOGIN_API_LATEST,
        .Credentials = &c, .UserLoginInfo = &user };
    EOS_Connect_Login(room.connect, &login, NULL, LoggedIn);
}

static void Release(void)
{
    room.phase = OFF;
    if (room.requested) EOS_P2P_RemoveNotifyPeerConnectionRequest(room.p2p, room.requested);
    if (room.established) EOS_P2P_RemoveNotifyPeerConnectionEstablished(room.p2p, room.established);
    if (room.search) EOS_LobbySearch_Release(room.search);
    if (room.platform) EOS_Platform_Release(room.platform);
    memset(&room, 0, sizeof(room));
}

void EosRoom_Start(int host, char code[ROOM_DIGITS+1], uint32_t now)
{
    static int initialized;
    Release();
    const char *dir = getenv("MUGEN_EOS_DIR");
    if (!dir) { Fail("ANDROID INIT FAILED", EOS_InvalidParameters); return; }
    if (!initialized) {
        EOS_Android_InitializeOptions android = { .ApiVersion = EOS_ANDROID_INITIALIZEOPTIONS_API_LATEST,
            .OptionalInternalDirectory = dir };
        EOS_InitializeOptions init = { .ApiVersion = EOS_INITIALIZE_API_LATEST,
            .ProductName = "MugenA", .ProductVersion = "1.0", .SystemInitializeOptions = &android };
        EOS_EResult result = EOS_Initialize(&init);
        if (result != EOS_Success) { Fail("EOS INIT FAILED", result); return; }
        initialized = 1;
    }
    EOS_Platform_Options platform = { .ApiVersion = EOS_PLATFORM_OPTIONS_API_LATEST,
        .ProductId = MUGEN_EOS_PRODUCT_ID, .SandboxId = MUGEN_EOS_SANDBOX_ID,
        .DeploymentId = MUGEN_EOS_DEPLOYMENT_ID, .CacheDirectory = dir,
        .ClientCredentials = { MUGEN_EOS_CLIENT_ID, MUGEN_EOS_CLIENT_SECRET },
        .Flags = EOS_PF_DISABLE_OVERLAY, .TickBudgetInMilliseconds = 2 };
    room.platform = EOS_Platform_Create(&platform);
    if (!room.platform) { Fail("EOS PLATFORM FAILED", EOS_InvalidParameters); return; }
    room.connect = EOS_Platform_GetConnectInterface(room.platform);
    room.lobby = EOS_Platform_GetLobbyInterface(room.platform);
    room.p2p = EOS_Platform_GetP2PInterface(room.platform);
    if (!room.connect || !room.lobby || !room.p2p) { Fail("EOS UNAVAILABLE", EOS_NotFound); return; }
    room.host = host;
    if (host) snprintf(code, ROOM_DIGITS+1, "%08u", arc4random_uniform(100000000));
    snprintf(room.id, sizeof(room.id), "mugena%s", code);
    room.phase = LOGIN;
    room.status = "SIGNING IN";
    room.since = now;
    EOS_Connect_CreateDeviceIdOptions device = {
        .ApiVersion = EOS_CONNECT_CREATEDEVICEID_API_LATEST, .DeviceModel = "Android" };
    EOS_Connect_CreateDeviceId(room.connect, &device, NULL, DeviceReady);
}

static void EOS_CALL Established(const EOS_P2P_OnPeerConnectionEstablishedInfo *info)
{
    if (info->RemoteUserId == room.peer) room.network = (int)info->NetworkType;
}

static EOS_EResult AcceptPeer(void)
{
    EOS_P2P_AcceptConnectionOptions accept = { .ApiVersion = EOS_P2P_ACCEPTCONNECTION_API_LATEST,
        .LocalUserId = room.me, .RemoteUserId = room.peer, .SocketId = &socket_id };
    return EOS_P2P_AcceptConnection(room.p2p, &accept);
}

static void EOS_CALL Requested(const EOS_P2P_OnIncomingConnectionRequestInfo *info)
{
    if ((room.phase == DIALING || room.phase == LINKED) && info->RemoteUserId == room.peer &&
        info->LocalUserId == room.me && !strcmp(info->SocketId->SocketName, socket_id.SocketName))
        AcceptPeer();
}

/* Never accept an unsolicited socket request. Both sides pre-accept the
 * single other member from the SDK's local lobby cache. */
static void FindPeer(uint32_t now)
{
    EOS_Lobby_CopyLobbyDetailsHandleOptions copy = {
        .ApiVersion = EOS_LOBBY_COPYLOBBYDETAILSHANDLE_API_LATEST,
        .LocalUserId = room.me, .LobbyId = room.id };
    EOS_HLobbyDetails details = NULL;
    if (EOS_Lobby_CopyLobbyDetailsHandle(room.lobby, &copy, &details) != EOS_Success) return;
    EOS_LobbyDetails_GetMemberCountOptions count = {
        .ApiVersion = EOS_LOBBYDETAILS_GETMEMBERCOUNT_API_LATEST };
    if (EOS_LobbyDetails_GetMemberCount(details, &count) == 2) {
        for (unsigned i = 0; i < 2; ++i) {
            EOS_LobbyDetails_GetMemberByIndexOptions index = {
                .ApiVersion = EOS_LOBBYDETAILS_GETMEMBERBYINDEX_API_LATEST, .MemberIndex = i };
            EOS_ProductUserId id = EOS_LobbyDetails_GetMemberByIndex(details, &index);
            if (id && id != room.me) room.peer = id;
        }
    }
    EOS_LobbyDetails_Release(details);
    if (!room.peer) return;
    EOS_P2P_AddNotifyPeerConnectionEstablishedOptions notify = {
        .ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONESTABLISHED_API_LATEST,
        .LocalUserId = room.me, .SocketId = &socket_id };
    room.established = EOS_P2P_AddNotifyPeerConnectionEstablished(room.p2p, &notify, NULL, Established);
    EOS_P2P_AddNotifyPeerConnectionRequestOptions request = {
        .ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONREQUEST_API_LATEST,
        .LocalUserId = room.me, .SocketId = &socket_id };
    room.requested = EOS_P2P_AddNotifyPeerConnectionRequest(room.p2p, &request, NULL, Requested);
    if (!room.established || !room.requested) { Fail("P2P SETUP FAILED", EOS_UnexpectedError); return; }
    EOS_EResult r = AcceptPeer();
    if (r != EOS_Success) { Fail("P2P FAILED", r); return; }
    room.phase = DIALING;
    room.status = "CONNECTING";
    room.since = now;
}

void EosRoom_Tick(uint32_t now)
{
    if (!room.platform) return;
    EOS_Platform_Tick(room.platform);
    if (room.phase == DONE || (room.phase == CLOSING && now - room.since > 3000)) {
        Release();
    } else if (room.phase == WAITING && now - room.checked >= 200) {
        room.checked = now;
        FindPeer(now);
    } else if (room.phase == DIALING) {
        /* NAT traversal and relay fallback can exceed the guest HELLO deadline.
         * Start that clock only when EOS has established the P2P route. */
        if (room.network) room.phase = LINKED;
        else if (now - room.since > 30000) Fail("P2P TIMEOUT", EOS_TimedOut);
        else if (now - room.checked >= 500) {
            room.checked = now;
            EOS_P2P_SendPacketOptions ping = { .ApiVersion = EOS_P2P_SENDPACKET_API_LATEST,
                .LocalUserId = room.me, .RemoteUserId = room.peer, .SocketId = &socket_id,
                .Channel = 1, .Data = "M", .DataLengthBytes = 1, .bAllowDelayedDelivery = EOS_TRUE,
                .Reliability = EOS_PR_UnreliableUnordered };
            EOS_P2P_SendPacket(room.p2p, &ping);
        }
    } else if ((room.phase == LOGIN || room.phase == OPENING) && now - room.since > 30000) {
        Fail("EOS TIMEOUT", EOS_TimedOut);
    }
}

const char *EosRoom_Status(void) { return room.status; }

static int Send(void *u, const void *data, int len)
{
    (void)u;
    EOS_P2P_SendPacketOptions o = { .ApiVersion = EOS_P2P_SENDPACKET_API_LATEST,
        .LocalUserId = room.me, .RemoteUserId = room.peer, .SocketId = &socket_id,
        .Data = data, .DataLengthBytes = (uint32_t)len, .bAllowDelayedDelivery = EOS_TRUE,
        .Reliability = EOS_PR_UnreliableUnordered };
    return EOS_P2P_SendPacket(room.p2p, &o) == EOS_Success ? 0 : -1;
}

static int Receive(void *u, void *buf, int max)
{
    (void)u;
    uint8_t packet[EOS_P2P_MAX_PACKET_SIZE], channel;
    EOS_P2P_ReceivePacketOptions o = { .ApiVersion = EOS_P2P_RECEIVEPACKET_API_LATEST,
        .LocalUserId = room.me, .MaxDataSizeBytes = sizeof(packet) };
    for (int i = 0; i < 8; i++) {
        EOS_ProductUserId sender;
        EOS_P2P_SocketId socket;
        uint32_t size;
        if (EOS_P2P_ReceivePacket(room.p2p, &o, &sender, &socket, &channel, packet, &size) != EOS_Success) return 0;
        if (sender != room.peer || channel || size > (uint32_t)max ||
            strcmp(socket.SocketName, socket_id.SocketName)) continue;
        memcpy(buf, packet, size);
        return (int)size;
    }
    return 0;
}

static int Network(void *u) { (void)u; return room.network; }

int EosRoom_Transport(NpTransport *out)
{
    if (room.phase != LINKED) return 0;
    *out = (NpTransport){ NULL, Send, Receive, Network };
    return 1;
}

static void EOS_CALL Left(const EOS_Lobby_LeaveLobbyCallbackInfo *info)
{
    (void)info;
    if (room.phase == CLOSING) room.phase = DONE;
}

void EosRoom_Close(uint32_t now)
{
    if (room.phase == CLOSING || room.phase == DONE || room.phase == OFF) return;
    if (!room.joined) { Release(); return; }
    room.phase = CLOSING;
    room.since = now;
    if (room.peer) {
        EOS_P2P_CloseConnectionOptions close = { .ApiVersion = EOS_P2P_CLOSECONNECTION_API_LATEST,
            .LocalUserId = room.me, .RemoteUserId = room.peer, .SocketId = &socket_id };
        EOS_P2P_CloseConnection(room.p2p, &close);
    }
    EOS_Lobby_LeaveLobbyOptions leave = { .ApiVersion = EOS_LOBBY_LEAVELOBBY_API_LATEST,
        .LocalUserId = room.me, .LobbyId = room.id };
    EOS_Lobby_LeaveLobby(room.lobby, &leave, NULL, Left);
}
