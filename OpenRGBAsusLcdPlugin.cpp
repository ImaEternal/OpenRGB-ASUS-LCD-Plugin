#include "OpenRGBAsusLcdPlugin.h"
#include "AsusLcdWidget.h"

ResourceManagerInterface* OpenRGBAsusLcdPlugin::RMPointer = nullptr;

OpenRGBPluginInfo OpenRGBAsusLcdPlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;
    info.Name          = "ASUS LCD";
    info.Description   = "Control onboard LCD screens on ASUS ROG motherboards (X870E Extreme / Glacial and compatible USB panels)";
    info.Version       = VERSION_STRING;
    info.Commit        = GIT_COMMIT_ID;
    info.URL           = "https://github.com/ImaEternal/OpenRGB-ASUS-LCD-Plugin";
    info.Icon.load(":/OpenRGBAsusLcdPlugin.png");

    info.Location      = OPENRGB_PLUGIN_LOCATION_TOP;
    info.Label         = "ASUS LCD";
    info.TabIconString = "ASUS LCD";
    info.TabIcon.load(":/OpenRGBAsusLcdPlugin.png");

    return info;
}

unsigned int OpenRGBAsusLcdPlugin::GetPluginAPIVersion()
{
    return OPENRGB_PLUGIN_API_VERSION;
}

void OpenRGBAsusLcdPlugin::Load(ResourceManagerInterface* resource_manager_ptr)
{
    RMPointer = resource_manager_ptr;
}

QWidget* OpenRGBAsusLcdPlugin::GetWidget()
{
    return new AsusLcdWidget(nullptr);
}

QMenu* OpenRGBAsusLcdPlugin::GetTrayMenu()
{
    return new QMenu("ASUS LCD");
}

void OpenRGBAsusLcdPlugin::Unload()
{
    RMPointer = nullptr;
}
