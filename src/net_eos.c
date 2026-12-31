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

#define STRINGIFY_RAW(value) #value
#define STRINGIFY(value) STRINGIFY_RAW(value)
#define BUCKET "MugenA" STRINGIFY(NP_PROTO_VERSION) "Rooms"
#define PREFIX "mga" STRINGIFY(NP_PROTO_VERSION)
#define RESULTS 50
enum Phase { OFF, LOGIN, OPENING, LISTING, WAITING, DIALING, LINKED, FAILED, CLOSING, DONE };
static struct {
    enum Phase phase;
    uint32_t since, checked;
    int host, joined, network, capacity, browsing, count, peers;
    unsigned connected;
    EosListing results[RESULTS];
    uint32_t joined_at[8], published_at;
    unsigned departed;
    int desired, advertised, advertised_capacity, publishing, frozen, kicked;
    const char *status;
    char id[48];
    EOS_HPlatform platform;
    EOS_HConnect connect;
    EOS_HLobby lobby;
    EOS_HLobbySearch search;
    EOS_HP2P p2p;
    EOS_ProductUserId me, peer[RB_MAX_PLAYERS];
    EOS_NotificationId established, requested, changed;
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
    room.status = "WAITING FOR PLAYERS";
}

static void EOS_CALL Joined(const EOS_Lobby_JoinLobbyCallbackInfo *info)
{
    if (room.phase != OPENING) return;
    if (info->ResultCode != EOS_Success) { Fail("CANNOT JOIN ROOM", info->ResultCode); return; }
    room.joined = 1;
    room.phase = WAITING;
    room.status = "CONNECTING";
}

/* The eight-digit code carries the original mode and seat limit.
 * Live settings come from the EOS listing, even for a join by code. */
static int ParseCode(const char *code, EosListing *result)
{
    if (!code || strlen(code) != ROOM_DIGITS || strspn(code, "0123456789") != ROOM_DIGITS) return 0;
    int mode = (code[0]-'0')*10 + code[1]-'0', seats = code[2]-'0';
    if (!mode || mode > NP_LAST_MODE || seats < 2 || seats > Np_LobbySeats(mode)) return 0;
    *result = (EosListing){ .mode = mode, .capacity = seats };
    memcpy(result->code, code, ROOM_DIGITS+1);
    return 1;
}

static int Listing(EOS_HLobbyDetails details, EosListing *entry)
{
    EOS_LobbyDetails_CopyInfoOptions copy = { .ApiVersion = EOS_LOBBYDETAILS_COPYINFO_API_LATEST };
    EOS_LobbyDetails_Info *info = NULL;
    if (EOS_LobbyDetails_CopyInfo(details, &copy, &info) != EOS_Success) return 0;
    int ok = info->LobbyId && info->BucketId && !strcmp(info->BucketId, BUCKET) &&
        !strncmp(info->LobbyId, PREFIX, strlen(PREFIX)) && info->AvailableSlots &&
        ParseCode(info->LobbyId+strlen(PREFIX), entry) && info->MaxMembers <= RB_MAX_PLAYERS &&
        info->MaxMembers >= 2 && info->AvailableSlots < info->MaxMembers;
    if (ok) {
        entry->capacity = info->MaxMembers;
        entry->members = info->MaxMembers - info->AvailableSlots;
        EOS_LobbyDetails_CopyAttributeByKeyOptions key = {
            .ApiVersion = EOS_LOBBYDETAILS_COPYATTRIBUTEBYKEY_API_LATEST, .AttrKey = "MODE" };
        EOS_Lobby_Attribute *attr = NULL;
        if (EOS_LobbyDetails_CopyAttributeByKey(details, &key, &attr) == EOS_Success) {
            if (attr->Data && attr->Data->ValueType == EOS_AT_INT64) {
                int64_t mode = attr->Data->Value.AsInt64;
                if (mode < NP_SINGLE || mode > NP_LAST_MODE) ok = 0;
                else entry->mode = (int)mode;
            }
            EOS_Lobby_Attribute_Release(attr);
        }
        /* The code stays fixed when the host edits the live room. */
        if (entry->capacity > Np_LobbySeats(entry->mode)) ok = 0;
    }
    EOS_LobbyDetails_Info_Release(info);
    return ok;
}

