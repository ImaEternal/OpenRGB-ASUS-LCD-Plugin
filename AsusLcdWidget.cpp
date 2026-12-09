#include "AsusLcdWidget.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMetaObject>
#include <QPixmap>
#include <QProcess>
#include <QStandardPaths>
#include <QVBoxLayout>

#include <algorithm>

namespace
{

QByteArray imageToBgraFrame(const QImage& frame, int targetW, int targetH, AsusLcd::FitMode fit)
{
    QImage scaled = AsusLcd::processImage(frame, targetW, targetH, fit);
    QImage argb = scaled.convertToFormat(QImage::Format_ARGB32);
    return QByteArray(reinterpret_cast<const char*>(argb.constBits()), static_cast<int>(argb.sizeInBytes()));
}

QString ffmpegFilterForFit(int targetW, int targetH, AsusLcd::FitMode fit)
{
    if (fit == AsusLcd::FitMode::Stretch)
    {
        return QStringLiteral("fps=15,setsar=1,scale=%1:%2:flags=lanczos,format=bgra").arg(targetW).arg(targetH);
    }
    if (fit == AsusLcd::FitMode::Fit)
    {
        return QStringLiteral("fps=15,setsar=1,scale=%1:%2:force_original_aspect_ratio=decrease:flags=lanczos,format=bgra,pad=%1:%2:(ow-iw)/2:(oh-ih)/2:black")
            .arg(targetW).arg(targetH);
    }
    return QStringLiteral("fps=15,setsar=1,scale=%1:%2:force_original_aspect_ratio=increase:flags=lanczos,crop=%1:%2,format=bgra")
        .arg(targetW).arg(targetH);
}

void sleepInterruptible(int totalMs, const std::atomic<bool>& stopFlag)
{
    int elapsed = 0;
    while (elapsed < totalMs && !stopFlag.load())
    {
        int step = std::min(20, totalMs - elapsed);
        QThread::msleep(static_cast<unsigned long>(step));
        elapsed += step;
    }
}

} // namespace

