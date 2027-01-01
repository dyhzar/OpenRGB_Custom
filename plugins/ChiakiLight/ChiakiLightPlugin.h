/*---------------------------------------------------------*\
| ChiakiLightPlugin.h                                       |
|                                                           |
|   Copies the PS5 controller light bar color received by   |
|   chiaki-ng / chiaki-ngx to OpenRGB devices               |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QObject>
#include <QPointer>
#include <QSlider>
#include <QTimer>
#include <QWidget>

#include "ChiakiLogFollower.h"
#include "OpenRGBPluginInterface.h"

class ChiakiLightPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "ChiakiLight.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    OpenRGBPluginInfo   GetPluginInfo() override;
    unsigned int        GetPluginAPIVersion() override;

    void                Load(OpenRGBPluginAPIInterface* plugin_api_ptr) override;
    QWidget*            GetWidget() override;
    QMenu*              GetTrayMenu() override;
    void                Unload() override;
    void                OnProfileAboutToLoad() override;
    void                OnProfileLoad(nlohmann::json profile_data) override;
    nlohmann::json      OnProfileSave() override;
    unsigned char*      OnSDKCommand(unsigned int pkt_id, unsigned char* pkt_data, unsigned int* pkt_size) override;

    void                ProfileManagerUpdated(unsigned int update_reason) override;
    void                ResourceManagerUpdated(unsigned int update_reason) override;
    void                SettingsManagerUpdated(unsigned int update_reason) override;

private:
    /*-----------------------------------------------------*\
    | What a device showed before the session               |
    \*-----------------------------------------------------*/
    struct SavedState
    {
        int                     mode;
        std::vector<RGBColor>   colors;
    };

    OpenRGBPluginAPIInterface*          api             = nullptr;
    QTimer*                             timer           = nullptr;
    ChiakiLogFollower                   follower;

    /*-----------------------------------------------------*\
    | OpenRGB frees its devices on a rescan, from another   |
    | thread. The mutex is held while devices are in use.   |
    \*-----------------------------------------------------*/
    std::mutex                          devices_mutex;
    bool                                detecting       = false;
    std::atomic<bool>                   devices_changed { true };

    bool                                enabled         = true;
    bool                                restore         = true;
    unsigned int                        brightness      = 100;
    bool                                chosen          = false;
    std::set<std::string>               targets;
    QString                             directory;

    bool                                session_active  = false;
    bool                                force_send      = false;
    bool                                sent            = false;
    RGBColor                            sent_color      = 0;
    std::map<std::string, SavedState>   saved_states;

    QPointer<QWidget>                   widget;
    QPointer<QLabel>                    status_label;
    QPointer<QLabel>                    color_label;
    QPointer<QListWidget>               device_list;

    void                LoadSettings();
    void                StoreSettings();
    void                Tick();
    void                SendColor(RGBColor color);
    void                RestoreDevices();
    void                RefreshDeviceList();
    void                UpdateStatus();
    void                Log(const char* message);
    static std::string  DeviceId(RGBControllerInterface* controller);
};
