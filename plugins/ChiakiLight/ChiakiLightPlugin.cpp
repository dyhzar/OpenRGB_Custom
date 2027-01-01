/*---------------------------------------------------------*\
| ChiakiLightPlugin.cpp                                     |
|                                                           |
|   Copies the PS5 controller light bar color received by   |
|   chiaki-ng / chiaki-ngx to OpenRGB devices               |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "ChiakiLightPlugin.h"

#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

#include "ResourceManagerCallback.h"

#define PLUGIN_NAME             "Chiaki Light"
#define SETTINGS_KEY            "ChiakiLightPlugin"
#define POLL_INTERVAL_MS        30
#define LOG_LEVEL_INFO          3   /* LL_INFO in LogManager.h */

/*---------------------------------------------------------*\
| Plugin information                                        |
\*---------------------------------------------------------*/
OpenRGBPluginInfo ChiakiLightPlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;

    info.Name               = PLUGIN_NAME;
    info.Description        = "Copie la couleur de la manette PS5 (ChiakiNG) sur vos appareils";
    info.Version            = "1.0";
    info.Commit             = "";
    info.URL                = "";
    info.Location           = OPENRGB_PLUGIN_LOCATION_TOP;
    info.Label              = "Manette PS5";
    info.TabIconString      = "";
    info.ProtocolVersion    = 0;

    return(info);
}

unsigned int ChiakiLightPlugin::GetPluginAPIVersion()
{
    return(OPENRGB_PLUGIN_API_VERSION);
}

/*---------------------------------------------------------*\
| Life cycle                                                |
\*---------------------------------------------------------*/
void ChiakiLightPlugin::Load(OpenRGBPluginAPIInterface* plugin_api_ptr)
{
    api         = plugin_api_ptr;
    detecting   = (api->GetDetectionPercent() < 100);

    LoadSettings();
    follower.SetDirectory(directory);

    timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    connect(timer, &QTimer::timeout, this, &ChiakiLightPlugin::Tick);
    timer->start(POLL_INTERVAL_MS);
}

void ChiakiLightPlugin::Unload()
{
    delete timer;
    timer = nullptr;

    if(session_active)
    {
        RestoreDevices();
        session_active = false;
    }
}

/*---------------------------------------------------------*\
| Settings                                                  |
\*---------------------------------------------------------*/
void ChiakiLightPlugin::LoadSettings()
{
    nlohmann::json settings = api->GetSettings(SETTINGS_KEY);

    directory = ChiakiLogFollower::DefaultDirectory();

    if(!settings.is_object())
    {
        return;
    }

    try
    {
        enabled     = settings.value("enabled", true);
        restore     = settings.value("restore", true);
        brightness  = qBound(0, settings.value("brightness", 100), 100);

        if(settings.contains("directory"))
        {
            directory = QString::fromStdString(settings["directory"].get<std::string>());
        }

        if(settings.contains("devices"))
        {
            targets = settings["devices"].get<std::set<std::string>>();
            chosen  = true;
        }
    }
    catch(const nlohmann::json::exception&)
    {
        Log("Invalid settings, using the defaults for the rest");
    }
}

void ChiakiLightPlugin::StoreSettings()
{
    nlohmann::json settings;

    settings["enabled"]     = enabled;
    settings["restore"]     = restore;
    settings["brightness"]  = brightness;

    if(directory != ChiakiLogFollower::DefaultDirectory())
    {
        settings["directory"] = directory.toStdString();
    }

    if(chosen)
    {
        settings["devices"] = targets;
    }

    api->SetSettings(SETTINGS_KEY, settings);
    api->SaveSettings();
}

/*---------------------------------------------------------*\
| Main loop, in the GUI thread                              |
\*---------------------------------------------------------*/
void ChiakiLightPlugin::Tick()
{
    if(devices_changed.exchange(false))
    {
        RefreshDeviceList();
        force_send = true;
    }

    if(enabled)
    {
        follower.Poll();
    }

    const ChiakiLogParser& parser = follower.Parser();

    bool active = enabled && follower.IsLive() && parser.has_color;

    if(active)
    {
        if(!session_active)
        {
            session_active  = true;
            sent            = false;
            saved_states.clear();
            Log("Controller color received, following it");
        }

        RGBColor color = ToRGBColor((parser.red   * brightness / 100),
                                    (parser.green * brightness / 100),
                                    (parser.blue  * brightness / 100));

        if(!sent || force_send || color != sent_color)
        {
            SendColor(color);
        }
    }
    else if(session_active)
    {
        RestoreDevices();
        session_active = false;
        Log("Session over");
    }

    UpdateStatus();
}

