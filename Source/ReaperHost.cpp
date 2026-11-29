#include "ReaperHost.h"

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wshadow", "-Wshadow-field-in-constructor", "-Wnon-virtual-dtor",
                                     "-Wzero-as-null-pointer-constant", "-Wunused-parameter")
JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4100)
#include <pluginterfaces/base/ftypes.h>
#include <pluginterfaces/base/funknown.h>

namespace tmdeq::reaper
{
using namespace Steinberg;

// From the REAPER SDK, sdk/reaper_vst3_interfaces.h (github.com/justinfrankel/reaper-sdk, zlib-style license).
class IReaperHostApplication : public FUnknown // available from IHostApplication in REAPER v5.02+
{
public:
    virtual void* PLUGIN_API getReaperApi (CStringA funcname) = 0;
    virtual void* PLUGIN_API getReaperParent (uint32 w) = 0; // parent track(=1), take(=2), project(=3), fxdsp(=4), trackchan(=5)
    virtual void* PLUGIN_API reaperExtended (uint32 call, void* parm1, void* parm2, void* parm3) = 0;
};

static const TUID reaperHostIID = INLINE_UID (0x79655E36, 0x77EE4267, 0xA573FEF7, 0x4912C27C);
} // namespace tmdeq::reaper

JUCE_END_IGNORE_WARNINGS_MSVC
JUCE_END_IGNORE_WARNINGS_GCC_LIKE

namespace tmdeq
{
ReaperHostBridge::~ReaperHostBridge()
{
    if (hostApp != nullptr)
        static_cast<reaper::IReaperHostApplication*> (hostApp)->release();
}

void ReaperHostBridge::setIHostApplication (Steinberg::FUnknown* host)
{
    if (host == nullptr)
        return;

    void* obj = nullptr;
    if (host->queryInterface (reaper::reaperHostIID, &obj) != Steinberg::kResultOk || obj == nullptr)
        return;

    if (hostApp != nullptr)
        static_cast<reaper::IReaperHostApplication*> (hostApp)->release();
    hostApp = obj;

    auto* app = static_cast<reaper::IReaperHostApplication*> (hostApp);
    getPlayPositionEx = reinterpret_cast<double (*) (void*)> (app->getReaperApi ("GetPlayPositionEx"));
    getPlayStateEx    = reinterpret_cast<int (*) (void*)>    (app->getReaperApi ("GetPlayStateEx"));
}

void* ReaperHostBridge::getProject() const
{
    // the project this FX lives in (nullptr = active project)
    return hostApp != nullptr ? static_cast<reaper::IReaperHostApplication*> (hostApp)->getReaperParent (3) : nullptr;
}

bool ReaperHostBridge::getAudiblePlayPosition (double& seconds) const
{
    if (! isAvailable())
        return false;

    auto* proj = getProject();
    const int state = getPlayStateEx (proj); // &1 playing, &2 paused, &4 recording
    if ((state & 2) != 0 || (state & (1 | 4)) == 0)
        return false;

    seconds = getPlayPositionEx (proj);
    return std::isfinite (seconds);
}
} // namespace tmdeq
