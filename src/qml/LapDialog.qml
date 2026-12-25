// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import net.kurokyuu.istar

/// One lap in detail: its time and sectors, whether it counted, and the tyres and brakes wheel by wheel.
Kirigami.Dialog {
    id: dialog

    /// A lap as the controller hands it out.
    property var lap: ({})
    /// The page's formatting, so a time reads the same in the list and here.
    property var formatLapTime
    property var formatSector

    /// Four values of the wheels, laid out as on the car seen from above: front left and right, rear left and right.
    component WheelGrid: GridLayout {
        id: wheels

        property var values: [0, 0, 0, 0]
        property int decimals: 0
        property string unit: ""

        columns: 3
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: 0

        Item {
            Layout.preferredWidth: 1
        }
        QQC2.Label {
            Layout.alignment: Qt.AlignRight
            text: i18nc("@label the car's left side", "left")
            opacity: 0.7
            font: Kirigami.Theme.smallFont
        }
        QQC2.Label {
            Layout.alignment: Qt.AlignRight
            text: i18nc("@label the car's right side", "right")
            opacity: 0.7
            font: Kirigami.Theme.smallFont
        }
        QQC2.Label {
            text: i18nc("@label the front axle of the car", "Front")
            opacity: 0.7
        }
        QQC2.Label {
            Layout.minimumWidth: Kirigami.Units.gridUnit * 4
            horizontalAlignment: Text.AlignRight
            text: wheels.values[0].toLocaleString(Qt.locale(), "f", wheels.decimals) + " " + wheels.unit
            font.features: { "tnum": 1 }
        }
        QQC2.Label {
            Layout.minimumWidth: Kirigami.Units.gridUnit * 4
            horizontalAlignment: Text.AlignRight
            text: wheels.values[1].toLocaleString(Qt.locale(), "f", wheels.decimals) + " " + wheels.unit
            font.features: { "tnum": 1 }
        }
        QQC2.Label {
            text: i18nc("@label the rear axle of the car", "Rear")
            opacity: 0.7
        }
        QQC2.Label {
            Layout.minimumWidth: Kirigami.Units.gridUnit * 4
            horizontalAlignment: Text.AlignRight
            text: wheels.values[2].toLocaleString(Qt.locale(), "f", wheels.decimals) + " " + wheels.unit
            font.features: { "tnum": 1 }
        }
        QQC2.Label {
            Layout.minimumWidth: Kirigami.Units.gridUnit * 4
            horizontalAlignment: Text.AlignRight
            text: wheels.values[3].toLocaleString(Qt.locale(), "f", wheels.decimals) + " " + wheels.unit
            font.features: { "tnum": 1 }
        }
    }

    function show(data: var): void {
        lap = data;
        open();
    }

    // i18n: %1 the lap's number, %2 the car, %3 the track
    title: lap.lapNumber !== undefined ? i18n("Lap %1 · %2 · %3", lap.lapNumber, lap.car, lap.track) : ""
    standardButtons: Kirigami.Dialog.Close
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing

    Kirigami.FormLayout {
        QQC2.Label {
            Kirigami.FormData.label: i18n("Lap time:")
            text: dialog.lap.lapTime !== undefined ? dialog.formatLapTime(dialog.lap.lapTime) : ""
            font.bold: true
            font.features: { "tnum": 1 }
        }

        QQC2.Label {
            Kirigami.FormData.label: i18n("Counted:")
            visible: dialog.lap.valid !== null && dialog.lap.valid !== undefined
            text: dialog.lap.valid ? i18n("Yes, a valid lap")
                                   : i18n("No: the game did not count it (track limits or a penalty), so it is no best lap")
            color: dialog.lap.valid ? Contrast.readable(Kirigami.Theme.positiveTextColor, Kirigami.Theme.backgroundColor)
                                    : Contrast.readable(Kirigami.Theme.negativeTextColor, Kirigami.Theme.backgroundColor)
            wrapMode: Text.Wrap
            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
        }

        QQC2.Label {
            Kirigami.FormData.label: i18n("Sectors:")
            visible: (dialog.lap.sectorTimes ?? []).length > 0
            // i18n: the sectors' own times, "S1 38.402 · S2 41.117 · S3 23.691"
            text: (dialog.lap.sectorTimes ?? []).map((sector, index) => i18nc("@item a sector's time", "S%1 %2", index + 1,
                                                                               dialog.formatSector(sector))).join(" · ")
            font.features: { "tnum": 1 }
        }

        QQC2.Label {
            Kirigami.FormData.label: i18n("Session:")
            text: (dialog.lap.session ?? "") + " · " + (dialog.lap.finishedAt ? Qt.formatDateTime(dialog.lap.finishedAt, Qt.locale(), Locale.ShortFormat) : "")
        }

        QQC2.Label {
            Kirigami.FormData.label: i18n("Top speed:")
            text: i18n("%1 km/h", Math.round(dialog.lap.maxKmh ?? 0))
        }

        QQC2.Label {
            Kirigami.FormData.label: i18n("Fuel:")
            // 0 is a session without fuel consumption, nothing a lap of refuelling.
            text: dialog.lap.fuelUsed ? i18n("%1 l", dialog.lap.fuelUsed.toLocaleString(Qt.locale(), "f", 2))
                                      : i18n("not known (refuelled, or no consumption in this session)")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18n("Tyres and brakes, as on the car seen from above")
        }

        WheelGrid {
            Kirigami.FormData.label: i18n("Tyre temperature, mean over the lap:")
            values: dialog.lap.tyreTemperatures ?? [0, 0, 0, 0]
            unit: "°C"
        }

        WheelGrid {
            Kirigami.FormData.label: i18n("Tyre pressure, mean over the lap:")
            values: dialog.lap.tyrePressures ?? [0, 0, 0, 0]
            decimals: 1
            unit: "psi"
        }

        WheelGrid {
            Kirigami.FormData.label: i18n("Brake temperature, the hottest:")
            values: dialog.lap.brakeTemperatures ?? [0, 0, 0, 0]
            unit: "°C"
        }
    }
}