AsusLcdWidget::AsusLcdWidget(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QHBoxLayout(this);

    auto* leftCol = new QVBoxLayout();

    // 1. Device & Resolution
    auto* devGroup = new QGroupBox(tr("Motherboard LCD Device"), this);
    auto* devLayout = new QFormLayout(devGroup);

    auto* devRow = new QHBoxLayout();
    deviceCombo_ = new QComboBox(this);
    auto* refreshBtn = new QPushButton(tr("Scan"), this);
    devRow->addWidget(deviceCombo_, 1);
    devRow->addWidget(refreshBtn);
    devLayout->addRow(tr("Detected:"), devRow);

    auto* customRow = new QHBoxLayout();
    customVidEdit_ = new QLineEdit(QStringLiteral("0B05"), this);
    customVidEdit_->setMaxLength(4);
    customVidEdit_->setMaximumWidth(64);
    customPidEdit_ = new QLineEdit(QStringLiteral("1D93"), this);
    customPidEdit_->setMaxLength(4);
    customPidEdit_->setMaximumWidth(64);
    customRow->addWidget(new QLabel(tr("VID:"), this));
    customRow->addWidget(customVidEdit_);
    customRow->addWidget(new QLabel(tr("PID:"), this));
    customRow->addWidget(customPidEdit_);
    customRow->addStretch();
    devLayout->addRow(tr("Manual Hex:"), customRow);

    auto* resRow = new QHBoxLayout();
    widthSpin_ = new QSpinBox(this);
    widthSpin_->setRange(64, 3840);
    widthSpin_->setValue(720);
    heightSpin_ = new QSpinBox(this);
    heightSpin_->setRange(64, 3840);
    heightSpin_->setValue(1280);
    resRow->addWidget(widthSpin_);
    resRow->addWidget(new QLabel(QStringLiteral("x"), this));
    resRow->addWidget(heightSpin_);
    resRow->addStretch();
    devLayout->addRow(tr("Panel Res:"), resRow);

    leftCol->addWidget(devGroup);

    // 2. Media Upload / Streaming
    auto* imgGroup = new QGroupBox(tr("Image / GIF / Video"), this);
    auto* imgLayout = new QFormLayout(imgGroup);

    auto* fileRow = new QHBoxLayout();
    mediaPathEdit_ = new QLineEdit(this);
    mediaPathEdit_->setPlaceholderText(tr("PNG, JPG, BMP, WEBP, GIF, or MP4..."));
    auto* browseBtn = new QPushButton(tr("Browse"), this);
    fileRow->addWidget(mediaPathEdit_, 1);
    fileRow->addWidget(browseBtn);
    imgLayout->addRow(tr("Media:"), fileRow);

    fitModeCombo_ = new QComboBox(this);
    fitModeCombo_->addItem(tr("Cover (Auto-Crop)"), static_cast<int>(AsusLcd::FitMode::Cover));
    fitModeCombo_->addItem(tr("Fit (Letterbox)"), static_cast<int>(AsusLcd::FitMode::Fit));
    fitModeCombo_->addItem(tr("Stretch"), static_cast<int>(AsusLcd::FitMode::Stretch));
    imgLayout->addRow(tr("Scaling:"), fitModeCombo_);

    qualitySpin_ = new QSpinBox(this);
    qualitySpin_->setRange(10, 100);
    qualitySpin_->setValue(90);
    imgLayout->addRow(tr("JPEG Quality:"), qualitySpin_);

    slotSpin_ = new QSpinBox(this);
    slotSpin_->setRange(0, 255);
    slotSpin_->setValue(0);
    imgLayout->addRow(tr("Flash Slot:"), slotSpin_);

    auto* imgBtnRow = new QHBoxLayout();
    uploadBtn_ = new QPushButton(tr("Upload && Display"), this);
    stopBtn_ = new QPushButton(tr("Stop Stream"), this);
    stopBtn_->setEnabled(false);
    deleteBtn_ = new QPushButton(tr("Erase Slot"), this);
    resetBtn_ = new QPushButton(tr("Reset Default"), this);
    imgBtnRow->addWidget(uploadBtn_);
    imgBtnRow->addWidget(stopBtn_);
    imgBtnRow->addWidget(deleteBtn_);
    imgBtnRow->addWidget(resetBtn_);
    imgLayout->addRow(QString(), imgBtnRow);

    leftCol->addWidget(imgGroup);

    // 3. Display Mode & Brightness
    auto* modeGroup = new QGroupBox(tr("Display Mode && Brightness"), this);
    auto* modeLayout = new QFormLayout(modeGroup);

    modeCombo_ = new QComboBox(this);
    modeCombo_->addItem(tr("Custom Slot"), static_cast<int>(AsusLcd::DisplayModeType::CustomSlot));
    modeCombo_->addItem(tr("Default Wallpaper"), static_cast<int>(AsusLcd::DisplayModeType::DefaultWallpaper));
    modeCombo_->addItem(tr("Built-in Animation"), static_cast<int>(AsusLcd::DisplayModeType::Animation));
    modeCombo_->addItem(tr("Hardware Monitor"), static_cast<int>(AsusLcd::DisplayModeType::HardwareMonitor));
    modeCombo_->addItem(tr("Screen Off"), static_cast<int>(AsusLcd::DisplayModeType::Off));

    modeIndexSpin_ = new QSpinBox(this);
    modeIndexSpin_->setRange(0, 255);
    modeIndexSpin_->setValue(0);

    auto* modeRow = new QHBoxLayout();
    applyModeBtn_ = new QPushButton(tr("Apply Mode"), this);
    modeRow->addWidget(modeCombo_, 1);
    modeRow->addWidget(modeIndexSpin_);
    modeRow->addWidget(applyModeBtn_);
    modeLayout->addRow(tr("Mode / Index:"), modeRow);

    auto* brightRow = new QHBoxLayout();
    brightnessSlider_ = new QSlider(Qt::Horizontal, this);
    brightnessSlider_->setRange(0, 100);
    brightnessSlider_->setValue(80);
    brightnessVal_ = new QLabel(QStringLiteral("80%"), this);
    brightnessVal_->setMinimumWidth(36);
    applyBrightBtn_ = new QPushButton(tr("Set"), this);
    brightRow->addWidget(brightnessSlider_, 1);
    brightRow->addWidget(brightnessVal_);
    brightRow->addWidget(applyBrightBtn_);
    modeLayout->addRow(tr("Brightness:"), brightRow);

    standbyCheck_ = new QCheckBox(tr("Keep default wallpaper on standby"), this);
    modeLayout->addRow(QString(), standbyCheck_);

    leftCol->addWidget(modeGroup);

    // 4. Status log
    logBox_ = new QTextEdit(this);
    logBox_->setReadOnly(true);
    logBox_->setMaximumHeight(130);
    leftCol->addWidget(logBox_, 1);

    root->addLayout(leftCol, 3);

    // Right column: dynamic preview
    previewGroup_ = new QGroupBox(tr("Preview (720x1280)"), this);
    auto* previewLayout = new QVBoxLayout(previewGroup_);
    previewLabel_ = new QLabel(tr("No media selected"), this);
    previewLabel_->setAlignment(Qt::AlignCenter);
    previewLabel_->setFixedSize(225, 400);
    previewLabel_->setStyleSheet(QStringLiteral("background-color: #111; border: 1px solid #444; color: #888;"));
    previewLayout->addWidget(previewLabel_, 0, Qt::AlignCenter);
    previewLayout->addStretch();

    root->addWidget(previewGroup_, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &AsusLcdWidget::refreshDevices);
    connect(deviceCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AsusLcdWidget::onDeviceOrIdChanged);
    connect(customVidEdit_, &QLineEdit::editingFinished, this, &AsusLcdWidget::onDeviceOrIdChanged);
    connect(customPidEdit_, &QLineEdit::editingFinished, this, &AsusLcdWidget::onDeviceOrIdChanged);
    connect(widthSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &AsusLcdWidget::onResolutionChanged);
    connect(heightSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &AsusLcdWidget::onResolutionChanged);
    connect(browseBtn, &QPushButton::clicked, this, &AsusLcdWidget::browseMedia);
    connect(uploadBtn_, &QPushButton::clicked, this, &AsusLcdWidget::uploadOrStream);
    connect(stopBtn_, &QPushButton::clicked, this, &AsusLcdWidget::stopStreaming);
    connect(deleteBtn_, &QPushButton::clicked, this, &AsusLcdWidget::deleteSlot);
    connect(resetBtn_, &QPushButton::clicked, this, &AsusLcdWidget::resetToDefault);
    connect(applyModeBtn_, &QPushButton::clicked, this, &AsusLcdWidget::applyMode);
    connect(applyBrightBtn_, &QPushButton::clicked, this, &AsusLcdWidget::applyBrightness);
    connect(fitModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AsusLcdWidget::updatePreview);
    connect(brightnessSlider_, &QSlider::valueChanged, this, [this](int val) {
        brightnessVal_->setText(QString::number(val) + QLatin1Char('%'));
    });

    refreshDevices();
}

