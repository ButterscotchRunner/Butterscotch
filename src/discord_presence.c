#include "discord_presence.h"

#ifdef ENABLE_DISCORD_RPC

#include "discord_rpc.h"
#include "gettime.h"
#include "utils.h"
#include <time.h>

typedef struct {
    bool initialized;
    uint64_t nextUpdate;
    char gameName[128];
    DiscordRichPresence presence;
} DiscordPresenceState;

static DiscordPresenceState discord;

static void onReady(MAYBE_UNUSED const DiscordUser* user) {
    Discord_UpdatePresence(&discord.presence);
}

void DiscordPresence_stop(void) {
    if (discord.initialized) {
        Discord_ClearPresence();
        Discord_Shutdown();
    }
    ZERO_STRUCT(discord);
}

void DiscordPresence_start(const char* gameName) {
    DiscordPresence_stop();
    if (gameName == nullptr || gameName[0] == '\0') gameName = "GameMaker game";
    size_t length = strlen(gameName);
    if (length >= sizeof(discord.gameName)) {
        length = sizeof(discord.gameName) - 1;
        while (length > 0 && ((unsigned char)gameName[length] & 0xC0) == 0x80) length--;
    }
    memcpy(discord.gameName, gameName, length);
    discord.gameName[length] = '\0';
    discord.presence.details = discord.gameName;
    discord.presence.startTimestamp = (int64_t)time(nullptr);
    discord.presence.largeImageKey = "butterscotch";
    discord.presence.largeImageText = "Butterscotch";

    DiscordEventHandlers handlers = {0};
    handlers.ready = onReady;
    Discord_Initialize("1566648448462360587", &handlers, 0, nullptr);
    discord.initialized = true;
}

void DiscordPresence_update(void) {
    if (!discord.initialized) return;
    uint64_t now = nowNanos();
    if (now < discord.nextUpdate) return;
    discord.nextUpdate = now + 250000000;
    Discord_RunCallbacks();
}

#endif
