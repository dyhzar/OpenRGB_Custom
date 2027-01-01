# OpenRGB plugin: copies the PS5 controller light bar color received by
# chiaki-ng / chiaki-ngx to OpenRGB devices. Needs plugin API 5.

QT          += core gui widgets
CONFIG      += plugin c++17 release
CONFIG      -= debug_and_release
TEMPLATE     = lib
TARGET       = ChiakiLightPlugin

OPENRGB_ROOT = $$PWD/../..

INCLUDEPATH += $$OPENRGB_ROOT                       \
               $$OPENRGB_ROOT/RGBController         \
               $$OPENRGB_ROOT/dependencies/json

HEADERS     += ChiakiLightPlugin.h ChiakiLogParser.h ChiakiLogFollower.h
SOURCES     += ChiakiLightPlugin.cpp ChiakiLogFollower.cpp
OTHER_FILES += ChiakiLight.json

msvc: QMAKE_CXXFLAGS += /utf-8
