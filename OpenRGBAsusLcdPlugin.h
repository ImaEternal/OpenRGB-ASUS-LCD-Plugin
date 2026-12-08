#ifndef OPENRGBASUSLCDPLUGIN_H
#define OPENRGBASUSLCDPLUGIN_H

#include "OpenRGBPluginInterface.h"
#include "ResourceManagerInterface.h"

#include <QMenu>
#include <QObject>
#include <QtPlugin>
#include <QWidget>

class OpenRGBAsusLcdPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID)
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    OpenRGBAsusLcdPlugin() = default;
    ~OpenRGBAsusLcdPlugin() override = default;

    OpenRGBPluginInfo GetPluginInfo() override;
    unsigned int      GetPluginAPIVersion() override;

    void     Load(ResourceManagerInterface* resource_manager_ptr) override;
    QWidget* GetWidget() override;
    QMenu*   GetTrayMenu() override;
    void     Unload() override;

    static ResourceManagerInterface* RMPointer;
};

#endif // OPENRGBASUSLCDPLUGIN_H