AsusLcdWidget::~AsusLcdWidget()
{
    stopStreaming();
    if (previewMovie_)
    {
        previewMovie_->stop();
    }
}

void AsusLcdWidget::appendLog(const QString& msg)
{
    QMetaObject::invokeMethod(this, [this, msg]() {
        logBox_->append(msg);
    }, Qt::QueuedConnection);
}

void AsusLcdWidget::setStreamUiActive(bool streaming)
{
    QMetaObject::invokeMethod(this, [this, streaming]() {
        uploadBtn_->setEnabled(!streaming);
        stopBtn_->setEnabled(streaming);
        deleteBtn_->setEnabled(!streaming);
        resetBtn_->setEnabled(!streaming);
        applyModeBtn_->setEnabled(!streaming);
        applyBrightBtn_->setEnabled(!streaming);
    }, Qt::QueuedConnection);
}

void AsusLcdWidget::refreshDevices()
{
    deviceCombo_->clear();
    const auto detected = AsusLcd::enumerateDevices();
    for (const auto& dev : detected)
    {
        QString label = QStringLiteral("%1 (%2:%3)")
            .arg(dev.name)
            .arg(dev.vid, 4, 16, QLatin1Char('0'))
            .arg(dev.pid, 4, 16, QLatin1Char('0'));
        deviceCombo_->addItem(label, QVariant::fromValue(static_cast<quint32>((dev.vid << 16) | dev.pid)));
    }
    deviceCombo_->addItem(tr("Manual VID/PID (Hex)"), 0);

    if (detected.empty())
    {
        appendLog(tr("Scan complete: no known ASUS LCD found. Enter manual VID/PID if needed."));
    }
    else
    {
        appendLog(tr("Scan complete: found %1 device(s).").arg(detected.size()));
    }
    onDeviceOrIdChanged();
}

