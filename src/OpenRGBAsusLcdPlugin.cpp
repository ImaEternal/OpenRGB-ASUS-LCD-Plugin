#include "OpenRGBAsusLcdPlugin.h"
#include "AsusLcdWidget.h"

#include <QCoreApplication>
#include <QImageReader>
#include <QMetaObject>

#ifdef Q_OS_WIN
#include <windows.h>
#include <powrprof.h>
#endif

namespace
{
const char* SETTINGS_KEY = "ASUS_LCD";

#ifdef Q_OS_WIN
class WinPowerWakeFilter : public QAbstractNativeEventFilter
{
public:
    explicit WinPowerWakeFilter(OpenRGBAsusLcdPlugin* owner) : owner_(owner) {}

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr*) override
    {
        if (eventType != "windows_generic_MSG" || !message || !owner_)
        {
            return false;
        }
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_POWERBROADCAST)
        {
            if (msg->wParam == PBT_APMRESUMEAUTOMATIC || msg->wParam == PBT_APMRESUMESUSPEND)
            {
                owner_->scheduleWakeReapply();
            }
            else if (msg->wParam == PBT_POWERSETTINGCHANGE && msg->lParam != 0)
            {
                auto* ps = reinterpret_cast<POWERBROADCAST_SETTING*>(msg->lParam);
                if (IsEqualGUID(ps->PowerSetting, GUID_CONSOLE_DISPLAY_STATE) && ps->DataLength >= sizeof(DWORD))
                {
                    DWORD state = *reinterpret_cast<DWORD*>(ps->Data);
                    if (state != 0)
                    {
                        owner_->scheduleWakeReapply();
                    }
                }
            }
        }
        return false;
    }

private:
    OpenRGBAsusLcdPlugin* owner_;
};
#endif

} // namespace

OpenRGBPluginAPIInterface* OpenRGBAsusLcdPlugin::APIPointer = nullptr;

OpenRGBAsusLcdPlugin::~OpenRGBAsusLcdPlugin()
{
    Unload();
}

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

void OpenRGBAsusLcdPlugin::saveSettingsLocked()
{
    if (!APIPointer) return;
    APIPointer->SetSettings(SETTINGS_KEY, currentState_.toJson(true));
    APIPointer->SaveSettings();
}

void OpenRGBAsusLcdPlugin::Load(OpenRGBPluginAPIInterface* plugin_api_ptr)
{
    APIPointer = plugin_api_ptr;
    if (APIPointer)
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        nlohmann::json saved = APIPointer->GetSettings(SETTINGS_KEY);
        if (saved.is_object())
        {
            currentState_ = AsusLcd::ProfileState::fromJson(saved);
        }
    }

    if (!keepaliveTimer_)
    {
        keepaliveTimer_ = new QTimer(this);
        keepaliveTimer_->setInterval(15000);
        connect(keepaliveTimer_, &QTimer::timeout, this, &OpenRGBAsusLcdPlugin::sendKeepaliveTick);
        keepaliveTimer_->start();
    }

#ifdef Q_OS_WIN
    if (!powerFilter_ && QCoreApplication::instance())
    {
        powerFilter_ = new WinPowerWakeFilter(this);
        QCoreApplication::instance()->installNativeEventFilter(powerFilter_);
    }
#endif
}

QWidget* OpenRGBAsusLcdPlugin::GetWidget()
{
    AsusLcd::ProfileState initial;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        initial = currentState_;
    }

    auto* w = new AsusLcdWidget(initial, nullptr);
    widget_ = w;

    QObject::connect(w, &AsusLcdWidget::stateChanged, this, [this](const AsusLcd::ProfileState& updated) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        QString prevFlashKey = currentState_.lastFlashedKey;
        currentState_ = updated;
        if (currentState_.lastFlashedKey.isEmpty() && !prevFlashKey.isEmpty())
        {
            currentState_.lastFlashedKey = prevFlashKey;
        }
        saveSettingsLocked();
    });

    return w;
}

QMenu* OpenRGBAsusLcdPlugin::GetTrayMenu()
{
    return new QMenu("ASUS LCD");
}

void OpenRGBAsusLcdPlugin::Unload()
{
    if (keepaliveTimer_)
    {
        keepaliveTimer_->stop();
        delete keepaliveTimer_;
        keepaliveTimer_ = nullptr;
    }

    if (powerFilter_)
    {
        if (QCoreApplication::instance())
        {
            QCoreApplication::instance()->removeNativeEventFilter(powerFilter_);
        }
        delete powerFilter_;
        powerFilter_ = nullptr;
    }

    if (applyThread_.joinable())
    {
        applyThread_.join();
    }
    APIPointer = nullptr;
}

void OpenRGBAsusLcdPlugin::scheduleWakeReapply()
{
    QTimer::singleShot(1500, this, [this]() {
        AsusLcd::ProfileState stateCopy;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            stateCopy = currentState_;
        }
        if (static_cast<AsusLcd::DisplayModeType>(stateCopy.mode) == AsusLcd::DisplayModeType::Off)
        {
            return;
        }
        if (applyThread_.joinable())
        {
            applyThread_.join();
        }
        applyThread_ = std::thread(&OpenRGBAsusLcdPlugin::applyStateToHardware, this, stateCopy);
    });
}

