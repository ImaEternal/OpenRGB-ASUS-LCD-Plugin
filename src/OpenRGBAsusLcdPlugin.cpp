#include "OpenRGBAsusLcdPlugin.h"
#include "AsusLcdWidget.h"

OpenRGBPluginAPIInterface* OpenRGBAsusLcdPlugin::APIPointer = nullptr;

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

void OpenRGBAsusLcdPlugin::Load(OpenRGBPluginAPIInterface* plugin_api_ptr)
{
    APIPointer = plugin_api_ptr;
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
    APIPointer = nullptr;
}

void OpenRGBAsusLcdPlugin::OnProfileAboutToLoad() {}
void OpenRGBAsusLcdPlugin::OnProfileLoad(nlohmann::json) {}
nlohmann::json OpenRGBAsusLcdPlugin::OnProfileSave() { return nlohmann::json::object(); }
unsigned char* OpenRGBAsusLcdPlugin::OnSDKCommand(unsigned int, unsigned char*, unsigned int*) { return nullptr; }
void OpenRGBAsusLcdPlugin::ProfileManagerUpdated(unsigned int) {}
void OpenRGBAsusLcdPlugin::ResourceManagerUpdated(unsigned int) {}
void OpenRGBAsusLcdPlugin::SettingsManagerUpdated(unsigned int) {}
