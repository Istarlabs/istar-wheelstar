// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import net.kurokyuu.wheelstar

/// The laps of Assetto Corsa and Assetto Corsa Competizione for one car on one track, latest first, with the best
/// valid one at the top.
Kirigami.ScrollablePage {
    id: page

    /// The car and track the list shows ("car@track"); empty for the one driven last.
    property string combination: ""

    /// Every car and track driven, the one driven last first, each with a label.
    readonly property var combinations: {
        const seen = [];

        for (const lap of Wheelstar.statistics.laps) {
            if (!seen.some(entry => entry.key === lap.combination)) {
                seen.push({ key: lap.combination, label: i18nc("@item car on a track", "%1 · %2", lap.car, lap.track) });
            }
        }

        return seen;
    }
    readonly property string shownCombination: combination !== "" ? combination : (combinations.length > 0 ? combinations[0].key : "")
    readonly property var shown: Wheelstar.statistics.laps.filter(lap => lap.combination === shownCombination)
    /// The fastest lap that counts: a valid one, or for Assetto Corsa, which does not say, any.
    readonly property var best: {
        let fastest = null;

        for (const lap of shown) {
            if (lap.valid !== false && (fastest === null || lap.lapTime < fastest.lapTime)) {
                fastest = lap;
            }
        }

        return fastest;
    }

    /// Milliseconds as the games show a lap: "1:43.210".
    function formatLapTime(milliseconds: int): string {
        const minutes = Math.floor(milliseconds / 60000);
        const seconds = (milliseconds % 60000) / 1000;
        return minutes + ":" + seconds.toLocaleString(Qt.locale(), "f", 3).padStart(6, "0");
    }

    /// A sector's milliseconds as seconds: "38.402".
    function formatSector(milliseconds: int): string {
        return (milliseconds / 1000).toLocaleString(Qt.locale(), "f", 3);
    }

    /// Four values front left to rear right, rounded, as "FL/FR/RL/RR".
    function formatWheels(values: var, decimals: int): string {
        return values.map(value => value.toLocaleString(Qt.locale(), "f", decimals)).join(" / ");
    }

    title: i18n("Laps")

    actions: [
        Kirigami.Action {
            text: i18n("Refresh")
            icon.name: "view-refresh"
            enabled: !Wheelstar.statistics.loading
            onTriggered: Wheelstar.statistics.refresh()
        }
    ]

    Component.onCompleted: Wheelstar.statistics.refresh()

    ListView {
        id: list

        model: page.shown
        spacing: 0

        header: ColumnLayout {
            width: ListView.view.width
            spacing: Kirigami.Units.smallSpacing
            visible: list.count > 0

            RowLayout {
                Layout.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing

                QQC2.Label {
                    Layout.fillWidth: true
                    // i18n: %1 the number of laps, %2 the best lap time
                    text: page.best ? i18np("%1 lap · best %2", "%1 laps · best %2", list.count, page.formatLapTime(page.best.lapTime))
                                    : i18np("%1 lap · no valid lap yet", "%1 laps · no valid lap yet", list.count)
                    font.bold: true
                    elide: Text.ElideRight
                }

                QQC2.ComboBox {
                    visible: page.combinations.length > 1
                    textRole: "label"
                    valueRole: "key"
                    model: page.combinations
                    onActivated: page.combination = currentValue
                }
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }
        }

        delegate: QQC2.ItemDelegate {
            id: item

            required property var modelData

            readonly property bool isBest: page.best !== null && modelData.finishedAt.getTime() === page.best.finishedAt.getTime()

            width: ListView.view.width

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    // Assetto Corsa does not say whether a lap is valid: no icon then.
                    visible: item.modelData.valid !== null && item.modelData.valid !== undefined
                    source: item.modelData.valid ? "checkmark" : "dialog-cancel"
                    color: item.modelData.valid ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor

                    QQC2.ToolTip.visible: hovered.hovered
                    QQC2.ToolTip.text: item.modelData.valid ? i18n("Valid lap") : i18n("Invalid lap: track limits or a penalty")

                    HoverHandler {
                        id: hovered
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    QQC2.Label {
                        Layout.fillWidth: true
                        // i18n: %1 the lap's number, %2 the session type, %3 when it was driven
                        text: i18n("Lap %1 · %2 · %3", item.modelData.lapNumber, item.modelData.session,
                                   Qt.formatDateTime(item.modelData.finishedAt, Qt.locale(), Locale.ShortFormat))
                        font.bold: item.isBest
                        elide: Text.ElideRight
                    }

                    QQC2.Label {
                        Layout.fillWidth: true
                        // i18n: the tyres' mean core temperatures and pressures over the lap, and the hottest each brake got
                        text: i18n("Tyres %1 °C, %2 psi · brakes up to %3 °C", page.formatWheels(item.modelData.tyreTemperatures, 0),
                                   page.formatWheels(item.modelData.tyrePressures, 1), page.formatWheels(item.modelData.brakeTemperatures, 0))
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                }

                QQC2.Label {
                    // Sectors only where the game's are known (ACC).
                    visible: item.modelData.sectorTimes.length > 0
                    text: item.modelData.sectorTimes.map(sector => page.formatSector(sector)).join("  ")
                    color: Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }

                QQC2.Label {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                    horizontalAlignment: Text.AlignRight
                    text: item.modelData.fuelUsed === null || item.modelData.fuelUsed === undefined
                          ? "–" : i18n("%1 l", item.modelData.fuelUsed.toLocaleString(Qt.locale(), "f", 2))
                    font.features: { "tnum": 1 }
                }

                QQC2.Label {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                    horizontalAlignment: Text.AlignRight
                    text: page.formatLapTime(item.modelData.lapTime)
                    font.bold: item.isBest
                    font.features: { "tnum": 1 }
                    color: item.isBest ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.textColor
                }
            }
        }

        QQC2.BusyIndicator {
            anchors.centerIn: parent
            running: Wheelstar.statistics.loading && list.count === 0
            visible: running
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !Wheelstar.statistics.loading
            icon.name: Wheelstar.statistics.error.length > 0 ? "network-disconnect" : "chronometer"
            text: Wheelstar.statistics.error.length > 0 ? i18n("The statistics cannot be read") : i18n("No laps recorded yet")
            explanation: Wheelstar.statistics.error.length > 0
                         ? Wheelstar.statistics.error
                         : i18n("Drive Assetto Corsa or Assetto Corsa Competizione with the shared memory bridge running: every completed lap shows up here.")
        }
    }
}
