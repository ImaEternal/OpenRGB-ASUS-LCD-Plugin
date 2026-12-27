#ifndef OPENRGBASUSLCDPLUGIN_H
#define OPENRGBASUSLCDPLUGIN_H

#include "AsusLcdProtocol.h"
#include "OpenRGBPluginInterface.h"

#include <QAbstractNativeEventFilter>
#include <QMenu>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtPlugin>
#include <QWidget>

#include <mutex>
#include <thread>

class AsusLcdWidget;

class OpenRGBAsusLcdPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "OpenRGBAsusLcdPlugin.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    OpenRGBAsusLcdPlugin() = default;
    ~OpenRGBAsusLcdPlugin() override;

    OpenRGBPluginInfo GetPluginInfo() override;
    unsigned int      GetPluginAPIVersion() override;

    void     Load(OpenRGBPluginAPIInterface* plugin_api_ptr) override;
    QWidget* GetWidget() override;
    QMenu*   GetTrayMenu() override;
    void     Unload() override;
    void     OnProfileAboutToLoad() override;
    void     OnProfileLoad(nlohmann::json profile_data) override;
    nlohmann::json OnProfileSave() override;
    unsigned char* OnSDKCommand(unsigned int pkt_id, unsigned char* pkt_data, unsigned int* pkt_size) override;
    void     ProfileManagerUpdated(unsigned int update_reason) override;
    void     ResourceManagerUpdated(unsigned int update_reason) override;
    void     SettingsManagerUpdated(unsigned int update_reason) override;

    static OpenRGBPluginAPIInterface* APIPointer;

    void scheduleWakeReapply();

private:
    void saveSettingsLocked();
    void applyStateToHardware(AsusLcd::ProfileState state);
    void sendKeepaliveTick();

    QPointer<AsusLcdWidget>     widget_;
    std::mutex                  stateMutex_;
    std::mutex                  hwMutex_;
    AsusLcd::ProfileState       currentState_;
    std::thread                 applyThread_;
    QTimer*                     keepaliveTimer_ = nullptr;
    QAbstractNativeEventFilter* powerFilter_    = nullptr;
};

#endif // OPENRGBASUSLCDPLUGIN_H
