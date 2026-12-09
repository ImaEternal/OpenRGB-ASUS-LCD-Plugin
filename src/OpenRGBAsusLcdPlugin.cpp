#include "OpenRGBAsusLcdPlugin.h"
#include "AsusLcdWidget.h"

#include <QImageReader>
#include <QMetaObject>

namespace
{
const char* SETTINGS_KEY = "ASUS_LCD";
}

OpenRGBPluginAPIInterface* OpenRGBAsusLcdPlugin::APIPointer = nullptr;

OpenRGBAsusLcdPlugin::~OpenRGBAsusLcdPlugin()
{
    if (applyThread_.joinable())
    {
        applyThread_.join();
    }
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
    if (applyThread_.joinable())
    {
        applyThread_.join();
    }
    APIPointer = nullptr;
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

    AsusLcd::DeviceController dev;
    QString err;
    if (!dev.open(state.vid, state.pid, &err))
    {
        if (widget_) widget_->appendExternalLog(QStringLiteral("Profile apply failed: %1").arg(err));
        return;
    }

    dev.setBrightness(static_cast<uint8_t>(state.brightness), state.standbyWallpaper, &err);

    auto modeType = static_cast<AsusLcd::DisplayModeType>(state.mode);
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
                QImage processed = AsusLcd::processImage(
                    img, state.width, state.height, static_cast<AsusLcd::FitMode>(state.fitMode)
                );
                QByteArray jpeg = AsusLcd::encodeToJpeg(processed, state.quality, &err);
                if (!jpeg.isEmpty() && dev.uploadAndDisplayJpeg(jpeg, targetSlot, &err))
                {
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

        if (dev.setMode(AsusLcd::DisplayModeType::CustomSlot, targetSlot, &err))
        {
            if (widget_)
            {
                widget_->appendExternalLog(QStringLiteral("Profile applied: active custom slot %1.").arg(targetSlot));
            }
        }
        return;
    }

    if (dev.setMode(modeType, static_cast<uint8_t>(state.modeIndex), &err) && widget_)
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