bool AsusLcdWidget::selectedVidPid(uint16_t& vid, uint16_t& pid)
{
    quint32 packed = deviceCombo_->currentData().toUInt();
    if (packed != 0)
    {
        vid = static_cast<uint16_t>((packed >> 16) & 0xFFFF);
        pid = static_cast<uint16_t>(packed & 0xFFFF);
        return true;
    }

    bool okV = false, okP = false;
    vid = customVidEdit_->text().trimmed().toUShort(&okV, 16);
    pid = customPidEdit_->text().trimmed().toUShort(&okP, 16);
    if (!okV || !okP)
    {
        appendLog(tr("Error: invalid manual VID/PID hex."));
        return false;
    }
    return true;
}

void AsusLcdWidget::onDeviceOrIdChanged()
{
    uint16_t vid = 0, pid = 0;
    quint32 packed = deviceCombo_->currentData().toUInt();
    if (packed != 0)
    {
        vid = static_cast<uint16_t>((packed >> 16) & 0xFFFF);
        pid = static_cast<uint16_t>(packed & 0xFFFF);
    }
    else
    {
        bool okV = false, okP = false;
        vid = customVidEdit_->text().trimmed().toUShort(&okV, 16);
        pid = customPidEdit_->text().trimmed().toUShort(&okP, 16);
        if (!okV || !okP) return;
    }

    if (const auto* board = AsusLcd::findBoard(vid, pid))
    {
        widthSpin_->blockSignals(true);
        heightSpin_->blockSignals(true);
        widthSpin_->setValue(board->width);
        heightSpin_->setValue(board->height);
        widthSpin_->blockSignals(false);
        heightSpin_->blockSignals(false);
        onResolutionChanged();
    }
}

void AsusLcdWidget::onResolutionChanged()
{
    int w = widthSpin_->value();
    int h = heightSpin_->value();
    previewGroup_->setTitle(tr("Preview (%1x%2)").arg(w).arg(h));

    double scale = std::min(260.0 / w, 400.0 / h);
    int pw = std::max(32, static_cast<int>(w * scale));
    int ph = std::max(32, static_cast<int>(h * scale));
    previewLabel_->setFixedSize(pw, ph);
    updatePreview();
}

bool AsusLcdWidget::openSelectedDevice(AsusLcd::DeviceController& dev)
{
    uint16_t vid = 0, pid = 0;
    if (!selectedVidPid(vid, pid)) return false;

    QString err;
    if (!dev.open(vid, pid, &err))
    {
        appendLog(tr("Open failed: %1").arg(err));
        return false;
    }
    return true;
}

