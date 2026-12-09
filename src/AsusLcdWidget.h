#ifndef ASUSLCDWIDGET_H
#define ASUSLCDWIDGET_H

#include "AsusLcdProtocol.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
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
    explicit AsusLcdWidget(const AsusLcd::ProfileState& initialState, QWidget* parent = nullptr);
    ~AsusLcdWidget() override = default;

    void applyState(const AsusLcd::ProfileState& state);
    void appendExternalLog(const QString& msg);

signals:
    void stateChanged(const AsusLcd::ProfileState& state);

private slots:
    void refreshDevices();
    void onDeviceOrIdChanged();
    void onResolutionChanged();
    void browseImage();
    void uploadImage();
    void applyMode();
    void applyBrightness();
    void deleteSlot();
    void resetToDefault();
    void updatePreview();

private:
    bool selectedVidPid(uint16_t& vid, uint16_t& pid);
    bool openSelectedDevice(AsusLcd::DeviceController& dev);
    AsusLcd::ProfileState captureState(const QString& flashKey = QString()) const;
    void emitState(const QString& flashKey = QString());
    void appendLog(const QString& msg);

    QComboBox*   deviceCombo_      = nullptr;
    QLineEdit*   customVidEdit_    = nullptr;
    QLineEdit*   customPidEdit_    = nullptr;
    QSpinBox*    widthSpin_        = nullptr;
    QSpinBox*    heightSpin_       = nullptr;

    QLineEdit*   imagePathEdit_    = nullptr;
    QComboBox*   fitModeCombo_     = nullptr;
    QSpinBox*    qualitySpin_      = nullptr;
    QSpinBox*    slotSpin_         = nullptr;

    QGroupBox*   previewGroup_     = nullptr;
    QLabel*      previewLabel_     = nullptr;

    QComboBox*   modeCombo_        = nullptr;
    QSpinBox*    modeIndexSpin_    = nullptr;
    QSlider*     brightnessSlider_ = nullptr;
    QLabel*      brightnessVal_    = nullptr;
    QCheckBox*   standbyCheck_     = nullptr;

    QTextEdit*   logBox_           = nullptr;
    QImage       loadedImage_;
    QString      lastFlashedKey_;
};

#endif // ASUSLCDWIDGET_H
