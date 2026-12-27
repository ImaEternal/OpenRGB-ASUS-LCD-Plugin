QT += core gui widgets

DEFINES += OPENRGBASUSLCDPLUGIN_LIBRARY
TEMPLATE = lib
CONFIG += plugin c++17

VERSION_STR = 0.1.0
GIT_COMMIT_ID = $$system(git --git-dir \"$$_PRO_FILE_PWD_/.git\" --work-tree \"$$_PRO_FILE_PWD_\" rev-parse --short HEAD)
isEmpty(GIT_COMMIT_ID) {
    GIT_COMMIT_ID = dev
}

DEFINES += \
    VERSION_STRING=\\\"$$VERSION_STR\\\" \
    GIT_COMMIT_ID=\\\"$$GIT_COMMIT_ID\\\"

HEADERS += \
    src/OpenRGBAsusLcdPlugin.h \
    src/AsusLcdWidget.h \
    src/AsusLcdProtocol.h \
    OpenRGB/OpenRGBPluginInterface.h

SOURCES += \
    src/OpenRGBAsusLcdPlugin.cpp \
    src/AsusLcdWidget.cpp \
    src/AsusLcdProtocol.cpp

RESOURCES += \
    resources.qrc

INCLUDEPATH += \
    src/ \
    OpenRGB/ \
    OpenRGB/i2c_smbus \
    OpenRGB/RGBController \
    OpenRGB/net_port \
    OpenRGB/dependencies/json

win32 {
    DEFINES += _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN NOMINMAX HID_API_NO_EXPORT_DEFINE

    VCPKG_ROOT_ENV = $$(VCPKG_INSTALLATION_ROOT)
    !isEmpty(VCPKG_ROOT_ENV) {
        VCPKG_INC = $$VCPKG_ROOT_ENV/installed/x64-windows-static-md/include
        VCPKG_LIB = $$VCPKG_ROOT_ENV/installed/x64-windows-static-md/lib
        INCLUDEPATH += $$VCPKG_INC $$VCPKG_INC/hidapi $$VCPKG_INC/libusb-1.0
        LIBS += -L$$VCPKG_LIB -lhidapi -llibusb-1.0
    }

    LIBS += -lws2_32 -lole32 -lsetupapi -lcfgmgr32 -luuid
}

unix:!macx {
    CONFIG += link_pkgconfig
    PKGCONFIG += libusb-1.0 hidapi-hidraw
    target.path = $$PREFIX/lib/openrgb/plugins/
    INSTALLS += target
}