static void EOS_CALL Found(const EOS_LobbySearch_FindCallbackInfo *info)
{
    if (room.phase != OPENING) return;
    EOS_HLobbyDetails details = NULL;
    EOS_LobbySearch_CopySearchResultByIndexOptions copy = {
        .ApiVersion = EOS_LOBBYSEARCH_COPYSEARCHRESULTBYINDEX_API_LATEST };
    EOS_EResult r = info->ResultCode;
    if (room.browsing) {
        EOS_LobbySearch_GetSearchResultCountOptions opts = {
            .ApiVersion = EOS_LOBBYSEARCH_GETSEARCHRESULTCOUNT_API_LATEST };
        unsigned count = r == EOS_Success ? EOS_LobbySearch_GetSearchResultCount(room.search, &opts) : 0;
        for (unsigned i = 0; i < count && room.count < RESULTS; ++i) {
            copy.LobbyIndex = i;
            if (EOS_LobbySearch_CopySearchResultByIndex(room.search, &copy, &details) != EOS_Success) continue;
            if (Listing(details, &room.results[room.count])) ++room.count;
            EOS_LobbyDetails_Release(details);
        }
        EOS_LobbySearch_Release(room.search);
        room.search = NULL;
        room.phase = LISTING;
        room.status = r == EOS_Success ? "NO OPEN ROOMS" : "SEARCH FAILED";
        return;
    }
    if (r == EOS_Success) r = EOS_LobbySearch_CopySearchResultByIndex(room.search, &copy, &details);
    EOS_LobbySearch_Release(room.search);
    room.search = NULL;
    if (r != EOS_Success) { Fail("ROOM NOT FOUND", r); return; }
    EosListing entry;
    if (!Listing(details, &entry)) {
        EOS_LobbyDetails_Release(details);
        Fail("ROOM UNAVAILABLE", EOS_NotFound);
        return;
    }
    room.capacity = entry.capacity;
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
            .LocalUserId = user, .MaxLobbyMembers = room.capacity, .LobbyId = room.id,
            .BucketId = BUCKET, .bDisableHostMigration = EOS_TRUE,
            .PermissionLevel = EOS_LPL_PUBLICADVERTISED };
        EOS_Lobby_CreateLobby(room.lobby, &o, NULL, Created);
    } else {
        room.status = "FINDING ROOM";
        EOS_Lobby_CreateLobbySearchOptions search = {
            .ApiVersion = EOS_LOBBY_CREATELOBBYSEARCH_API_LATEST, .MaxResults = room.browsing ? RESULTS : 1 };
        EOS_LobbySearch_SetLobbyIdOptions id = {
            .ApiVersion = EOS_LOBBYSEARCH_SETLOBBYID_API_LATEST, .LobbyId = room.id };
        EOS_LobbySearch_FindOptions find = {
            .ApiVersion = EOS_LOBBYSEARCH_FIND_API_LATEST, .LocalUserId = user };
        EOS_EResult r = EOS_Lobby_CreateLobbySearch(room.lobby, &search, &room.search);
        if (r == EOS_Success && room.browsing) {
            EOS_Lobby_AttributeData attr = { .ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST,
                .Key = EOS_LOBBY_SEARCH_BUCKET_ID, .Value.AsUtf8 = BUCKET, .ValueType = EOS_AT_STRING };
            EOS_LobbySearch_SetParameterOptions param = { .ApiVersion = EOS_LOBBYSEARCH_SETPARAMETER_API_LATEST,
                .Parameter = &attr, .ComparisonOp = EOS_CO_EQUAL };
            r = EOS_LobbySearch_SetParameter(room.search, &param);
        } else if (r == EOS_Success) r = EOS_LobbySearch_SetLobbyId(room.search, &id);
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
    if (room.changed) EOS_Lobby_RemoveNotifyLobbyMemberStatusReceived(room.lobby, room.changed);
    if (room.requested) EOS_P2P_RemoveNotifyPeerConnectionRequest(room.p2p, room.requested);
    if (room.established) EOS_P2P_RemoveNotifyPeerConnectionEstablished(room.p2p, room.established);
    if (room.search) EOS_LobbySearch_Release(room.search);
    if (room.platform) EOS_Platform_Release(room.platform);
    memset(&room, 0, sizeof(room));
}