void AsusLcdWidget::browseMedia()
{
    QString path = QFileDialog::getOpenFileName(
        this,
        tr("Select LCD Media"),
        QString(),
        tr("Media (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.mp4 *.webm *.mov *.mkv)")
    );
    if (path.isEmpty()) return;

    QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("gif"))
    {
        auto* movie = new QMovie(path, QByteArray(), this);
        if (!movie->isValid())
        {
            delete movie;
            appendLog(tr("Failed to load GIF: %1").arg(path));
            return;
        }
        if (previewMovie_)
        {
            previewMovie_->stop();
            delete previewMovie_;
        }
        loadedImage_ = QImage();
        previewMovie_ = movie;
        mediaKind_ = MediaKind::AnimatedGif;
        mediaPathEdit_->setText(path);
        uploadBtn_->setText(tr("Stream GIF"));
        previewMovie_->setScaledSize(previewLabel_->size());
        previewLabel_->setMovie(previewMovie_);
        previewMovie_->start();
        return;
    }

    if (ext == QLatin1String("mp4") || ext == QLatin1String("webm") ||
        ext == QLatin1String("mov") || ext == QLatin1String("mkv"))
    {
        if (previewMovie_)
        {
            previewMovie_->stop();
            delete previewMovie_;
            previewMovie_ = nullptr;
        }
        loadedImage_ = QImage();
        mediaKind_ = MediaKind::VideoFile;
        mediaPathEdit_->setText(path);
        uploadBtn_->setText(tr("Stream Video"));

        QString ffmpegExe = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (!ffmpegExe.isEmpty())
        {
            QProcess thumbProc;
            thumbProc.start(ffmpegExe, {
                QStringLiteral("-loglevel"), QStringLiteral("error"),
                QStringLiteral("-i"), path,
                QStringLiteral("-vframes"), QStringLiteral("1"),
                QStringLiteral("-f"), QStringLiteral("image2pipe"),
                QStringLiteral("-vcodec"), QStringLiteral("png"),
                QStringLiteral("-")
            });
            if (thumbProc.waitForFinished(4000) && thumbProc.exitCode() == 0)
            {
                QImage thumb;
                if (thumb.loadFromData(thumbProc.readAllStandardOutput(), "PNG"))
                {
                    loadedImage_ = thumb;
                    auto fit = static_cast<AsusLcd::FitMode>(fitModeCombo_->currentData().toInt());
                    QImage processed = AsusLcd::processImage(loadedImage_, widthSpin_->value(), heightSpin_->value(), fit);
                    previewLabel_->setPixmap(QPixmap::fromImage(processed).scaled(
                        previewLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    return;
                }
            }
        }

        previewLabel_->setPixmap(QPixmap());
        previewLabel_->setText(tr("Video ready:\n%1").arg(QFileInfo(path).fileName()));
        return;
    }

    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull())
    {
        appendLog(tr("Failed to load image: %1 (%2)").arg(path, reader.errorString()));
        return;
    }

    if (previewMovie_)
    {
        previewMovie_->stop();
        delete previewMovie_;
        previewMovie_ = nullptr;
    }
    mediaKind_ = MediaKind::StaticImage;
    mediaPathEdit_->setText(path);
    uploadBtn_->setText(tr("Upload && Display"));
    loadedImage_ = img;
    updatePreview();
}

void AsusLcdWidget::updatePreview()
{
    if (mediaKind_ == MediaKind::AnimatedGif && previewMovie_)
    {
        previewMovie_->setScaledSize(previewLabel_->size());
        return;
    }
    if ((mediaKind_ != MediaKind::StaticImage && mediaKind_ != MediaKind::VideoFile) || loadedImage_.isNull()) return;

    auto fit = static_cast<AsusLcd::FitMode>(fitModeCombo_->currentData().toInt());
    QImage processed = AsusLcd::processImage(loadedImage_, widthSpin_->value(), heightSpin_->value(), fit);
    QPixmap pix = QPixmap::fromImage(processed).scaled(
        previewLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation
    );
    previewLabel_->setPixmap(pix);
}

void AsusLcdWidget::stopStreaming()
{
    stopStream_.store(true);
    if (streamThread_)
    {
        streamThread_->wait();
        delete streamThread_;
        streamThread_ = nullptr;
    }
    setStreamUiActive(false);
}

