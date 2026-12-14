// Standalone Metamod plugin for testing both interface registrations in CS2.
#include <playerslot.h>
#include <cstring>
#include <ISmmPlugin.h>

#include "IGameFixes.h"
#include <cstdio>

extern bool TestLegacyInterface(ISmmAPI& api);

namespace
{
class ApiProbe final : public ISmmPlugin
{
public:
    bool Load(PluginId id, ISmmAPI* ismm, char* error, size_t maxlen, bool late) override
    {
        int status = META_IFACE_FAILED;
        auto* modern = static_cast<IGameFixes002*>(ismm->MetaFactory(GAMEFIXES_INTERFACE_VERSION_002, &status, nullptr));
        constexpr uint64_t testAccount = 76561197960265729ULL;
        if (!TestLegacyInterface(*ismm) || !modern || status != META_IFACE_OK ||
            modern->ServerListPlayersHide(0) ||
            !modern->ServerListPlayersHide(testAccount) ||
            modern->ServerListPlayersHide(testAccount) ||
            !modern->ServerListPlayersShow(testAccount) ||
            modern->ServerListPlayersShow(testAccount) ||
            ismm->MetaFactory("IGameFixes999", nullptr, nullptr))
        {
            std::snprintf(error, maxlen, "GameFixes ABI or hide/show check failed");
            return false;
        }
        ismm->LogMsg(this, "GameFixes ABI probe passed");
        return true;
    }

    bool Unload(char*, size_t) override { return true; }
    const char* GetAuthor() override { return "GameFixes"; }
    const char* GetName() override { return "GameFixes ABI Probe"; }
    const char* GetDescription() override { return "Tests both interface versions"; }
    const char* GetURL() override { return ""; }
    const char* GetLicense() override { return "GPLv3"; }
    const char* GetVersion() override { return "1"; }
    const char* GetDate() override { return __DATE__; }
    const char* GetLogTag() override { return "GameFixesTest"; }
};
ApiProbe probe;
}
PLUGIN_EXPOSE(ApiProbe, probe)