void ChiakiLightPlugin::SendColor(RGBColor color)
{
    std::lock_guard<std::mutex> lock(devices_mutex);

    /*-----------------------------------------------------*\
    | Try again on the next tick once detection is over     |
    \*-----------------------------------------------------*/
    if(detecting)
    {
        return;
    }

    for(RGBControllerInterface* controller : api->GetRGBControllers())
    {
        std::string id = DeviceId(controller);

        if(targets.count(id) == 0)
        {
            continue;
        }

        int active_mode = controller->GetActiveMode();

        if(saved_states.count(id) == 0)
        {
            SavedState state;
            state.mode = active_mode;

            for(unsigned int led_idx = 0; led_idx < controller->GetLEDCount(); led_idx++)
            {
                state.colors.push_back(controller->GetColor(led_idx));
            }

            saved_states[id] = state;
        }

        bool direct = (active_mode >= 0)
                   && ((unsigned int)active_mode < controller->GetModeCount())
                   && (controller->GetModeName(active_mode) == "Direct");

        controller->SetAllColors(color);

        if(!direct)
        {
            controller->SetCustomMode();
        }

        controller->UpdateLEDs();
    }

    sent        = true;
    force_send  = false;
    sent_color  = color;
}

void ChiakiLightPlugin::RestoreDevices()
{
    std::lock_guard<std::mutex> lock(devices_mutex);

    if(restore && !detecting)
    {
        for(RGBControllerInterface* controller : api->GetRGBControllers())
        {
            std::map<std::string, SavedState>::iterator state = saved_states.find(DeviceId(controller));

            if(state == saved_states.end())
            {
                continue;
            }

            for(unsigned int led_idx = 0; led_idx < state->second.colors.size() && led_idx < controller->GetLEDCount(); led_idx++)
            {
                controller->SetColor(led_idx, state->second.colors[led_idx]);
            }

            controller->SetActiveMode(state->second.mode);
            controller->UpdateMode();
            controller->UpdateLEDs();
        }
    }

    saved_states.clear();
}

std::string ChiakiLightPlugin::DeviceId(RGBControllerInterface* controller)
{
    return(controller->GetName() + "|" + controller->GetLocation());
}

void ChiakiLightPlugin::Log(const char* message)
{
    api->LogEntry("ChiakiLight", 0, LOG_LEVEL_INFO, "[ChiakiLight] %s", message);
}

/*---------------------------------------------------------*\
| User interface                                            |
\*---------------------------------------------------------*/
QWidget* ChiakiLightPlugin::GetWidget()
{
    widget                      = new QWidget();
    QVBoxLayout*    layout      = new QVBoxLayout(widget);
    QFormLayout*    form        = new QFormLayout();

    QCheckBox*      enable_box  = new QCheckBox("Suivre la couleur de la manette pendant une session ChiakiNG");
    enable_box->setChecked(enabled);
    connect(enable_box, &QCheckBox::toggled, this, [this](bool checked)
    {
        enabled = checked;

        if(checked)
        {
            follower.SetDirectory(directory);
        }

        StoreSettings();
    });

    status_label                = new QLabel();
    status_label->setWordWrap(true);

    color_label                 = new QLabel();
    color_label->setFixedSize(120, 32);

    device_list                 = new QListWidget();
    connect(device_list, &QListWidget::itemChanged, this, [this](QListWidgetItem* item)
    {
        std::string id = item->data(Qt::UserRole).toString().toStdString();

        if(item->checkState() == Qt::Checked)
        {
            targets.insert(id);
        }
        else
        {
            targets.erase(id);
        }

        chosen      = true;
        force_send  = true;
        StoreSettings();
    });

    QSlider*        slider      = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    slider->setValue((int)brightness);
    connect(slider, &QSlider::valueChanged, this, [this](int value) { brightness = (unsigned int)value; });
    connect(slider, &QSlider::sliderReleased, this, [this]() { StoreSettings(); });

    QCheckBox*      restore_box = new QCheckBox("Remettre la lumière d'avant à la fin de la session");
    restore_box->setChecked(restore);
    connect(restore_box, &QCheckBox::toggled, this, [this](bool checked) { restore = checked; StoreSettings(); });

    QLineEdit*      path_edit   = new QLineEdit(QDir::toNativeSeparators(directory));
    path_edit->setReadOnly(true);
    QPushButton*    path_button = new QPushButton("Changer...");
    connect(path_button, &QPushButton::clicked, this, [this, path_edit]()
    {
        QString path = QFileDialog::getExistingDirectory(widget, "Dossier des journaux de ChiakiNG", directory);

        if(!path.isEmpty())
        {
            directory = path;
            path_edit->setText(QDir::toNativeSeparators(path));
            follower.SetDirectory(directory);
            StoreSettings();
        }
    });

    QHBoxLayout*    path_layout = new QHBoxLayout();
    path_layout->addWidget(path_edit);
    path_layout->addWidget(path_button);

    form->addRow("État :",              status_label);
    form->addRow("Couleur reçue :",     color_label);
    form->addRow("Appareils :",         device_list);
    form->addRow("Luminosité :",        slider);
    form->addRow("Journaux :",          path_layout);

    layout->addWidget(enable_box);
    layout->addLayout(form);
    layout->addWidget(restore_box);
    layout->addStretch();

    devices_changed = true;

    return(widget);
}

