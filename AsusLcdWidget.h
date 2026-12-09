#ifndef ASUSLCDWIDGET_H
#define ASUSLCDWIDGET_H

#include "AsusLcdProtocol.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMovie>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextEdit>
#include <QThread>
#include <QWidget>

#include <atomic>

class AsusLcdWidget : public QWidget
{
    Q_OBJECT

public:
    explicit AsusLcdWidget(QWidget* parent = nullptr);
    ~AsusLcdWidget() override;

private slots:
    void refreshDevices();
    void onDeviceOrIdChanged();
    void onResolutionChanged();
    void browseMedia();
    void uploadOrStream();
    void stopStreaming();
    void applyMode();
    void applyBrightness();
    void deleteSlot();
    void resetToDefault();
    void updatePreview();

private:
    enum class MediaKind
    {
        None = 0,
        StaticImage,
        AnimatedGif,
        VideoFile
    };

    bool selectedVidPid(uint16_t& vid, uint16_t& pid);
    bool openSelectedDevice(AsusLcd::DeviceController& dev);
    void setStreamUiActive(bool streaming);
    void startGifStream(uint16_t vid, uint16_t pid, int targetW, int targetH, AsusLcd::FitMode fit);
    void startVideoStream(uint16_t vid, uint16_t pid, int targetW, int targetH, AsusLcd::FitMode fit);
    void appendLog(const QString& msg);

    QComboBox*   deviceCombo_      = nullptr;
    QLineEdit*   customVidEdit_    = nullptr;
    QLineEdit*   customPidEdit_    = nullptr;
    QSpinBox*    widthSpin_        = nullptr;
    QSpinBox*    heightSpin_       = nullptr;

    QLineEdit*   mediaPathEdit_    = nullptr;
    QComboBox*   fitModeCombo_     = nullptr;
    QSpinBox*    qualitySpin_      = nullptr;
    QSpinBox*    slotSpin_         = nullptr;
    QPushButton* uploadBtn_        = nullptr;
    QPushButton* stopBtn_          = nullptr;
    QPushButton* deleteBtn_        = nullptr;
    QPushButton* resetBtn_         = nullptr;

    QGroupBox*   previewGroup_     = nullptr;
    QLabel*      previewLabel_     = nullptr;

    QComboBox*   modeCombo_        = nullptr;
    QSpinBox*    modeIndexSpin_    = nullptr;
    QPushButton* applyModeBtn_     = nullptr;
    QSlider*     brightnessSlider_ = nullptr;
    QLabel*      brightnessVal_    = nullptr;
    QPushButton* applyBrightBtn_   = nullptr;
    QCheckBox*   standbyCheck_     = nullptr;

    QTextEdit*   logBox_           = nullptr;
    QImage       loadedImage_;
    QMovie*      previewMovie_     = nullptr;
    MediaKind    mediaKind_        = MediaKind::None;

    QThread*          streamThread_ = nullptr;
    std::atomic<bool> stopStream_{ false };
};

#endif // ASUSLCDWIDGET_H