void EosRoom_Start(int host, char code[ROOM_DIGITS+1], int mode, int seats, uint32_t now)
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
    room.browsing = !code;
    room.capacity = seats;
    if (host) snprintf(code, ROOM_DIGITS+1, "%02d%d%05u", mode, seats, arc4random_uniform(100000));
    if (code) snprintf(room.id, sizeof(room.id), PREFIX "%s", code);
    room.phase = LOGIN;
    room.status = "SIGNING IN";
    room.since = now;
    EOS_Connect_CreateDeviceIdOptions device = {
        .ApiVersion = EOS_CONNECT_CREATEDEVICEID_API_LATEST, .DeviceModel = "Android" };
    EOS_Connect_CreateDeviceId(room.connect, &device, NULL, DeviceReady);
}

int EosRoom_Count(void) { return room.phase == LISTING ? room.count : -1; }
const EosListing *EosRoom_Result(int i)
{
    return i >= 0 && i < EosRoom_Count() ? &room.results[i] : NULL;
}

void EosRoom_Refresh(uint32_t now)
{
    if (room.phase != LISTING) return;
    room.count = 0;
    room.since = now;
    OpenRoom(room.me);
}

int EosRoom_Choose(int i, char code[ROOM_DIGITS+1], uint32_t now)
{
    const EosListing *result = EosRoom_Result(i);
    if (!result) return 0;
    memcpy(code, result->code, ROOM_DIGITS+1);
    snprintf(room.id, sizeof(room.id), PREFIX "%s", code);
    room.browsing = 0;
    EosRoom_Refresh(now);
    return 1;
}

static int Route(EOS_ProductUserId user)
{
    for (int i = 1; i <= room.peers; ++i) if (room.peer[i] == user) return i;
    return 0;
}

static void EOS_CALL Established(const EOS_P2P_OnPeerConnectionEstablishedInfo *info)
{
    int seat = Route(info->RemoteUserId);
    if (!seat) return;
    room.connected |= 1u << (seat-1);
    if ((int)info->NetworkType > room.network) room.network = (int)info->NetworkType;
}

static EOS_EResult AcceptPeer(EOS_ProductUserId peer)
{
    EOS_P2P_AcceptConnectionOptions accept = { .ApiVersion = EOS_P2P_ACCEPTCONNECTION_API_LATEST,
        .LocalUserId = room.me, .RemoteUserId = peer, .SocketId = &socket_id };
    return EOS_P2P_AcceptConnection(room.p2p, &accept);
}

static void EOS_CALL Requested(const EOS_P2P_OnIncomingConnectionRequestInfo *info)
{
    if ((room.phase == DIALING || room.phase == LINKED) && Route(info->RemoteUserId) &&
        info->LocalUserId == room.me && !strcmp(info->SocketId->SocketName, socket_id.SocketName))
        AcceptPeer(info->RemoteUserId);
}

/* EOS membership changes independently of the fight's input order. Keep
 * existing routes pinned while the owner fills and edits the room. */
static void EOS_CALL MemberChanged(const EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo *info)
{
    if (!info->LobbyId || strcmp(info->LobbyId, room.id) || !room.joined || room.frozen) return;
    if (info->CurrentStatus == EOS_LMS_JOINED || info->CurrentStatus == EOS_LMS_PROMOTED) return;
    int id = Route(info->TargetUserId);
    if (info->TargetUserId == room.me || (!room.host && id)) {
        room.departed |= 1;
        room.kicked = info->CurrentStatus == EOS_LMS_KICKED;
    } else if (id) room.departed |= 1u << id;
}

