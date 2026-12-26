#include "steam/steam_api.h"
#include "steam/steam_gameserver.h"

// optional SDK consumers remain in the game and UI even under NO_STEAM.
// report unavailable services. No user identity, network session or callbacks.
S_API bool       SteamAPI_InitSafe()                                                                       {
    return false;
}

S_API HSteamPipe SteamAPI_GetHSteamPipe()                                                                  {
    return 0;
}

S_API HSteamUser SteamAPI_GetHSteamUser()                                                                  {
    return 0;
}

S_API HSteamUser SteamGameServer_GetHSteamUser()                                                           {
    return 0;
}

S_API uint32     SteamGameServer_GetIPCCallCount()                                                         {
    return 0;
}

S_API bool       SteamInternal_GameServer_Init(uint32, uint16, uint16, uint16, EServerMode, const char*)   {
    return false;
}

S_API void*      SteamInternal_ContextInit(void* data)                                                     {
    // accessors dereference the address of their third, initially null, slot.
    return static_cast<void**>(data) + 2;
}

S_API void*      SteamInternal_CreateInterface(const char*)                                                {
    return nullptr;
}

S_API void*      SteamInternal_FindOrCreateUserInterface(HSteamUser, const char*)                           {
    return nullptr;
}

S_API void*      SteamInternal_FindOrCreateGameServerInterface(HSteamUser, const char*)                     {
    return nullptr;
}

S_API void       SteamAPI_RegisterCallResult(CCallbackBase*, SteamAPICall_t)                               {}
S_API void       SteamAPI_UnregisterCallResult(CCallbackBase*, SteamAPICall_t)                             {}
S_API void       SteamAPI_RegisterCallback(CCallbackBase*, int)                                            {}
S_API void       SteamAPI_UnregisterCallback(CCallbackBase*)                                               {}
S_API void       SteamAPI_SetTryCatchCallbacks(bool)                                                       {}
S_API void       SteamGameServer_RunCallbacks()                                                            {}
S_API void       SteamGameServer_Shutdown()                                                                {}
