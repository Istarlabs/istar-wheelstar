// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/controller.h"
#include "core/logging.h"
#include "device/devicemanager.h"
#include "device/wheeldevice.h"
#include "ui/gametext.h"
#include "wheelstarsettings.h"

#include <KLocalizedString>
#include <KNotification>

#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QtConcurrent>

#include <ranges>
#include <utility>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace Wheelstar::Ui
{
    using Device::DeviceManager;
    using Device::WheelDevice;
    using Settings::WheelSettings;

    namespace
    {
        // The QML singleton factory has nothing but this to find the one instance main() owns by.
        Controller* s_instance = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

        constexpr auto RulesFile = "99-logitech-wheel-perms.rules"_L1;
        constexpr auto RulesDirectory = "/etc/udev/rules.d"_L1;
        /// The smallest steering range, in degrees, the app offers; the largest is the model's own, see
        /// WheelModel::maxRange. The 40 is the value of the Python Oversteer this is a port of, not measured here.
        constexpr int MinimumRange = 40;

        /// Hat directions count as buttons 100 to 103, so they can be assigned like the others.
        constexpr int HatButtonBase = 100;

        QString configDirectory()
        {
            return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/istar-wheelstar"_L1;
        }

        QStringList buttonSetupLabels()
        {
            return {
                i18n("Press toggle button/s"),    i18n("Press button to set 270°"), i18n("Press button to set 360°"),
                i18n("Press button to set 540°"), i18n("Press button to set 900°"), i18n("Press button for +10°"),
                i18n("Press button for -10°"),    i18n("Press button for +90°"),    i18n("Press button for -90°"),
            };
        }

        /// What each assignable button does once the wheel is grabbed: set a range, or change it by some degrees.
        constexpr std::array<std::pair<int, bool>, 8> ButtonActions{{
            {270, false},
            {360, false},
            {540, false},
            {900, false},
            {10, true},
            {-10, true},
            {90, true},
            {-90, true},
        }};

    } // namespace

    Controller::Controller(DeviceManager* devices, StartupOptions options, QObject* parent)
        : QObject(parent), m_deviceManager(devices), m_options(std::move(options))
    {
        s_instance = this;

        loadPreferences();
        migrateUpstreamProfiles();
        reloadProfiles();

        m_ffbMeterTimer.setInterval(250ms);
        connect(&m_ffbMeterTimer, &QTimer::timeout, this, &Controller::readFfbMeter);
        connect(m_deviceManager, &DeviceManager::devicesChanged, this, &Controller::updateDevices);

        connect(&m_tests, &TestController::message, this, &Controller::message);
        connect(&m_telemetry, &TelemetryController::sessionFinished, &m_statistics,
                &StatisticsController::storeSession);
        connect(&m_telemetry, &TelemetryController::eventReceived, &m_statistics, &StatisticsController::addGameEvent);
        connect(&m_telemetry, &TelemetryController::lapFinished, &m_statistics, &StatisticsController::storeLap);
        connect(&m_career, &CareerController::message, this, &Controller::message);
        connect(&m_career, &CareerController::jobsWritten, &m_statistics, &StatisticsController::refresh);
        connect(&m_statistics, &StatisticsController::jobsRead, &m_career, &CareerController::setKnownJobs);

        if (m_telemetry.pluginInstalled())
        {
            m_statistics.refreshGameNames();
        }

        // What is plugged in at start-up is no news either.
        for (const WheelDevice* device : m_deviceManager->devices())
        {
            m_readyDevices.insert(device->id(), device->name());
        }

        WheelDevice* first = m_options.device.isEmpty() ? nullptr : m_deviceManager->device(m_options.device);

        if (first == nullptr && !m_deviceManager->devices().isEmpty())
        {
            first = m_deviceManager->devices().first();
        }

        if (first != nullptr)
        {
            attachDevice(first);
        }
    }

    Controller::~Controller()
    {
        detachDevice();
        s_instance = nullptr;
    }

    TelemetryController* Controller::telemetry()
    {
        return &m_telemetry;
    }

    StatisticsController* Controller::statistics()
    {
        return &m_statistics;
    }

    CareerController* Controller::career()
    {
        return &m_career;
    }

    TestController* Controller::tests()
    {
        return &m_tests;
    }

    Controller* Controller::create(QQmlEngine* /*qmlEngine*/, QJSEngine* engine)
    {
        // main() owns it; QML must not delete it when the engine goes.
        QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
        Q_UNUSED(engine)
        return s_instance;
    }

    QString Controller::profileDirectory()
    {
        return configDirectory() + "/profiles"_L1;
    }

    QVariantList Controller::devices() const
    {
        QVariantList result;

        for (const WheelDevice* device : m_deviceManager->devices())
        {
            if (device->isReady())
            {
                result.append(QVariantMap{{u"id"_s, device->id()}, {u"name"_s, device->name()}});
            }
        }

        return result;
    }

    QString Controller::currentDeviceId() const
    {
        return m_device ? m_device->id() : QString();
    }

    void Controller::selectDevice(const QString& id)
    {
        if (id == currentDeviceId())
        {
            return;
        }

        if (WheelDevice* device = m_deviceManager->device(id); device != nullptr && device->isReady())
        {
            attachDevice(device);
        }
    }

    bool Controller::hasDevice() const
    {
        return m_device != nullptr;
    }

    int Controller::maxRange() const
    {
        return m_device ? m_device->maxRange() : 900;
    }

    QVariantList Controller::modes() const
    {
        QVariantList result;

        if (m_device)
        {
            for (const auto& mode : m_device->modes())
            {
                result.append(QVariantMap{{u"id"_s, mode.id}, {u"name"_s, mode.name}});
            }
        }

        return result;
    }

    bool Controller::permissionsMissing() const
    {
        return m_device && !m_device->hasPermissions();
    }

    QStringList Controller::profiles() const
    {
        return m_profiles;
    }

    QString Controller::currentProfile() const
    {
        const DeviceState* current = currentState();
        return current != nullptr ? current->profile : QString();
    }

    bool Controller::profileDirty() const
    {
        const DeviceState* current = currentState();
        return current != nullptr && !current->profile.isEmpty() && current->settings != current->reference;
    }

    QVariantMap Controller::settings() const
    {
        const DeviceState* current = currentState();
        return current != nullptr ? current->settings.toVariantMap() : QVariantMap();
    }

    QVariantMap Controller::buttonNames() const
    {
        QVariantMap result;

        for (auto name = m_buttonNames.cbegin(); name != m_buttonNames.cend(); ++name)
        {
            result.insert(QString::number(name.key()), name.value());
        }

        return result;
    }

    QString Controller::buttonNamesPath()
    {
        return configDirectory() + "/button-names.toml"_L1;
    }

    void Controller::reloadButtonNames()
    {
        const DeviceState* const current = currentState();
        m_buttonNames = m_device ? Settings::loadButtonNames(buttonNamesPath(), m_device->name(),
                                                             current != nullptr ? current->profile : QString())
                                 : Settings::ButtonLabels();
        Q_EMIT buttonNamesChanged();
    }

    void Controller::setButtonName(int index, const QString& name)
    {
        if (!m_device)
        {
            return;
        }

        if (const QString trimmed = name.trimmed(); trimmed.isEmpty())
        {
            m_buttonNames.remove(index);
        }
        else
        {
            m_buttonNames.insert(index, trimmed);
        }

        if (const auto saved =
                Settings::saveButtonNames(buttonNamesPath(), m_device->name(), state().profile, m_buttonNames);
            !saved)
        {
            Q_EMIT message(i18n("Error saving button names"), saved.error(), true);
        }

        Q_EMIT buttonNamesChanged();
    }

    void Controller::setButtonNote(int index, const QString& note)
    {
        if (!m_device)
        {
            return;
        }

        DeviceState& current = state();

        if (const QString trimmed = note.trimmed(); trimmed.isEmpty())
        {
            current.settings.buttonNotes.remove(index);
        }
        else
        {
            current.settings.buttonNotes.insert(index, trimmed);
        }

        Q_EMIT settingsChanged();
    }

    Controller::DeviceState& Controller::state()
    {
        // Inserts on purpose: the first access for a device creates its state.
        return *m_states.tryEmplace(currentDeviceId()).iterator;
    }

    const Controller::DeviceState* Controller::currentState() const
    {
        const auto found = m_states.constFind(currentDeviceId());
        return found == m_states.cend() ? nullptr : &*found;
    }

    void Controller::notifyDeviceChanges()
    {
        QHash<QString, QString> ready;

        for (const WheelDevice* device : m_deviceManager->devices())
        {
            if (device->isReady())
            {
                ready.insert(device->id(), device->name());
            }
        }

        // A mode switch disconnects and reconnects the wheel on purpose; that is not news.
        if (!m_pendingState)
        {
            for (const auto& [id, name] : ready.asKeyValueRange())
            {
                if (!m_readyDevices.contains(id))
                {
                    KNotification::event(u"wheelConnected"_s, i18n("Wheel connected"), name, u"input-gaming"_s);
                }
            }

            for (const auto& [id, name] : m_readyDevices.asKeyValueRange())
            {
                if (!ready.contains(id))
                {
                    KNotification::event(u"wheelDisconnected"_s, i18n("Wheel disconnected"), name, u"input-gaming"_s);
                }
            }
        }

        m_readyDevices = std::move(ready);
    }

    void Controller::updateDevices()
    {
        notifyDeviceChanges();

        // The selected wheel went away - unplugged, or switching modes. Its replacement is picked up below.
        // A removed wheel is still alive here and only deleted later, so the list is what says it is gone:
        // detaching now stops a running test before its thread can reach a wheel that is being destroyed.
        if (!m_device || !m_deviceManager->devices().contains(m_device.data()))
        {
            detachDevice();
        }

        if (!m_device)
        {
            const auto devices = m_deviceManager->devices();
            if (const auto ready = std::ranges::find_if(devices, &WheelDevice::isReady); ready != devices.end())
            {
                attachDevice(*ready);
            }
        }

        Q_EMIT devicesChanged();
    }

    void Controller::detachDevice()
    {
        m_tests.setDevice(nullptr);
        setGrabbed(false);

        if (m_device)
        {
            disconnect(m_device, nullptr, this, nullptr);
            m_device->close();
        }

        m_device = nullptr;
        m_steering = m_throttle = m_brake = m_clutch = 0;
        m_hatX = m_hatY = 0;
        m_buttons = 0;
        reloadButtonNames();
        Q_EMIT inputChanged();
        Q_EMIT deviceChanged();
        Q_EMIT settingsChanged();
        updateOverlay();
    }

    void Controller::attachDevice(WheelDevice* device)
    {
        detachDevice();
        m_device = device;
        m_device->open();
        m_tests.setDevice(device);

        // A removed device is deleted later; dropping the pointer here keeps every other path from using it.
        connect(m_device, &QObject::destroyed, this, [this] { updateDevices(); });
        connect(m_device, &WheelDevice::steeringChanged, this,
                [this](double position, qint64 timestamp)
                {
                    m_steering = position;

                    m_tests.steeringSample(position, timestamp);

                    Q_EMIT inputChanged();
                });
        connect(m_device, &WheelDevice::pedalChanged, this,
                [this](int axis, double pressed)
                {
                    switch (axis)
                    {
                        case ABS_Z:
                            m_throttle = pressed;
                            break;
                        case ABS_RZ:
                            m_brake = pressed;
                            break;
                        default:
                            m_clutch = pressed;
                            break;
                    }

                    Q_EMIT inputChanged();
                });
        connect(m_device, &WheelDevice::hatChanged, this, &Controller::onHat);
        connect(m_device, &WheelDevice::buttonChanged, this, &Controller::onButton);

        if (!m_states.contains(device->id()))
        {
            DeviceState initial;

            if (m_pendingState.has_value())
            {
                // Back after a mode switch: what was asked for before it still applies.
                initial = std::move(*m_pendingState);
                m_pendingState.reset();
            }
            else
            {
                initial.settings = WheelSettings::fromDevice(*device);

                if (!m_initialStateUsed)
                {
                    // The command line applies to the first wheel only, as upstream did.
                    m_initialStateUsed = true;

                    if (!m_options.profile.isEmpty())
                    {
                        if (const auto loaded = WheelSettings::load(profilePath(m_options.profile)))
                        {
                            initial.settings.overrideWith(*loaded);
                            initial.profile = m_options.profile;
                        }
                    }

                    initial.settings.overrideWith(m_options.settings);
                    initial.reference = initial.settings;
                }
            }

            m_states.insert(device->id(), initial);
        }

        reloadButtonNames();
        Q_EMIT deviceChanged();

        if (!device->hasPermissions() && WheelstarSettings::checkPermissions())
        {
            Q_EMIT permissionsNeeded(
                QStandardPaths::locate(QStandardPaths::GenericDataLocation, "istar-wheelstar/udev/"_L1 + RulesFile),
                RulesDirectory);
        }

        applyAll();
    }

    void Controller::applyAll()
    {
        if (!m_device)
        {
            return;
        }

        DeviceState& current = state();

        // A mode switch reconnects the wheel; the rest is applied to the device that comes back.
        if (current.settings.mode && current.settings.mode != m_device->mode())
        {
            m_pendingState = current;
            m_device->setMode(*current.settings.mode);
            return;
        }

        current.settings.applyTo(*m_device);

        if (current.settings.centerWheel.value_or(false))
        {
            centerWheel();
        }

        Q_EMIT settingsChanged();
        updateOverlay();
    }

    void Controller::centerWheel()
    {
        if (!m_device)
        {
            return;
        }

        // Full autocentre for a second pulls the wheel to the middle; then back to what is configured.
        m_device->setAutocenter(100);
        QTimer::singleShot(1s, m_device,
                           [this]
                           {
                               if (m_device)
                               {
                                   m_device->setAutocenter(state().settings.autocenter.value_or(0));
                               }
                           });
    }

    void Controller::setSetting(const QString& key, const QVariant& value)
    {
        if (!m_device)
        {
            return;
        }

        DeviceState& current = state();
        WheelSettings change;

        if (!change.setValue(key, value) || !current.settings.setValue(key, value))
        {
            qCWarning(WHEELSTAR) << "Unknown setting" << key << value;
            return;
        }

        if (key == "mode"_L1)
        {
            applyAll();
            return;
        }

        change.applyTo(*m_device);

        if (key == "center_wheel"_L1 && value.toBool())
        {
            centerWheel();
        }

        Q_EMIT settingsChanged();
        updateOverlay();
    }

    void Controller::applyMode(const QString& mode)
    {
        setSetting(u"mode"_s, mode);
    }

    void Controller::changeRangeBy(int delta)
    {
        if (m_device)
        {
            const int range = state().settings.range.value_or(m_device->maxRange());
            setSetting(u"range"_s, std::clamp(range + delta, MinimumRange, m_device->maxRange()));
        }
    }

    void Controller::refresh()
    {
        reloadProfiles();
        updateDevices();
    }

    QString Controller::profilePath(const QString& name)
    {
        return profileDirectory() + u'/' + name + ".toml"_L1;
    }

    void Controller::reloadProfiles()
    {
        QDir const directory(profileDirectory());
        m_profiles.clear();

        for (const QFileInfo& file : directory.entryInfoList({u"*.toml"_s}, QDir::Files, QDir::Name | QDir::IgnoreCase))
        {
            m_profiles.append(file.completeBaseName());
        }

        Q_EMIT profilesChanged();
    }

    void Controller::migrateUpstreamProfiles()
    {
        const QDir directory(profileDirectory());

        if (directory.exists())
        {
            return;
        }

        // First start: bring over upstream Oversteer's profiles, which it keeps as configparser files.
        directory.mkpath(u"."_s);
        QFile::setPermissions(directory.path(),
                              QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        const QDir upstream(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                            "/oversteer/profiles"_L1);

        for (const QFileInfo& file : upstream.entryInfoList({u"*.ini"_s}, QDir::Files))
        {
            if (const auto settings = WheelSettings::load(file.filePath()))
            {
                if (const auto saved = settings->save(profilePath(file.completeBaseName())); saved)
                {
                    qCInfo(WHEELSTAR) << "Imported the upstream profile" << file.filePath();
                }
                else
                {
                    qCWarning(WHEELSTAR) << saved.error();
                }
            }
        }
    }

    void Controller::loadProfile(const QString& name)
    {
        if (!m_device)
        {
            return;
        }

        DeviceState& current = state();

        if (name.isEmpty())
        {
            current.profile.clear();
            reloadButtonNames();
            Q_EMIT settingsChanged();
            return;
        }

        const auto loaded = WheelSettings::load(profilePath(name));

        if (!loaded)
        {
            Q_EMIT message(i18n("Error opening profile"), i18n("The selected profile can't be loaded."), true);
            return;
        }

        // A profile that leaves a setting out leaves it as the wheel has it, rather than disabling the control.
        current.settings = WheelSettings::fromDevice(*m_device);
        current.settings.overrideWith(*loaded);
        current.reference = current.settings;
        current.profile = name;
        reloadButtonNames();
        applyAll();
    }

    void Controller::saveProfile()
    {
        if (!m_device || state().profile.isEmpty())
        {
            return;
        }

        DeviceState& current = state();

        if (const auto saved = current.settings.save(profilePath(current.profile)); !saved)
        {
            Q_EMIT message(i18n("Error creating profile"), saved.error(), true);
            return;
        }

        current.reference = current.settings;
        Q_EMIT settingsChanged();
    }

    bool Controller::profileExists(const QString& name) const
    {
        return QFile::exists(profilePath(name));
    }

    void Controller::createProfile(const QString& name)
    {
        const QString trimmed = name.trimmed();

        // The name becomes a file name; upstream let "../x" write outside the profile directory.
        if (!m_device || trimmed.isEmpty() || trimmed.contains(u'/') || trimmed.startsWith(u'.'))
        {
            Q_EMIT message(i18n("Error creating profile"), i18n("\"%1\" cannot be used as a profile name.", name),
                           true);
            return;
        }

        state().profile = trimmed;
        saveProfile();
        reloadProfiles();
        reloadButtonNames();
        Q_EMIT settingsChanged();
    }

    void Controller::renameProfile(const QString& from, const QString& to)
    {
        const QString trimmed = to.trimmed();

        if (trimmed.isEmpty() || trimmed.contains(u'/') || trimmed.startsWith(u'.') || profileExists(trimmed) ||
            !QFile::rename(profilePath(from), profilePath(trimmed)))
        {
            Q_EMIT message(i18n("Error renaming profile"), i18n("\"%1\" cannot be used as a profile name.", to), true);
            return;
        }

        for (DeviceState& deviceState : m_states)
        {
            if (deviceState.profile == from)
            {
                deviceState.profile = trimmed;
            }
        }

        reloadProfiles();
        Q_EMIT settingsChanged();
    }

    void Controller::deleteProfile(const QString& name)
    {
        if (const auto removed = m_deletedProfiles.remove(profilePath(name)); !removed)
        {
            Q_EMIT message(i18n("Error deleting profile"), removed.error(), true);
            return;
        }

        QStringList users;

        for (const auto& [device, deviceState] : m_states.asKeyValueRange())
        {
            if (deviceState.profile == name)
            {
                deviceState.profile.clear();
                users.append(device);
            }
        }

        m_deletedProfileUsers.insert(name, users);
        reloadProfiles();
        Q_EMIT settingsChanged();
        Q_EMIT profileDeleted(name);
    }

    void Controller::restoreProfile(const QString& name)
    {
        if (const auto restored = m_deletedProfiles.restore(profilePath(name)); !restored)
        {
            Q_EMIT message(i18n("Error restoring profile"), restored.error(), true);
            return;
        }

        for (const QString& device : m_deletedProfileUsers.take(name))
        {
            // Another profile may have been chosen for the wheel since.
            if (const auto user = m_states.find(device); user != m_states.end() && user->profile.isEmpty())
            {
                user->profile = name;
            }
        }

        reloadProfiles();
        Q_EMIT settingsChanged();
    }

    void Controller::importProfile(const QUrl& file)
    {
        const QString path = file.toLocalFile();
        const QFileInfo info(path);

        if (info.suffix() != "toml"_L1 && info.suffix() != "ini"_L1)
        {
            Q_EMIT message(i18n("Error importing profile"), i18n("Invalid extension."), true);
            return;
        }

        if (profileExists(info.completeBaseName()))
        {
            Q_EMIT message(i18n("Error importing profile"), i18n("A profile with that name already exists."), true);
            return;
        }

        const auto settings = WheelSettings::load(path);
        const auto saved = settings ? settings->save(profilePath(info.completeBaseName()))
                                    : std::expected<void, QString>(std::unexpected(settings.error()));

        if (!saved)
        {
            Q_EMIT message(i18n("Error importing profile"), saved.error(), true);
            return;
        }

        reloadProfiles();
    }

    void Controller::exportProfile(const QString& name, const QUrl& file)
    {
        const QString target = file.toLocalFile();

        // The file dialog has already asked whether to overwrite it.
        QFile::remove(target);

        if (!QFile::copy(profilePath(name), target))
        {
            Q_EMIT message(i18n("Error exporting profile"), target, true);
        }
    }

    QString Controller::buttonSetupText() const
    {
        return m_setupStep ? buttonSetupLabels().at(*m_setupStep) : QString();
    }

    void Controller::startStopButtonSetup()
    {
        if (m_setupStep)
        {
            stopButtonSetup();
            return;
        }

        // Assigned into a draft: upstream overwrote the configuration at once, so stopping halfway lost it.
        m_buttonDraft = {};
        m_setupStep = 0;
        m_pressedCount = 0;
        Q_EMIT buttonSetupChanged();
    }

    void Controller::stopButtonSetup()
    {
        m_setupStep.reset();
        m_pressedCount = 0;
        Q_EMIT buttonSetupChanged();
    }

    void Controller::onHat(int axis, int value)
    {
        (axis == ABS_HAT0X ? m_hatX : m_hatY) = value;
        Q_EMIT inputChanged();

        if (value != 0)
        {
            onButton(HatButtonBase + (axis == ABS_HAT0X ? 0 : 2) + (value > 0 ? 1 : 0), true);
        }
    }

    void Controller::onButton(int index, bool pressed)
    {
        if (index < HatButtonBase)
        {
            const quint32 bit = 1U << static_cast<unsigned int>(index);

            if (pressed)
            {
                m_buttons |= bit;
                Q_EMIT inputChanged();
            }
            else
            {
                // A short press would not be seen otherwise.
                QTimer::singleShot(100ms, this,
                                   [this, bit]
                                   {
                                       m_buttons &= ~bit;
                                       Q_EMIT inputChanged();
                                   });
            }
        }

        if (pressed)
        {
            m_tests.buttonPressed();
        }

        if (m_setupStep)
        {
            onSetupButton(index, pressed);
        }
        else
        {
            onWheelButton(index, pressed);
        }
    }

    void Controller::onSetupButton(int index, bool pressed)
    {
        if (*m_setupStep == 0)
        {
            // The toggle is a chord: every button held down together, finished when all are let go.
            if (index >= HatButtonBase)
            {
                return;
            }

            if (pressed)
            {
                ++m_pressedCount;
                m_buttonDraft.toggle.append(index);
                return;
            }

            if (m_pressedCount > 0)
            {
                --m_pressedCount;

                if (m_pressedCount == 0)
                {
                    m_setupStep = 1;
                    Q_EMIT buttonSetupChanged();
                }
            }

            return;
        }

        if (!pressed)
        {
            return;
        }

        m_buttonDraft.actions.at(static_cast<std::size_t>(*m_setupStep - 1)) = index;
        m_setupStep = *m_setupStep + 1;

        if (std::cmp_greater(*m_setupStep, m_buttonDraft.actions.size()))
        {
            m_buttonConfig = m_buttonDraft;
            stopButtonSetup();
            savePreferences();
        }

        Q_EMIT buttonSetupChanged();
    }

    void Controller::onWheelButton(int index, bool pressed)
    {
        if (!m_device || !state().settings.useButtons.value_or(false))
        {
            return;
        }

        if (m_grabbed && m_pressedCount == 0 && pressed)
        {
            for (const auto& [action, button] : std::views::zip(ButtonActions, m_buttonConfig.actions))
            {
                if (button == index)
                {
                    const auto& [degrees, relative] = action;
                    const int current = state().settings.range.value_or(m_device->maxRange());
                    setSetting(u"range"_s,
                               std::clamp(relative ? current + degrees : degrees, MinimumRange, m_device->maxRange()));
                }
            }
        }

        if (!m_buttonConfig.toggle.contains(index) || index >= HatButtonBase)
        {
            return;
        }

        if (!pressed)
        {
            m_pressedCount = std::max(0, m_pressedCount - 1);
            return;
        }

        ++m_pressedCount;

        if (std::cmp_equal(m_pressedCount, m_buttonConfig.toggle.size()))
        {
            setGrabbed(!m_grabbed);
        }
    }

    void Controller::setGrabbed(bool grabbed)
    {
        if (m_grabbed == grabbed)
        {
            return;
        }

        // While grabbed, games do not see the wheel, so its buttons can change the range without side effects.
        m_grabbed = grabbed && m_device && m_device->setGrabbed(true);

        if (!grabbed && m_device)
        {
            m_device->setGrabbed(false);
        }

        updateOverlay();
    }

    bool Controller::overlayShowsRange() const
    {
        const DeviceState* current = currentState();

        if (!m_device || current == nullptr || !current->settings.range)
        {
            return false;
        }

        const QString mode = current->settings.rangeOverlay.value_or(u"never"_s);
        return mode == "always"_L1 || (mode == "auto"_L1 && m_grabbed);
    }

    bool Controller::overlayShowsFfbMeter() const
    {
        const DeviceState* current = currentState();
        return m_device && current != nullptr && current->settings.ffbOverlay.value_or(false);
    }

    bool Controller::overlayVisible() const
    {
        return overlayShowsRange() || overlayShowsFfbMeter();
    }

    void Controller::updateOverlay()
    {
        if (overlayShowsFfbMeter())
        {
            m_ffbMeterTimer.start();
        }
        else
        {
            m_ffbMeterTimer.stop();
        }

        Q_EMIT overlayChanged();
    }

    void Controller::readFfbMeter()
    {
        const auto level = m_device ? m_device->attribute("peak_ffb_level") : std::nullopt;

        if (!level)
        {
            return;
        }

        // The driver keeps the peak until it is reset.
        if (*level > 0)
        {
            m_device->setAttribute("peak_ffb_level", 0);
        }

        if (const int leds = ffbMeterLeds(*level); leds != m_ffbMeterLeds)
        {
            m_ffbMeterLeds = leds;
            Q_EMIT overlayChanged();
        }
    }

    bool Controller::checkPermissions() const
    {
        return WheelstarSettings::checkPermissions();
    }

    void Controller::setCheckPermissions(bool check)
    {
        WheelstarSettings::setCheckPermissions(check);
        savePreferences();
        Q_EMIT preferencesChanged();
    }

    bool Controller::showUnusedButtons() const
    {
        return WheelstarSettings::showUnusedButtons();
    }

    void Controller::setShowUnusedButtons(bool show)
    {
        WheelstarSettings::setShowUnusedButtons(show);
        savePreferences();
        Q_EMIT preferencesChanged();
    }

    QString Controller::language() const
    {
        return WheelstarSettings::language();
    }

    void Controller::setLanguage(const QString& language)
    {
        WheelstarSettings::setLanguage(language);
        savePreferences();
        Q_EMIT preferencesChanged();
    }

    QVariantList Controller::languages() const
    {
        const std::array<std::pair<const char*, QString>, 11> entries{{
            {"", i18n("System default")},
            {"en", i18n("English")},
            {"gl", i18n("Galician")},
            {"ru", i18n("Russian")},
            {"es", i18n("Spanish")},
            {"ca", i18n("Valencian")},
            {"fi", i18n("Finnish")},
            {"tr", i18n("Turkish")},
            {"de", i18n("German")},
            {"pl", i18n("Polish")},
            {"hu", i18n("Hungarian")},
        }};

        QVariantList result;

        for (const auto& [code, name] : entries)
        {
            result.append(QVariantMap{{u"code"_s, QString::fromLatin1(code)}, {u"name"_s, name}});
        }

        return result;
    }

    void Controller::loadPreferences()
    {
        m_buttonConfig.toggle = WheelstarSettings::toggleButtons();
        const QList<int> actions = WheelstarSettings::rangeButtons();

        for (const auto& [index, button] :
             std::views::enumerate(actions | std::views::take(m_buttonConfig.actions.size())))
        {
            m_buttonConfig.actions.at(static_cast<std::size_t>(index)) = button;
        }
    }

    void Controller::savePreferences() const
    {
        WheelstarSettings::setToggleButtons(m_buttonConfig.toggle);
        WheelstarSettings::setRangeButtons(QList<int>(m_buttonConfig.actions.begin(), m_buttonConfig.actions.end()));

        if (!WheelstarSettings::self()->save())
        {
            qCWarning(WHEELSTAR) << "Cannot save the preferences";
        }
    }

    void Controller::installPermissionRules()
    {
        QString rules =
            QStandardPaths::locate(QStandardPaths::GenericDataLocation, "istar-wheelstar/udev/"_L1 + RulesFile);

        if (rules.isEmpty())
        {
            // Run from the build directory, before an install.
            rules = QStringLiteral(WHEELSTAR_SOURCE_DIR "/data/udev/") + RulesFile;
        }

        // The path goes in as an argument, never into the script, so nothing in it is ever run as root.
        auto* process = new QProcess(this);
        connect(process, &QProcess::finished, this,
                [this, process](int exitCode, QProcess::ExitStatus status)
                {
                    process->deleteLater();

                    if (status == QProcess::NormalExit && exitCode == 0)
                    {
                        Q_EMIT message(i18n("Permissions rules installed."),
                                       i18n("In some cases, a system restart might be needed."), false);
                        Q_EMIT deviceChanged();
                        return;
                    }

                    Q_EMIT message(
                        i18n("Error installing permissions rules. Please, try again and make sure you use the "
                             "right password for the administrator user."),
                        QString(), true);
                });
        process->start(u"pkexec"_s,
                       {u"/bin/sh"_s, u"-c"_s,
                        u"cp -f \"$1\" %1/ && udevadm control --reload-rules && udevadm trigger"_s.arg(RulesDirectory),
                        u"sh"_s, rules});
    }

    void Controller::applyStartupOptions(const StartupOptions& options)
    {
        if (!options.profile.isEmpty())
        {
            loadProfile(options.profile);
        }

        for (const auto& [key, value] : options.settings.toVariantMap().asKeyValueRange())
        {
            setSetting(key, value);
        }

        if (options.command.isEmpty())
        {
            return;
        }

        if (m_command != nullptr && m_command->state() != QProcess::NotRunning)
        {
            qCWarning(WHEELSTAR) << "A companion command is still running; ignoring" << options.command;
            return;
        }

        // A finished (failed) command makes room for the new one.
        if (m_command != nullptr)
        {
            m_command->deleteLater();
            m_command = nullptr;
        }

        m_options.command = options.command;
        m_options.startManually = options.startManually;
        startCommandUnlessManual();
    }

    bool Controller::commandPending() const
    {
        return !m_options.command.isEmpty() && m_command == nullptr;
    }

    void Controller::startCommandUnlessManual()
    {
        if (m_options.command.isEmpty())
        {
            return;
        }

        const bool manually = m_options.startManually.value_or(
            currentState() != nullptr && currentState()->settings.startAppManually.value_or(false));

        if (!manually && m_device)
        {
            startCommand();
        }

        Q_EMIT commandChanged();
    }

    void Controller::startCommand()
    {
        if (!commandPending())
        {
            return;
        }

        // One argument is a shell command line ("game --flag"); several are the program and its arguments, as
        // Steam's %command% expands. Upstream passed a list to the shell, which ran only its first element.
        m_command = new QProcess(this);
        m_command->setProcessChannelMode(QProcess::ForwardedChannels);

        if (m_options.command.size() == 1)
        {
            m_command->setProgram(u"/bin/sh"_s);
            m_command->setArguments({u"-c"_s, m_options.command.first()});
        }
        else
        {
            m_command->setProgram(m_options.command.first());
            m_command->setArguments(m_options.command.mid(1));
        }

        // A notification rather than a dialog: when the game fails, the window is most likely behind something.
        const auto notifyFailure = [this]
        {
            KNotification::event(u"commandFailed"_s, i18n("Command error"),
                                 i18n("The supplied command failed:\n%1", m_options.command.join(u' ')),
                                 u"dialog-error"_s);
        };

        connect(m_command, &QProcess::finished, this,
                [this, notifyFailure](int exitCode, QProcess::ExitStatus status)
                {
                    if (status != QProcess::NormalExit || exitCode != 0)
                    {
                        notifyFailure();
                        return;
                    }

                    Q_EMIT quitRequested();
                });
        connect(m_command, &QProcess::errorOccurred, this,
                [notifyFailure](QProcess::ProcessError error)
                {
                    if (error == QProcess::FailedToStart)
                    {
                        notifyFailure();
                    }
                });

        m_command->start();
        Q_EMIT commandChanged();
    }
} // namespace Wheelstar::Ui