static void Forget(void *u, int i)
{
    (void)u;
    if (i <= 0 || i >= RB_MAX_PLAYERS) return;
    room.peer[i] = NULL;
    room.connected &= ~(1u << (i-1));
}

static void EOS_CALL Kicked(const EOS_Lobby_KickMemberCallbackInfo *info)
{
    if (info->ResultCode != EOS_Success && info->ResultCode != EOS_NotFound)
        fprintf(stderr, "EOS kick: %s\n", EOS_EResult_ToString(info->ResultCode));
}

static void KickPeer(int i)
{
    if (!room.host || !room.peer[i]) return;
    EOS_Lobby_KickMemberOptions kick = { .ApiVersion = EOS_LOBBY_KICKMEMBER_API_LATEST,
        .LobbyId = room.id, .LocalUserId = room.me, .TargetUserId = room.peer[i] };
    EOS_Lobby_KickMember(room.lobby, &kick, NULL, Kicked);
}

static void EOS_CALL Published(const EOS_Lobby_UpdateLobbyCallbackInfo *info)
{
    room.publishing = 0;
    if (info->ResultCode != EOS_Success && info->ResultCode != EOS_NoChange) {
        room.advertised = 0;
        fprintf(stderr, "EOS room update: %s\n", EOS_EResult_ToString(info->ResultCode));
    }
}

static void Publish(int mode)
{
    EOS_Lobby_UpdateLobbyModificationOptions opts = {
        .ApiVersion = EOS_LOBBY_UPDATELOBBYMODIFICATION_API_LATEST,
        .LocalUserId = room.me, .LobbyId = room.id };
    EOS_HLobbyModification mod;
    if (EOS_Lobby_UpdateLobbyModification(room.lobby, &opts, &mod) != EOS_Success) return;
    EOS_Lobby_AttributeData attr = { .ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST,
        .Key = "MODE", .Value.AsInt64 = mode, .ValueType = EOS_AT_INT64 };
    EOS_LobbyModification_AddAttributeOptions add = {
        .ApiVersion = EOS_LOBBYMODIFICATION_ADDATTRIBUTE_API_LATEST, .Attribute = &attr, .Visibility = EOS_LAT_PUBLIC };
    EOS_LobbyModification_SetPermissionLevelOptions perm = {
        .ApiVersion = EOS_LOBBYMODIFICATION_SETPERMISSIONLEVEL_API_LATEST,
        .PermissionLevel = room.frozen ? EOS_LPL_INVITEONLY : EOS_LPL_PUBLICADVERTISED };
    EOS_LobbyModification_SetMaxMembersOptions cap = {
        .ApiVersion = EOS_LOBBYMODIFICATION_SETMAXMEMBERS_API_LATEST, .MaxMembers = room.capacity };
    if (EOS_LobbyModification_SetMaxMembers(mod, &cap) == EOS_Success &&
        EOS_LobbyModification_AddAttribute(mod, &add) == EOS_Success &&
        EOS_LobbyModification_SetPermissionLevel(mod, &perm) == EOS_Success) {
        EOS_Lobby_UpdateLobbyOptions update = { .ApiVersion = EOS_LOBBY_UPDATELOBBY_API_LATEST,
            .LobbyModificationHandle = mod };
        room.advertised = mode;
        room.advertised_capacity = room.capacity;
        room.publishing = 1;
        EOS_Lobby_UpdateLobby(room.lobby, &update, NULL, Published);
    }
    EOS_LobbyModification_Release(mod);
}

