#include "AsusLcdWidget.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QPixmap>
#include <QVBoxLayout>

#include <algorithm>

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

    // 2. Image Upload
    auto* imgGroup = new QGroupBox(tr("Custom Image Upload"), this);
    auto* imgLayout = new QFormLayout(imgGroup);

    auto* fileRow = new QHBoxLayout();
    imagePathEdit_ = new QLineEdit(this);
    imagePathEdit_->setPlaceholderText(tr("Select PNG, JPG, BMP, or WEBP..."));
    auto* browseBtn = new QPushButton(tr("Browse"), this);
    fileRow->addWidget(imagePathEdit_, 1);
    fileRow->addWidget(browseBtn);
    imgLayout->addRow(tr("Image:"), fileRow);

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
    auto* uploadBtn = new QPushButton(tr("Upload && Display"), this);
    auto* deleteBtn = new QPushButton(tr("Erase Slot"), this);
    auto* resetBtn = new QPushButton(tr("Reset Default"), this);
    imgBtnRow->addWidget(uploadBtn);
    imgBtnRow->addWidget(deleteBtn);
    imgBtnRow->addWidget(resetBtn);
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
    auto* applyModeBtn = new QPushButton(tr("Apply Mode"), this);
    modeRow->addWidget(modeCombo_, 1);
    modeRow->addWidget(modeIndexSpin_);
    modeRow->addWidget(applyModeBtn);
    modeLayout->addRow(tr("Mode / Index:"), modeRow);

    auto* brightRow = new QHBoxLayout();
    brightnessSlider_ = new QSlider(Qt::Horizontal, this);
    brightnessSlider_->setRange(0, 100);
    brightnessSlider_->setValue(80);
    brightnessVal_ = new QLabel(QStringLiteral("80%"), this);
    brightnessVal_->setMinimumWidth(36);
    auto* applyBrightBtn = new QPushButton(tr("Set"), this);
    brightRow->addWidget(brightnessSlider_, 1);
    brightRow->addWidget(brightnessVal_);
    brightRow->addWidget(applyBrightBtn);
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
    previewLabel_ = new QLabel(tr("No image selected"), this);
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
    connect(browseBtn, &QPushButton::clicked, this, &AsusLcdWidget::browseImage);
    connect(uploadBtn, &QPushButton::clicked, this, &AsusLcdWidget::uploadImage);
    connect(deleteBtn, &QPushButton::clicked, this, &AsusLcdWidget::deleteSlot);
    connect(resetBtn, &QPushButton::clicked, this, &AsusLcdWidget::resetToDefault);
    connect(applyModeBtn, &QPushButton::clicked, this, &AsusLcdWidget::applyMode);
    connect(applyBrightBtn, &QPushButton::clicked, this, &AsusLcdWidget::applyBrightness);
    connect(fitModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AsusLcdWidget::updatePreview);
    connect(brightnessSlider_, &QSlider::valueChanged, this, [this](int val) {
        brightnessVal_->setText(QString::number(val) + QLatin1Char('%'));
    });

    refreshDevices();
}

void AsusLcdWidget::appendLog(const QString& msg)
{
    logBox_->append(msg);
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

void AsusLcdWidget::browseImage()
{
    QString path = QFileDialog::getOpenFileName(
        this,
        tr("Select LCD Image"),
        QString(),
        tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)")
    );
    if (path.isEmpty()) return;

    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull())
    {
        appendLog(tr("Failed to load image: %1 (%2)").arg(path, reader.errorString()));
        return;
    }

    imagePathEdit_->setText(path);
    loadedImage_ = img;
    updatePreview();
}

void AsusLcdWidget::updatePreview()
{
    if (loadedImage_.isNull()) return;

    auto fit = static_cast<AsusLcd::FitMode>(fitModeCombo_->currentData().toInt());
    QImage processed = AsusLcd::processImage(loadedImage_, widthSpin_->value(), heightSpin_->value(), fit);
    QPixmap pix = QPixmap::fromImage(processed).scaled(
        previewLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation
    );
    previewLabel_->setPixmap(pix);
}

void AsusLcdWidget::uploadImage()
{
    if (loadedImage_.isNull())
    {
        appendLog(tr("Select an image first."));
        return;
    }

    AsusLcd::DeviceController dev;
    if (!openSelectedDevice(dev)) return;

    int w = widthSpin_->value();
    int h = heightSpin_->value();
    auto fit = static_cast<AsusLcd::FitMode>(fitModeCombo_->currentData().toInt());
    QImage processed = AsusLcd::processImage(loadedImage_, w, h, fit);

    QString err;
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
    if (!dev.setMode(AsusLcd::DisplayModeType::Animation, 0, &err) ||
        !dev.setBrightness(80, false, &err))
    {
        appendLog(tr("Reset failed: %1").arg(err));
        return;
    }
    appendLog(tr("Reset to factory Built-in Animation (preset 0, 80% brightness)."));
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