void AsusLcdWidget::uploadOrStream()
{
    if (mediaKind_ == MediaKind::None)
    {
        appendLog(tr("Select an image, GIF, or video first."));
        return;
    }

    stopStreaming();

    uint16_t vid = 0, pid = 0;
    if (!selectedVidPid(vid, pid)) return;

    int w = widthSpin_->value();
    int h = heightSpin_->value();
    auto fit = static_cast<AsusLcd::FitMode>(fitModeCombo_->currentData().toInt());

    if (mediaKind_ == MediaKind::AnimatedGif)
    {
        startGifStream(vid, pid, w, h, fit);
        return;
    }
    if (mediaKind_ == MediaKind::VideoFile)
    {
        startVideoStream(vid, pid, w, h, fit);
        return;
    }

    if (loadedImage_.isNull()) return;

    AsusLcd::DeviceController dev;
    QString err;
    if (!dev.open(vid, pid, &err))
    {
        appendLog(tr("Open failed: %1").arg(err));
        return;
    }

    QImage processed = AsusLcd::processImage(loadedImage_, w, h, fit);
    QByteArray jpeg = AsusLcd::encodeToJpeg(processed, qualitySpin_->value(), &err);
    if (jpeg.isEmpty())
    {
        appendLog(tr("JPEG encode failed: %1").arg(err));
        return;
    }

    uint8_t slot = static_cast<uint8_t>(slotSpin_->value());
    appendLog(tr("Uploading %1 bytes (%2x%3) to slot %4...").arg(jpeg.size()).arg(w).arg(h).arg(slot));
    if (!dev.uploadAndDisplayJpeg(jpeg, slot, &err))
    {
        appendLog(tr("Upload failed: %1").arg(err));
        return;
    }
    appendLog(tr("Upload complete! Active slot: %1").arg(slot));
}

void AsusLcdWidget::startGifStream(uint16_t vid, uint16_t pid, int targetW, int targetH, AsusLcd::FitMode fit)
{
    QString path = mediaPathEdit_->text();
    stopStream_.store(false);
    setStreamUiActive(true);
    appendLog(tr("Starting GIF stream (%1x%2)...").arg(targetW).arg(targetH));

    streamThread_ = QThread::create([this, path, vid, pid, targetW, targetH, fit]() {
        AsusLcd::DeviceController dev;
        QString err;
        if (!dev.open(vid, pid, &err) || !dev.enterFrameStream(&err))
        {
            appendLog(tr("GIF stream init failed: %1").arg(err));
            setStreamUiActive(false);
            return;
        }

        while (!stopStream_.load())
        {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            int decoded = 0;

            while (!stopStream_.load() && reader.canRead())
            {
                QImage img = reader.read();
                if (img.isNull()) break;
                ++decoded;

                QByteArray bgra = imageToBgraFrame(img, targetW, targetH, fit);
                if (!dev.sendStreamFrame(bgra, &err))
                {
                    appendLog(tr("GIF stream stopped: %1").arg(err));
                    stopStream_.store(true);
                    break;
                }

                int delay = std::clamp(reader.nextImageDelay(), 33, 5000);
                sleepInterruptible(delay, stopStream_);
            }

            if (decoded == 0)
            {
                appendLog(tr("Failed to decode GIF frames: %1").arg(reader.errorString()));
                break;
            }
        }

        setStreamUiActive(false);
    });
    streamThread_->start();
}