void EosRoom_Sync(NpLobby *l, uint32_t now)
{
    l->kick = KickPeer;
    int frozen = l->phase == LOBBY_PLAY || l->phase == LOBBY_STARTING;
    if (room.frozen != frozen) {
        room.frozen = frozen;
        room.advertised = 0;
    }
    if (room.departed & 1) l->phase = room.kicked ? LOBBY_KICKED : LOBBY_CLOSED;
    for (int i = 1; i < RB_MAX_PLAYERS; ++i) {
        if (room.departed & (1u << i)) {
            Lobby_Depart(l, i);
        } else if (room.host && room.peer[i] && !l->name[i][0] && now-room.joined_at[i] > 35000) {
            KickPeer(i);
            Forget(NULL, i);
        }
    }
    room.departed = 0;
    if (!room.host) return;
    room.capacity = l->capacity;
    room.desired = room.frozen ? -1 : l->mode;
}

static void FindPeer(uint32_t now)
{
    EOS_Lobby_CopyLobbyDetailsHandleOptions copy = {
        .ApiVersion = EOS_LOBBY_COPYLOBBYDETAILSHANDLE_API_LATEST,
        .LocalUserId = room.me, .LobbyId = room.id };
    EOS_HLobbyDetails details = NULL;
    if (EOS_Lobby_CopyLobbyDetailsHandle(room.lobby, &copy, &details) != EOS_Success) return;
    if (!room.requested) {
        EOS_Lobby_AddNotifyLobbyMemberStatusReceivedOptions change = {
            .ApiVersion = EOS_LOBBY_ADDNOTIFYLOBBYMEMBERSTATUSRECEIVED_API_LATEST };
        room.changed = EOS_Lobby_AddNotifyLobbyMemberStatusReceived(room.lobby, &change, NULL, MemberChanged);
        EOS_P2P_AddNotifyPeerConnectionEstablishedOptions notify = {
            .ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONESTABLISHED_API_LATEST,
            .LocalUserId = room.me, .SocketId = &socket_id };
        room.established = EOS_P2P_AddNotifyPeerConnectionEstablished(room.p2p, &notify, NULL, Established);
        EOS_P2P_AddNotifyPeerConnectionRequestOptions request = {
            .ApiVersion = EOS_P2P_ADDNOTIFYPEERCONNECTIONREQUEST_API_LATEST,
            .LocalUserId = room.me, .SocketId = &socket_id };
        room.requested = EOS_P2P_AddNotifyPeerConnectionRequest(room.p2p, &request, NULL, Requested);
        if (!room.established || !room.requested || !room.changed) {
            EOS_LobbyDetails_Release(details);
            Fail("P2P SETUP FAILED", EOS_UnexpectedError);
            return;
        }
    }
    EOS_LobbyDetails_GetMemberCountOptions count = {
        .ApiVersion = EOS_LOBBYDETAILS_GETMEMBERCOUNT_API_LATEST };
    unsigned n = EOS_LobbyDetails_GetMemberCount(details, &count);
    EOS_LobbyDetails_GetLobbyOwnerOptions owner = { .ApiVersion = EOS_LOBBYDETAILS_GETLOBBYOWNER_API_LATEST };
    EOS_ProductUserId host = EOS_LobbyDetails_GetLobbyOwner(details, &owner);
    if (room.host) room.phase = LINKED;
    for (unsigned i = 0; i < n; ++i) {
        EOS_LobbyDetails_GetMemberByIndexOptions index = {
            .ApiVersion = EOS_LOBBYDETAILS_GETMEMBERBYINDEX_API_LATEST, .MemberIndex = i };
        EOS_ProductUserId id = EOS_LobbyDetails_GetMemberByIndex(details, &index);
        if (!id || id == room.me || (!room.host && id != host) || Route(id)) continue;
        int seat = 1;
        while (seat < RB_MAX_PLAYERS && room.peer[seat]) ++seat;
        if (seat >= RB_MAX_PLAYERS) break;
        room.peer[seat] = id;
        room.joined_at[seat] = now;
        if (seat > room.peers) room.peers = seat;
        if (!room.host) {
            room.phase = DIALING;
            room.status = "CONNECTING";
            room.since = now;
        }
        AcceptPeer(id);
    }
    EOS_LobbyDetails_Release(details);
}