void ChiakiLightPlugin::RefreshDeviceList()
{
    std::lock_guard<std::mutex> lock(devices_mutex);

    if(detecting)
    {
        return;
    }

    if(device_list)
    {
        device_list->blockSignals(true);
        device_list->clear();
    }

    for(RGBControllerInterface* controller : api->GetRGBControllers())
    {
        std::string id = DeviceId(controller);

        /*-------------------------------------------------*\
        | Until the user chooses, follow with the Bluetooth |
        | lamp this plugin was written for                  |
        \*-------------------------------------------------*/
        if(!chosen && controller->GetVendor() == "MELK")
        {
            targets.insert(id);
        }

        if(device_list)
        {
            QListWidgetItem* item = new QListWidgetItem(QString::fromStdString(controller->GetName()));
            item->setData(Qt::UserRole, QString::fromStdString(id));
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            item->setCheckState(targets.count(id) ? Qt::Checked : Qt::Unchecked);
            device_list->addItem(item);
        }
    }

    if(device_list)
    {
        device_list->blockSignals(false);
    }
}

void ChiakiLightPlugin::UpdateStatus()
{
    if(!status_label || !color_label)
    {
        return;
    }

    const ChiakiLogParser&  parser = follower.Parser();
    QString                 status;
    QString                 style  = "border: 1px solid gray;";

    if(!enabled)
    {
        status = "Désactivé";
    }
    else if(!QDir(directory).exists())
    {
        status = "Dossier des journaux introuvable";
    }
    else if(!follower.IsLive())
    {
        status = "En attente d'une session ChiakiNG";
    }
    else if(parser.has_color)
    {
        status = targets.empty() ? "Couleur reçue, mais aucun appareil n'est coché" : "Session en cours, couleur suivie";
        style += QString(" background-color: rgb(%1, %2, %3);").arg(parser.red).arg(parser.green).arg(parser.blue);
    }
    else if(parser.streaming && !parser.verbose)
    {
        status = "Session détectée, mais sans couleur : dans ChiakiNG, cochez Settings > Config > Verbose Logging, puis relancez la session";
    }
    else
    {
        status = "Session détectée, en attente d'une première couleur";
    }

    if(status_label->text() != status)
    {
        status_label->setText(status);
    }

    if(color_label->styleSheet() != style)
    {
        color_label->setStyleSheet(style);
    }
}

QMenu* ChiakiLightPlugin::GetTrayMenu()
{
    return(nullptr);
}

/*---------------------------------------------------------*\
| Notifications, possibly from other threads                |
\*---------------------------------------------------------*/
void ChiakiLightPlugin::ResourceManagerUpdated(unsigned int update_reason)
{
    switch(update_reason)
    {
        case RESOURCEMANAGER_UPDATE_REASON_DETECTION_STARTED:
        {
            std::lock_guard<std::mutex> lock(devices_mutex);
            detecting = true;
            break;
        }

        case RESOURCEMANAGER_UPDATE_REASON_DETECTION_COMPLETE:
        {
            std::lock_guard<std::mutex> lock(devices_mutex);
            detecting       = false;
            devices_changed = true;
            break;
        }

        case RESOURCEMANAGER_UPDATE_REASON_DEVICE_LIST_UPDATED:
            devices_changed = true;
            break;
    }
}

/*---------------------------------------------------------*\
| Unused parts of the plugin interface                      |
\*---------------------------------------------------------*/
void            ChiakiLightPlugin::OnProfileAboutToLoad()                                       {}
void            ChiakiLightPlugin::OnProfileLoad(nlohmann::json)                                {}
nlohmann::json  ChiakiLightPlugin::OnProfileSave()                                              { return(nlohmann::json()); }
unsigned char*  ChiakiLightPlugin::OnSDKCommand(unsigned int, unsigned char*, unsigned int*)    { return(nullptr); }
void            ChiakiLightPlugin::ProfileManagerUpdated(unsigned int)                          {}
void            ChiakiLightPlugin::SettingsManagerUpdated(unsigned int)                         {}