void OpenRGBAsusLcdPlugin::sendKeepaliveTick()
{
    AsusLcd::ProfileState stateCopy;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        stateCopy = currentState_;
    }
    if (static_cast<AsusLcd::DisplayModeType>(stateCopy.mode) == AsusLcd::DisplayModeType::Off)
    {
        return;
    }

    std::unique_lock<std::mutex> hwLock(hwMutex_, std::try_to_lock);
    if (!hwLock.owns_lock()) return;

    AsusLcd::DeviceController dev;
    if (dev.openHidOnly(stateCopy.vid, stateCopy.pid))
    {
        dev.sendSync();
    }
}

void OpenRGBAsusLcdPlugin::OnProfileAboutToLoad() {}

void OpenRGBAsusLcdPlugin::OnProfileLoad(nlohmann::json profile_data)
{
    if (!profile_data.is_object()) return;

    AsusLcd::ProfileState incoming = AsusLcd::ProfileState::fromJson(profile_data);
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        incoming.lastFlashedKey = currentState_.lastFlashedKey;
        currentState_ = incoming;
        saveSettingsLocked();
    }

    if (widget_)
    {
        QPointer<AsusLcdWidget> wPtr = widget_;
        QMetaObject::invokeMethod(wPtr.data(), [wPtr, incoming]() {
            if (wPtr) wPtr->applyState(incoming);
        }, Qt::QueuedConnection);
    }

    if (applyThread_.joinable())
    {
        applyThread_.join();
    }
    applyThread_ = std::thread(&OpenRGBAsusLcdPlugin::applyStateToHardware, this, incoming);
}

void OpenRGBAsusLcdPlugin::applyStateToHardware(AsusLcd::ProfileState state)
{
    std::lock_guard<std::mutex> hwLock(hwMutex_);

    auto modeType = static_cast<AsusLcd::DisplayModeType>(state.mode);
    QString err;

    if (modeType == AsusLcd::DisplayModeType::CustomSlot && !state.imagePath.isEmpty())
    {
        uint8_t targetSlot = static_cast<uint8_t>(state.slot);
        QString fp = AsusLcd::computeImageFingerprint(
            state.imagePath, state.width, state.height, state.fitMode, state.quality, targetSlot
        );

        bool needsUpload = !fp.isEmpty() && (fp != state.lastFlashedKey);
        if (needsUpload)
        {
            QImageReader reader(state.imagePath);
            reader.setAutoTransform(true);
            QImage img = reader.read();
            if (!img.isNull())
            {
                AsusLcd::DeviceController bulkDev;
                if (bulkDev.open(state.vid, state.pid, &err))
                {
                    QImage processed = AsusLcd::processImage(
                        img, state.width, state.height, static_cast<AsusLcd::FitMode>(state.fitMode)
                    );
                    QByteArray jpeg = AsusLcd::encodeToJpeg(processed, state.quality, &err);
                    if (!jpeg.isEmpty() && bulkDev.uploadAndDisplayJpeg(jpeg, targetSlot, &err))
                    {
                        bulkDev.setBrightness(static_cast<uint8_t>(state.brightness), state.standbyWallpaper, &err);
                        std::lock_guard<std::mutex> lock(stateMutex_);
                        currentState_.lastFlashedKey = fp;
                        saveSettingsLocked();
                        if (widget_)
                        {
                            widget_->appendExternalLog(QStringLiteral("Profile applied: uploaded image to slot %1.").arg(targetSlot));
                        }
                        return;
                    }
                }
            }
        }

        AsusLcd::DeviceController hidDev;
        if (!hidDev.openHidOnly(state.vid, state.pid, &err))
        {
            if (widget_) widget_->appendExternalLog(QStringLiteral("Profile apply failed: %1").arg(err));
            return;
        }
        hidDev.setMode(AsusLcd::DisplayModeType::CustomSlot, targetSlot, &err);
        hidDev.setBrightness(static_cast<uint8_t>(state.brightness), state.standbyWallpaper, &err);
        if (widget_)
        {
            widget_->appendExternalLog(QStringLiteral("Profile applied: active custom slot %1.").arg(targetSlot));
        }
        return;
    }

    AsusLcd::DeviceController hidDev;
    if (!hidDev.openHidOnly(state.vid, state.pid, &err))
    {
        if (widget_) widget_->appendExternalLog(QStringLiteral("Profile apply failed: %1").arg(err));
        return;
    }
    hidDev.setMode(modeType, static_cast<uint8_t>(state.modeIndex), &err);
    hidDev.setBrightness(static_cast<uint8_t>(state.brightness), state.standbyWallpaper, &err);
    if (widget_)
    {
        widget_->appendExternalLog(QStringLiteral("Profile applied: mode %1 (index %2).").arg(state.mode).arg(state.modeIndex));
    }
}

nlohmann::json OpenRGBAsusLcdPlugin::OnProfileSave()
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    return currentState_.toJson(false);
}

unsigned char* OpenRGBAsusLcdPlugin::OnSDKCommand(unsigned int, unsigned char*, unsigned int*) { return nullptr; }
void OpenRGBAsusLcdPlugin::ProfileManagerUpdated(unsigned int) {}
void OpenRGBAsusLcdPlugin::ResourceManagerUpdated(unsigned int) {}
void OpenRGBAsusLcdPlugin::SettingsManagerUpdated(unsigned int) {}
