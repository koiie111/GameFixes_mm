#include <playerslot.h>
#include <cstring>
#include <ISmmPlugin.h>
#include "IGameFixesLegacy.h"

bool TestLegacyInterface(ISmmAPI& api)
{
    int status = META_IFACE_FAILED;
    auto* legacy = static_cast<IGameFixes*>(api.MetaFactory(GAMEFIXES_INTERFACE_VERSION, &status, nullptr));
    return legacy && status == META_IFACE_OK && !legacy->SteamBanAllowAccount(0) &&
        !legacy->SteamBanDisallowAccount(0);
}
