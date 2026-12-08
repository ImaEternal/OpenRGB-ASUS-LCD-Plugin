#ifndef ASUSLCDWIDGET_H
#define ASUSLCDWIDGET_H

#include "AsusLcdProtocol.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextEdit>
#include <QWidget>

class AsusLcdWidget : public QWidget
{
    Q_OBJECT

public:
    explicit AsusLcdWidget(QWidget* parent = nullptr);
    ~AsusLcdWidget() override = default;

private slots:
    void refreshDevices();
    void browseImage();
    void uploadImage();
    void applyMode();
    void applyBrightness();
    void deleteSlot();
    void updatePreview();

private:
    bool openSelectedDevice(AsusLcd::DeviceController& dev, int& outW, int& outH);
    void appendLog(const QString& msg);

    QComboBox*   deviceCombo_     = nullptr;
    QLineEdit*   customVidEdit_   = nullptr;
    QLineEdit*   customPidEdit_   = nullptr;

    QLineEdit*   imagePathEdit_   = nullptr;
    QComboBox*   fitModeCombo_    = nullptr;
    QSpinBox*    qualitySpin_     = nullptr;
    QSpinBox*    slotSpin_        = nullptr;
    QLabel*      previewLabel_    = nullptr;

    QComboBox*   modeCombo_       = nullptr;
    QSpinBox*    modeIndexSpin_   = nullptr;
    QSlider*     brightnessSlider_= nullptr;
    QLabel*      brightnessVal_   = nullptr;
    QCheckBox*   standbyCheck_    = nullptr;

    QTextEdit*   logBox_          = nullptr;
    QImage       loadedImage_;
};

#endif // ASUSLCDWIDGET_H