void EosRoom_Tick(uint32_t now)
{
    if (!room.platform) return;
    EOS_Platform_Tick(room.platform);
    if (room.phase == LINKED && room.host && room.desired &&
        (room.desired != room.advertised || room.capacity != room.advertised_capacity) &&
        !room.publishing && now - room.published_at >= 500) {
        room.published_at = now;
        Publish(room.desired);
    }
    if (room.phase == DONE || (room.phase == CLOSING && now - room.since > 3000)) {
        Release();
    } else if ((room.phase == WAITING || (room.phase == LINKED && room.host && !room.frozen)) && now - room.checked >= 200) {
        room.checked = now;
        FindPeer(now);
    } else if (room.phase == DIALING) {
        /* NAT traversal and relay fallback can exceed the guest HELLO deadline.
         * Start that clock only when EOS has established the P2P route. */
        if (room.connected == (1u << room.peers)-1) room.phase = LINKED;
        else if (now - room.since > 30000) Fail("P2P TIMEOUT", EOS_TimedOut);
        else if (now - room.checked >= 500) {
            room.checked = now;
            for (int i = 1; i <= room.peers; ++i) {
                EOS_P2P_SendPacketOptions ping = { .ApiVersion = EOS_P2P_SENDPACKET_API_LATEST,
                    .LocalUserId = room.me, .RemoteUserId = room.peer[i], .SocketId = &socket_id,
                    .Channel = 1, .Data = "M", .DataLengthBytes = 1, .bAllowDelayedDelivery = EOS_TRUE,
                    .Reliability = EOS_PR_UnreliableUnordered };
                EOS_P2P_SendPacket(room.p2p, &ping);
            }
        }
    } else if ((room.phase == LOGIN || room.phase == OPENING) && now - room.since > 30000) {
        Fail("EOS TIMEOUT", EOS_TimedOut);
    }
}

const char *EosRoom_Status(void) { return room.status; }

static int SendSeat(void *u, int i, const void *data, int len)
{
    (void)u;
    if (!room.peer[i]) return -1;
    EOS_P2P_SendPacketOptions o = { .ApiVersion = EOS_P2P_SENDPACKET_API_LATEST,
        .LocalUserId = room.me, .RemoteUserId = room.peer[i], .SocketId = &socket_id,
        .Data = data, .DataLengthBytes = (uint32_t)len, .bAllowDelayedDelivery = EOS_TRUE,
        .Reliability = EOS_PR_UnreliableUnordered };
    return EOS_P2P_SendPacket(room.p2p, &o) == EOS_Success ? 0 : -1;
}

static int ReceiveSeat(void *u, int *seat, void *buf, int max)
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
        if (!(*seat = Route(sender)) || channel || size > (uint32_t)max ||
            strcmp(socket.SocketName, socket_id.SocketName)) continue;
        memcpy(buf, packet, size);
        return (int)size;
    }
    return 0;
}

NpRoutes EosRoom_Routes(void) { return (NpRoutes){ SendSeat, ReceiveSeat, Forget }; }
static int Send(void *u, const void *data, int len) { return SendSeat(u, 1, data, len); }
static int Receive(void *u, void *buf, int max)
{
    int seat;
    return ReceiveSeat(u, &seat, buf, max);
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
    for (int i = 1; i <= room.peers; ++i) {
        if (!room.peer[i]) continue;
        EOS_P2P_CloseConnectionOptions close = { .ApiVersion = EOS_P2P_CLOSECONNECTION_API_LATEST,
            .LocalUserId = room.me, .RemoteUserId = room.peer[i], .SocketId = &socket_id };
        EOS_P2P_CloseConnection(room.p2p, &close);
    }
    EOS_Lobby_LeaveLobbyOptions leave = { .ApiVersion = EOS_LOBBY_LEAVELOBBY_API_LATEST,
        .LocalUserId = room.me, .LobbyId = room.id };
    EOS_Lobby_LeaveLobby(room.lobby, &leave, NULL, Left);
}
