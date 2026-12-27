#ifndef ASUSLCDPROTOCOL_H
#define ASUSLCDPROTOCOL_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <vector>

namespace AsusLcd
{

constexpr uint16_t ASUS_VENDOR_ID   = 0x0B05;
constexpr uint8_t  REPORT_ID        = 0xEC;
constexpr size_t   PACKET_LEN       = 65;
constexpr uint8_t  BULK_EP_OUT      = 0x02;
constexpr size_t   BULK_CHUNK_SIZE  = 4096;

struct BoardProfile
{
    QString  name;
    uint16_t vid;
    uint16_t pid;
    int      width;
    int      height;
    bool     verified;
};

enum class FitMode
{
    Cover = 0,
    Fit,
    Stretch
};

enum class HwLayout : uint8_t
{
    Single = 0,
    Dual   = 1,
    Triple = 2,
    Multi  = 4
};

enum class DisplayModeType
{
    Off = 0,
    DefaultWallpaper,
    CustomSlot,
    Animation,
    HardwareMonitor
};

struct DetectedDevice
{
    QString  name;
    uint16_t vid;
    uint16_t pid;
    int      width;
    int      height;
    bool     verified;
};

struct ProfileState
{
    uint16_t vid              = 0x0B05;
    uint16_t pid              = 0x1D93;
    int      width            = 720;
    int      height           = 1280;
    QString  imagePath;
    int      fitMode          = 0;
    int      quality          = 90;
    int      slot             = 0;
    int      mode             = static_cast<int>(DisplayModeType::CustomSlot);
    int      modeIndex        = 0;
    int      brightness       = 80;
    bool     standbyWallpaper = false;
    QString  lastFlashedKey;

    nlohmann::json toJson(bool includeFlashKey = false) const;
    static ProfileState fromJson(const nlohmann::json& j);
};

QString computeImageFingerprint(const QString& path, int w, int h, int fitMode, int quality, int slot);

const std::vector<BoardProfile>& knownBoards();
const BoardProfile* findBoard(uint16_t vid, uint16_t pid);
std::vector<DetectedDevice> enumerateDevices();

QImage processImage(const QImage& src, int targetW, int targetH, FitMode mode);
QByteArray encodeToJpeg(const QImage& img, int quality, QString* errorOut = nullptr);
void patchJfifComponentIds(QByteArray& jpeg);

class DeviceController
{
public:
    DeviceController() = default;
    ~DeviceController();

    DeviceController(const DeviceController&) = delete;
    DeviceController& operator=(const DeviceController&) = delete;

    bool open(uint16_t vid, uint16_t pid, QString* errorOut = nullptr);
    bool openHidOnly(uint16_t vid, uint16_t pid, QString* errorOut = nullptr);
    void close();
    bool isOpen() const;
    bool isHidOpen() const;
    bool sendSync(QString* errorOut = nullptr);

    bool setMode(DisplayModeType mode, uint8_t index = 0, QString* errorOut = nullptr);
    bool setBrightness(uint8_t level, bool standbyWallpaper = false, QString* errorOut = nullptr);
    bool initHwMonitor(HwLayout layout, uint8_t theme, QString* errorOut = nullptr);
    bool updateTelemetrySlot(uint8_t slot, const QString& label, const QString& value, QString* errorOut = nullptr);
    bool deleteCustomSlot(uint8_t slot, QString* errorOut = nullptr);
    bool uploadAndDisplayJpeg(const QByteArray& jpegData, uint8_t targetSlot, QString* errorOut = nullptr);

private:
    struct Impl;
    Impl* impl_ = nullptr;

    bool sendHidPacket(const uint8_t* packet, QString* errorOut);
    void drainHid();
    bool waitForReport(int timeoutMs, const uint8_t* prefix, size_t prefixLen, int checkIdx3 = -1);
};

} // namespace AsusLcd

#endif // ASUSLCDPROTOCOL_H
