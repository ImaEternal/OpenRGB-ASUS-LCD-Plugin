#include "AsusLcdProtocol.h"

#include <QBuffer>
#include <QDateTime>
#include <QFileInfo>
#include <QPainter>
#include <QThread>
#include <QElapsedTimer>

#include <hidapi.h>
#include <libusb.h>

#include <algorithm>
#include <cstring>

namespace AsusLcd
{

const std::vector<BoardProfile>& knownBoards()
{
    static const std::vector<BoardProfile> boards = {
        { QStringLiteral("ASUS ROG Crosshair X870E Glacial"), 0x0B05, 0x1D93, 720, 1280, true },
        { QStringLiteral("ASUS ROG Crosshair X870E Extreme"), 0x0B05, 0x1C83, 720, 1280, true }
    };
    return boards;
}

const BoardProfile* findBoard(uint16_t vid, uint16_t pid)
{
    for (const auto& board : knownBoards())
    {
        if (board.vid == vid && board.pid == pid)
        {
            return &board;
        }
    }
    return nullptr;
}

std::vector<DetectedDevice> enumerateDevices()
{
    std::vector<DetectedDevice> found;
    if (hid_init() != 0)
    {
        return found;
    }

    struct hid_device_info* devs = hid_enumerate(ASUS_VENDOR_ID, 0x0000);
    for (struct hid_device_info* cur = devs; cur != nullptr; cur = cur->next)
    {
        for (const auto& board : knownBoards())
        {
            if (cur->vendor_id == board.vid && cur->product_id == board.pid)
            {
                bool already = std::any_of(found.begin(), found.end(), [&](const DetectedDevice& d) {
                    return d.vid == board.vid && d.pid == board.pid;
                });
                if (!already)
                {
                    found.push_back({ board.name, board.vid, board.pid, board.width, board.height, board.verified });
                }
            }
        }
    }
    hid_free_enumeration(devs);
    return found;
}

QImage processImage(const QImage& src, int targetW, int targetH, FitMode mode)
{
    if (src.isNull() || targetW <= 0 || targetH <= 0)
    {
        return QImage();
    }

    // Composite alpha onto black so transparent PNG/WEBP regions render cleanly
    QImage composited(src.size(), QImage::Format_RGB888);
    composited.fill(Qt::black);
    {
        QPainter p(&composited);
        p.drawImage(0, 0, src);
    }

    if (mode == FitMode::Stretch)
    {
        return composited.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (mode == FitMode::Fit)
    {
        QImage scaled = composited.scaled(targetW, targetH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QImage canvas(targetW, targetH, QImage::Format_RGB888);
        canvas.fill(Qt::black);
        QPainter painter(&canvas);
        int x = (targetW - scaled.width()) / 2;
        int y = (targetH - scaled.height()) / 2;
        painter.drawImage(x, y, scaled);
        return canvas;
    }

    // Cover: scale to fill, then center-crop
    QImage scaled = composited.scaled(targetW, targetH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    int x = std::max(0, (scaled.width() - targetW) / 2);
    int y = std::max(0, (scaled.height() - targetH) / 2);
    return scaled.copy(x, y, targetW, targetH);
}

void patchJfifComponentIds(QByteArray& jpeg)
{
    uint8_t* data = reinterpret_cast<uint8_t*>(jpeg.data());
    int len = static_cast<int>(jpeg.size());
    int i = 0;

    while (i + 1 < len)
    {
        if (data[i] != 0xFF)
        {
            ++i;
            continue;
        }
        while (i + 1 < len && data[i + 1] == 0xFF)
        {
            ++i;
        }
        if (i + 1 >= len) break;

        uint8_t marker = data[i + 1];
        if (marker == 0x00 || marker == 0x01 || marker == 0xD8 || marker == 0xD9 ||
            (marker >= 0xD0 && marker <= 0xD7))
        {
            i += 2;
            continue;
        }
        if (i + 3 >= len)
        {
            break;
        }
        int segLen = (static_cast<int>(data[i + 2]) << 8) | static_cast<int>(data[i + 3]);
        if (marker == 0xC0 && i + 9 < len)
        {
            int numComp = data[i + 9];
            for (int c = 0; c < numComp; ++c)
            {
                int off = i + 10 + c * 3;
                if (off < len && data[off] == static_cast<uint8_t>(c))
                {
                    data[off] = static_cast<uint8_t>(c + 1);
                }
            }
        }
        else if (marker == 0xDA && i + 4 < len)
        {
            int numComp = data[i + 4];
            for (int c = 0; c < numComp; ++c)
            {
                int off = i + 5 + c * 2;
                if (off < len && data[off] == static_cast<uint8_t>(c))
                {
                    data[off] = static_cast<uint8_t>(c + 1);
                }
            }
            break;
        }
        i += 2 + segLen;
    }
}

QByteArray encodeToJpeg(const QImage& img, int quality, QString* errorOut)
{
    QByteArray out;
    QBuffer buffer(&out);
    if (!buffer.open(QIODevice::WriteOnly))
    {
        if (errorOut) *errorOut = QStringLiteral("Failed to open memory buffer for JPEG encoding.");
        return out;
    }

    int q = std::clamp(quality, 1, 100);
    if (!img.save(&buffer, "JPEG", q))
    {
        if (errorOut) *errorOut = QStringLiteral("Qt JPEG encoder failed.");
        return QByteArray();
    }

    patchJfifComponentIds(out);
    return out;
}

static void initPacket(uint8_t* pkt)
{
    std::memset(pkt, 0, PACKET_LEN);
    pkt[0] = REPORT_ID;
}

struct DeviceController::Impl
{
    hid_device*           hid        = nullptr;
    libusb_context*       usbCtx     = nullptr;
    libusb_device_handle* usbDev     = nullptr;
    bool                  usbClaimed = false;
};

DeviceController::~DeviceController()
{
    close();
}

bool DeviceController::isOpen() const
{
    return impl_ && impl_->hid && impl_->usbDev;
}

bool DeviceController::isHidOpen() const
{
    return impl_ && impl_->hid;
}

void DeviceController::close()
{
    if (!impl_) return;

    if (impl_->hid)
    {
        hid_close(impl_->hid);
        impl_->hid = nullptr;
    }
    if (impl_->usbDev)
    {
        if (impl_->usbClaimed)
        {
            libusb_release_interface(impl_->usbDev, 0);
            impl_->usbClaimed = false;
        }
        libusb_close(impl_->usbDev);
        impl_->usbDev = nullptr;
    }
    if (impl_->usbCtx)
    {
        libusb_exit(impl_->usbCtx);
        impl_->usbCtx = nullptr;
    }
    delete impl_;
    impl_ = nullptr;
}

bool DeviceController::openHidOnly(uint16_t vid, uint16_t pid, QString* errorOut)
{
    close();

    if (hid_init() != 0)
    {
        if (errorOut) *errorOut = QStringLiteral("hid_init() failed.");
        return false;
    }

    impl_ = new Impl();

    struct hid_device_info* devs = hid_enumerate(vid, pid);
    struct hid_device_info* chosen = nullptr;
    for (struct hid_device_info* cur = devs; cur != nullptr; cur = cur->next)
    {
        if (cur->interface_number == 1 || cur->interface_number == -1)
        {
            chosen = cur;
            break;
        }
    }
    if (!chosen && devs)
    {
        chosen = devs;
    }

    if (chosen && chosen->path)
    {
        impl_->hid = hid_open_path(chosen->path);
    }
    hid_free_enumeration(devs);

    if (!impl_->hid)
    {
        impl_->hid = hid_open(vid, pid, nullptr);
    }
    if (!impl_->hid)
    {
        if (errorOut) *errorOut = QStringLiteral("Failed to open HID interface for %1:%2.")
            .arg(vid, 4, 16, QLatin1Char('0')).arg(pid, 4, 16, QLatin1Char('0'));
        close();
        return false;
    }
    return true;
}

bool DeviceController::open(uint16_t vid, uint16_t pid, QString* errorOut)
{
    if (!openHidOnly(vid, pid, errorOut))
    {
        return false;
    }

    if (libusb_init(&impl_->usbCtx) != 0)
    {
        if (errorOut) *errorOut = QStringLiteral("libusb_init() failed.");
        close();
        return false;
    }

    impl_->usbDev = libusb_open_device_with_vid_pid(impl_->usbCtx, vid, pid);
    if (!impl_->usbDev)
    {
        if (errorOut) *errorOut = QStringLiteral("Failed to open USB Bulk device %1:%2 (check WinUSB/libusb driver or permissions).")
            .arg(vid, 4, 16, QLatin1Char('0')).arg(pid, 4, 16, QLatin1Char('0'));
        close();
        return false;
    }

    libusb_set_auto_detach_kernel_driver(impl_->usbDev, 1);
    int rc = libusb_claim_interface(impl_->usbDev, 0);
    if (rc != 0)
    {
        if (errorOut) *errorOut = QStringLiteral("Failed to claim USB interface 0: %1").arg(libusb_error_name(rc));
        close();
        return false;
    }
    impl_->usbClaimed = true;

    return true;
}

bool DeviceController::sendHidPacket(const uint8_t* packet, QString* errorOut)
{
    if (!impl_ || !impl_->hid)
    {
        if (errorOut) *errorOut = QStringLiteral("HID device not open.");
        return false;
    }
    int written = hid_write(impl_->hid, packet, PACKET_LEN);
    if (written < 0)
    {
        if (errorOut) *errorOut = QStringLiteral("hid_write() failed.");
        return false;
    }
    QThread::msleep(5);
    return true;
}

void DeviceController::drainHid()
{
    if (!impl_ || !impl_->hid) return;
    uint8_t buf[PACKET_LEN];
    while (hid_read_timeout(impl_->hid, buf, sizeof(buf), 20) > 0) {}
}

bool DeviceController::waitForReport(int timeoutMs, const uint8_t* prefix, size_t prefixLen, int checkIdx3)
{
    if (!impl_ || !impl_->hid) return false;
    uint8_t buf[PACKET_LEN];
    QElapsedTimer timer;
    timer.start();

    while (timer.elapsed() < timeoutMs)
    {
        int n = hid_read_timeout(impl_->hid, buf, sizeof(buf), 50);
        if (n < 0)
        {
            return false;
        }
        if (n >= static_cast<int>(prefixLen))
        {
            if (std::memcmp(buf, prefix, prefixLen) == 0)
            {
                if (checkIdx3 < 0 || (n >= 4 && buf[3] == static_cast<uint8_t>(checkIdx3)))
                {
                    return true;
                }
            }
        }
    }
    return false;
}

bool DeviceController::setMode(DisplayModeType mode, uint8_t index, QString* errorOut)
{
    uint8_t sync[PACKET_LEN];
    initPacket(sync);
    sync[1] = 0xDC;
    if (!sendHidPacket(sync, errorOut)) return false;

    uint8_t pkt[PACKET_LEN];
    initPacket(pkt);
    pkt[1] = 0x51;

    switch (mode)
    {
    case DisplayModeType::Off:
        pkt[2] = 0x00;
        break;
    case DisplayModeType::DefaultWallpaper:
        pkt[2] = 0x11;
        pkt[3] = 0x00;
        pkt[4] = index;
        break;
    case DisplayModeType::CustomSlot:
        pkt[2] = 0x11;
        pkt[3] = 0x01;
        pkt[4] = index;
        break;
    case DisplayModeType::Animation:
        pkt[2] = 0x14;
        pkt[3] = 0x00;
        pkt[4] = index;
        break;
    case DisplayModeType::HardwareMonitor:
        pkt[2] = 0x21;
        break;
    }

    if (!sendHidPacket(pkt, errorOut)) return false;
    drainHid();
    return true;
}

bool DeviceController::sendSync(QString* errorOut)
{
    uint8_t sync[PACKET_LEN];
    initPacket(sync);
    sync[1] = 0xDC;
    if (!sendHidPacket(sync, errorOut)) return false;
    drainHid();
    return true;
}

bool DeviceController::setBrightness(uint8_t level, bool standbyWallpaper, QString* errorOut)
{
    if (!sendSync(errorOut)) return false;

    uint8_t val = std::min<uint8_t>(level, 100);
    uint8_t pkt[PACKET_LEN];
    initPacket(pkt);
    pkt[1]  = 0x5C;
    pkt[2]  = 0x01;
    pkt[5]  = val;
    pkt[9]  = val;
    pkt[10] = 0x14;
    pkt[15] = val;
    pkt[16] = standbyWallpaper ? 0x14 : 0x00;
    if (!sendHidPacket(pkt, errorOut)) return false;
    drainHid();
    return true;
}

bool DeviceController::initHwMonitor(HwLayout layout, uint8_t theme, QString* errorOut)
{
    uint8_t sync[PACKET_LEN];
    initPacket(sync);
    sync[1] = 0xDC;
    if (!sendHidPacket(sync, errorOut)) return false;

    uint8_t pkt[PACKET_LEN];
    initPacket(pkt);
    pkt[1] = 0x52;
    pkt[2] = 0x00;
    pkt[3] = static_cast<uint8_t>(layout);
    pkt[4] = 0x00;
    pkt[5] = theme;
    if (!sendHidPacket(pkt, errorOut)) return false;

    return setMode(DisplayModeType::HardwareMonitor, 0, errorOut);
}

bool DeviceController::updateTelemetrySlot(uint8_t slot, const QString& label, const QString& value, QString* errorOut)
{
    uint8_t pkt[PACKET_LEN];
    initPacket(pkt);
    pkt[1] = 0x53;
    pkt[2] = slot;

    QByteArray lBytes = label.toUtf8();
    int lLen = std::min<int>(lBytes.size(), 17);
    std::memcpy(&pkt[3], lBytes.constData(), static_cast<size_t>(lLen));

    QByteArray vBytes = value.toUtf8();
    int vLen = std::min<int>(vBytes.size(), 43);
    std::memcpy(&pkt[21], vBytes.constData(), static_cast<size_t>(vLen));

    return sendHidPacket(pkt, errorOut);
}

bool DeviceController::deleteCustomSlot(uint8_t slot, QString* errorOut)
{
    drainHid();

    uint8_t p1[PACKET_LEN];
    initPacket(p1);
    p1[1] = 0x72;
    p1[2] = 0x01;
    p1[3] = 0x01;
    p1[4] = slot;
    if (!sendHidPacket(p1, errorOut)) return false;
    QThread::msleep(50);

    uint8_t p2[PACKET_LEN];
    initPacket(p2);
    p2[1] = 0x73;
    p2[2] = 0x03;
    p2[3] = 0x00;
    if (!sendHidPacket(p2, errorOut)) return false;

    const uint8_t ackErase[] = { 0xEE, 0x13 };
    waitForReport(4000, ackErase, sizeof(ackErase), 0x03);

    uint8_t exitPkt[PACKET_LEN];
    initPacket(exitPkt);
    exitPkt[1] = 0x72;
    exitPkt[2] = 0x01;
    exitPkt[3] = 0x00;
    if (!sendHidPacket(exitPkt, errorOut)) return false;
    QThread::msleep(50);

    return setMode(DisplayModeType::DefaultWallpaper, 0, errorOut);
}

bool DeviceController::uploadAndDisplayJpeg(const QByteArray& jpegData, uint8_t targetSlot, QString* errorOut)
{
    if (!isOpen() || jpegData.isEmpty())
    {
        if (errorOut) *errorOut = jpegData.isEmpty() ? QStringLiteral("JPEG payload is empty.") : QStringLiteral("Device is not open.");
        return false;
    }

    auto exitFlashMode = [this]() {
        uint8_t exitPkt[PACKET_LEN];
        initPacket(exitPkt);
        exitPkt[1] = 0x72; exitPkt[2] = 0x01; exitPkt[3] = 0x00;
        QString ignored;
        sendHidPacket(exitPkt, &ignored);
        QThread::msleep(50);
    };

    drainHid();

    // Step 1: Prep (0x71 0x01 0x01)
    uint8_t p1[PACKET_LEN];
    initPacket(p1);
    p1[1] = 0x71; p1[2] = 0x01; p1[3] = 0x01;
    if (!sendHidPacket(p1, errorOut)) return false;
    const uint8_t ack12[] = { 0xEE, 0x12 };
    waitForReport(1000, ack12, sizeof(ack12));

    // Step 2: Sync (0xF1)
    uint8_t p2[PACKET_LEN];
    initPacket(p2);
    p2[1] = 0xF1;
    if (!sendHidPacket(p2, errorOut)) return false;
    QThread::msleep(50);
    drainHid();

    // Step 3: Enable flash write for slot (0x72 0x01 0x01 [slot])
    uint8_t p3[PACKET_LEN];
    initPacket(p3);
    p3[1] = 0x72; p3[2] = 0x01; p3[3] = 0x01; p3[4] = targetSlot;
    if (!sendHidPacket(p3, errorOut)) return false;
    QThread::msleep(50);
    drainHid();

    // Step 4: Start transfer (0x73 0x01)
    uint8_t p4[PACKET_LEN];
    initPacket(p4);
    p4[1] = 0x73; p4[2] = 0x01;
    if (!sendHidPacket(p4, errorOut)) return false;
    const uint8_t ack13[] = { 0xEE, 0x13 };
    waitForReport(1000, ack13, sizeof(ack13), 0x01);

    // Step 5: Payload size header (0x7F 0x02 [size LE32])
    uint32_t totalLen = static_cast<uint32_t>(jpegData.size());
    uint8_t p5[PACKET_LEN];
    initPacket(p5);
    p5[1] = 0x7F; p5[2] = 0x02;
    p5[3] = static_cast<uint8_t>(totalLen & 0xFF);
    p5[4] = static_cast<uint8_t>((totalLen >> 8) & 0xFF);
    p5[5] = static_cast<uint8_t>((totalLen >> 16) & 0xFF);
    p5[6] = static_cast<uint8_t>((totalLen >> 24) & 0xFF);
    if (!sendHidPacket(p5, errorOut)) return false;
    QThread::msleep(50);
    drainHid();

    // Pad payload to 4096-byte blocks
    size_t paddedLen = ((static_cast<size_t>(jpegData.size()) + BULK_CHUNK_SIZE - 1) / BULK_CHUNK_SIZE) * BULK_CHUNK_SIZE;
    QByteArray padded(static_cast<int>(paddedLen), '\0');
    std::memcpy(padded.data(), jpegData.constData(), static_cast<size_t>(jpegData.size()));

    // Stream over Bulk EP 0x02 with lockstep 0xEE 0x14 ACKs
    const uint8_t ack14[] = { 0xEE, 0x14 };
    for (size_t offset = 0; offset < paddedLen; offset += BULK_CHUNK_SIZE)
    {
        int transferred = 0;
        int rc = libusb_bulk_transfer(
            impl_->usbDev,
            BULK_EP_OUT,
            reinterpret_cast<unsigned char*>(padded.data() + offset),
            static_cast<int>(BULK_CHUNK_SIZE),
            &transferred,
            5000
        );
        if (rc != 0 || transferred != static_cast<int>(BULK_CHUNK_SIZE))
        {
            if (errorOut) *errorOut = QStringLiteral("Bulk transfer failed at offset %1: %2")
                .arg(offset).arg(libusb_error_name(rc));
            exitFlashMode();
            return false;
        }
        if (!waitForReport(2000, ack14, sizeof(ack14)))
        {
            if (errorOut) *errorOut = QStringLiteral("Timed out waiting for chunk ACK (0xEE 0x14).");
            exitFlashMode();
            return false;
        }
    }

    QThread::msleep(50);

    // Step 6: Finalize (0x73 0xFF)
    uint8_t p6[PACKET_LEN];
    initPacket(p6);
    p6[1] = 0x73; p6[2] = 0xFF;
    if (!sendHidPacket(p6, errorOut)) { exitFlashMode(); return false; }
    if (!waitForReport(5000, ack13, sizeof(ack13), 0xFF))
    {
        if (errorOut) *errorOut = QStringLiteral("Timed out waiting for flash finalize ACK (0xEE 0x13 .. 0xFF).");
        exitFlashMode();
        return false;
    }

    // Step 7: Safe exit (0x72 0x01 0x00)
    exitFlashMode();

    return setMode(DisplayModeType::CustomSlot, targetSlot, errorOut);
}

nlohmann::json ProfileState::toJson(bool includeFlashKey) const
{
    nlohmann::json j = {
        { "vid", static_cast<int>(vid) },
        { "pid", static_cast<int>(pid) },
        { "width", width },
        { "height", height },
        { "imagePath", imagePath.toStdString() },
        { "fitMode", fitMode },
        { "quality", quality },
        { "slot", slot },
        { "mode", mode },
        { "modeIndex", modeIndex },
        { "brightness", brightness },
        { "standbyWallpaper", standbyWallpaper }
    };
    if (includeFlashKey)
    {
        j["lastFlashedKey"] = lastFlashedKey.toStdString();
    }
    return j;
}

ProfileState ProfileState::fromJson(const nlohmann::json& j)
{
    ProfileState s;
    if (!j.is_object()) return s;

    if (j.contains("vid") && j["vid"].is_number_integer()) s.vid = static_cast<uint16_t>(j["vid"].get<int>());
    if (j.contains("pid") && j["pid"].is_number_integer()) s.pid = static_cast<uint16_t>(j["pid"].get<int>());
    if (j.contains("width") && j["width"].is_number_integer()) s.width = std::clamp(j["width"].get<int>(), 64, 3840);
    if (j.contains("height") && j["height"].is_number_integer()) s.height = std::clamp(j["height"].get<int>(), 64, 3840);
    if (j.contains("imagePath") && j["imagePath"].is_string()) s.imagePath = QString::fromStdString(j["imagePath"].get<std::string>());
    if (j.contains("fitMode") && j["fitMode"].is_number_integer()) s.fitMode = std::clamp(j["fitMode"].get<int>(), 0, 2);
    if (j.contains("quality") && j["quality"].is_number_integer()) s.quality = std::clamp(j["quality"].get<int>(), 10, 100);
    if (j.contains("slot") && j["slot"].is_number_integer()) s.slot = std::clamp(j["slot"].get<int>(), 0, 255);
    if (j.contains("mode") && j["mode"].is_number_integer()) s.mode = std::clamp(j["mode"].get<int>(), 0, 4);
    if (j.contains("modeIndex") && j["modeIndex"].is_number_integer()) s.modeIndex = std::clamp(j["modeIndex"].get<int>(), 0, 255);
    if (j.contains("brightness") && j["brightness"].is_number_integer()) s.brightness = std::clamp(j["brightness"].get<int>(), 0, 100);
    if (j.contains("standbyWallpaper") && j["standbyWallpaper"].is_boolean()) s.standbyWallpaper = j["standbyWallpaper"].get<bool>();
    if (j.contains("lastFlashedKey") && j["lastFlashedKey"].is_string()) s.lastFlashedKey = QString::fromStdString(j["lastFlashedKey"].get<std::string>());
    return s;
}

QString computeImageFingerprint(const QString& path, int w, int h, int fitMode, int quality, int slot)
{
    if (path.isEmpty()) return QString();
    QFileInfo fi(path);
    if (!fi.exists()) return QString();
    return QStringLiteral("%1|%2|%3|%4x%5|%6|%7|%8")
        .arg(fi.absoluteFilePath())
        .arg(fi.size())
        .arg(fi.lastModified().toMSecsSinceEpoch())
        .arg(w)
        .arg(h)
        .arg(fitMode)
        .arg(quality)
        .arg(slot);
}

} // namespace AsusLcd