void AsusLcdWidget::startVideoStream(uint16_t vid, uint16_t pid, int targetW, int targetH, AsusLcd::FitMode fit)
{
    QString ffmpegExe = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpegExe.isEmpty())
    {
        appendLog(tr("ffmpeg not found on PATH. Install FFmpeg (e.g. winget install Gyan.FFmpeg) for MP4/video streaming."));
        return;
    }

    QString path = mediaPathEdit_->text();
    stopStream_.store(false);
    setStreamUiActive(true);
    appendLog(tr("Starting video stream via FFmpeg (%1x%2 @ 15fps)...").arg(targetW).arg(targetH));

    streamThread_ = QThread::create([this, ffmpegExe, path, vid, pid, targetW, targetH, fit]() {
        AsusLcd::DeviceController dev;
        QString err;
        if (!dev.open(vid, pid, &err) || !dev.enterFrameStream(&err))
        {
            appendLog(tr("Video stream init failed: %1").arg(err));
            setStreamUiActive(false);
            return;
        }

        const qint64 frameBytes = static_cast<qint64>(targetW) * targetH * 4;
        const QString vf = ffmpegFilterForFit(targetW, targetH, fit);

        while (!stopStream_.load())
        {
            QProcess proc;
            proc.setReadChannel(QProcess::StandardOutput);
            proc.start(ffmpegExe, {
                QStringLiteral("-re"),
                QStringLiteral("-loglevel"), QStringLiteral("error"),
                QStringLiteral("-i"), path,
                QStringLiteral("-vf"), vf,
                QStringLiteral("-pix_fmt"), QStringLiteral("bgra"),
                QStringLiteral("-f"), QStringLiteral("rawvideo"),
                QStringLiteral("-")
            });

            if (!proc.waitForStarted(3000))
            {
                appendLog(tr("Failed to start ffmpeg."));
                break;
            }

            QByteArray buffer;
            int framesSent = 0;
            while (!stopStream_.load() && (proc.state() == QProcess::Running || proc.bytesAvailable() > 0))
            {
                if (buffer.size() < frameBytes && proc.state() == QProcess::Running)
                {
                    proc.waitForReadyRead(100);
                }
                buffer.append(proc.readAllStandardOutput());
                while (buffer.size() >= frameBytes && !stopStream_.load())
                {
                    QByteArray frame = buffer.left(static_cast<int>(frameBytes));
                    buffer.remove(0, static_cast<int>(frameBytes));
                    if (!dev.sendStreamFrame(frame, &err))
                    {
                        appendLog(tr("Video stream error: %1").arg(err));
                        stopStream_.store(true);
                        break;
                    }
                    ++framesSent;
                }
            }

            if (stopStream_.load())
            {
                proc.kill();
                proc.waitForFinished(1000);
                break;
            }

            proc.waitForFinished(1000);
            if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0 || framesSent == 0)
            {
                QString stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
                appendLog(tr("FFmpeg failed (code %1): %2")
                    .arg(proc.exitCode())
                    .arg(stderrText.isEmpty() ? tr("no video frames decoded") : stderrText));
                break;
            }
        }

        setStreamUiActive(false);
    });
    streamThread_->start();
}

void AsusLcdWidget::deleteSlot()
{
    AsusLcd::DeviceController dev;
    if (!openSelectedDevice(dev)) return;

    uint8_t slot = static_cast<uint8_t>(slotSpin_->value());
    QString err;
    if (!dev.deleteCustomSlot(slot, &err))
    {
        appendLog(tr("Erase failed: %1").arg(err));
        return;
    }
    appendLog(tr("Erased slot %1.").arg(slot));
}

void AsusLcdWidget::resetToDefault()
{
    AsusLcd::DeviceController dev;
    if (!openSelectedDevice(dev)) return;

    QString err;
    if (!dev.setMode(AsusLcd::DisplayModeType::DefaultWallpaper, 0, &err) ||
        !dev.setBrightness(80, false, &err))
    {
        appendLog(tr("Reset failed: %1").arg(err));
        return;
    }
    appendLog(tr("Reset to factory Default Wallpaper (preset 0, 80% brightness)."));
}

void AsusLcdWidget::applyMode()
{
    AsusLcd::DeviceController dev;
    if (!openSelectedDevice(dev)) return;

    auto mode = static_cast<AsusLcd::DisplayModeType>(modeCombo_->currentData().toInt());
    uint8_t idx = static_cast<uint8_t>(modeIndexSpin_->value());

    QString err;
    if (!dev.setMode(mode, idx, &err))
    {
        appendLog(tr("Set mode failed: %1").arg(err));
        return;
    }
    appendLog(tr("Applied mode %1 (index %2).").arg(modeCombo_->currentText()).arg(idx));
}

void AsusLcdWidget::applyBrightness()
{
    AsusLcd::DeviceController dev;
    if (!openSelectedDevice(dev)) return;

    QString err;
    if (!dev.setBrightness(static_cast<uint8_t>(brightnessSlider_->value()), standbyCheck_->isChecked(), &err))
    {
        appendLog(tr("Brightness failed: %1").arg(err));
        return;
    }
    appendLog(tr("Brightness set to %1%.").arg(brightnessSlider_->value()));
}
