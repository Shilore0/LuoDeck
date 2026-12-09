QT += core gui widgets network

CONFIG += c++17
TEMPLATE = app
TARGET = LuoDeck

# 版本号只在 src/version.h 维护
QMAKE_TARGET_COMPANY = "LuoDeck"
QMAKE_TARGET_PRODUCT = "LuoDeck"
QMAKE_TARGET_DESCRIPTION = "Windows 图标启动面板"
QMAKE_TARGET_COPYRIGHT = "MIT License"

# 用自备的 .rc：qmake 自动生成的版本信息会把 UTF-8 中文按 GBK 编译，
# 通知横幅里的应用名会变成乱码（详见 LuoDeck.rc 里的注释）
RC_FILE = LuoDeck.rc

DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/canvaswidget.cpp \
    src/itemwidget.cpp \
    src/appitemwidget.cpp \
    src/groupitemwidget.cpp \
    src/grouppopup.cpp \
    src/icontile.cpp \
    src/settingsdialog.cpp \
    src/foldersettingsdialog.cpp \
    src/shellintegration.cpp \
    src/shellselection.cpp \
    src/windowfx.cpp \
    src/iconprovider.cpp \
    src/launcher.cpp \
    src/appconfig.cpp \
    src/theme.cpp \
    src/i18n.cpp \
    src/layoutengine.cpp \
    src/hotkey.cpp \
    src/winapps.cpp \
    src/winappdialog.cpp \
    src/pinyin.cpp \
    src/searchindex.cpp \
    src/searchoverlay.cpp \
    src/updatechecker.cpp

HEADERS += \
    src/version.h \
    src/versionutil.h \
    src/mainwindow.h \
    src/canvaswidget.h \
    src/itemwidget.h \
    src/appitemwidget.h \
    src/groupitemwidget.h \
    src/grouppopup.h \
    src/icontile.h \
    src/settingsdialog.h \
    src/foldersettingsdialog.h \
    src/shellintegration.h \
    src/shellselection.h \
    src/windowfx.h \
    src/iconprovider.h \
    src/launcher.h \
    src/appconfig.h \
    src/theme.h \
    src/i18n.h \
    src/layoutengine.h \
    src/hotkey.h \
    src/metrics.h \
    src/winapps.h \
    src/winappdialog.h \
    src/pinyin.h \
    src/searchindex.h \
    src/searchoverlay.h \
    src/updatechecker.h

win32 {
    LIBS += -luser32 -lshell32 -lole32 -loleaut32 -luuid -ldwmapi -lgdi32
}

CONFIG(release, debug|release) {
    QMAKE_CXXFLAGS += /utf-8
    DESTDIR = $$PWD/bin
}

CONFIG(debug, debug|release) {
    QMAKE_CXXFLAGS += /utf-8
    DESTDIR = $$PWD/bin
}
