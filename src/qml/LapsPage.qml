// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import net.kurokyuu.istar
import net.kurokyuu.wheelstar

/// The laps of Assetto Corsa and Assetto Corsa Competizione for one car on one track, latest first, the best valid one
/// marked: one row each, and a dialog with the details.
Kirigami.ScrollablePage {
    id: page

    /// The car and track the list shows ("car@track"); empty for the one driven last.
    property string combination: ""

    /// Every car and track driven, the one driven last first.
    readonly property var combinations: {
        const seen = [];

        for (const lap of Wheelstar.statistics.laps) {
            if (!seen.some(entry => entry.key === lap.combination)) {
                seen.push({ key: lap.combination, car: lap.car, track: lap.track, game: lap.game,
                            label: i18nc("@item car on a track", "%1 · %2", lap.car, lap.track) });
            }
        }

        return seen;
    }
    readonly property var current: combinations.find(entry => entry.key === combination) ?? combinations[0] ?? null
    readonly property var shown: current === null ? [] : Wheelstar.statistics.laps.filter(lap => lap.combination === current.key)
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

    /// The widths of the columns, shared by the headings and the rows so they line up.
    readonly property real sectorsWidth: Kirigami.Units.gridUnit * 12
    readonly property real fuelWidth: Kirigami.Units.gridUnit * 4
    readonly property real timeWidth: Kirigami.Units.gridUnit * 5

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
                Layout.bottomMargin: 0
                spacing: Kirigami.Units.largeSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 3
                        text: page.current ? i18nc("@title car on a track", "%1 · %2", page.current.car, page.current.track) : ""
                        elide: Text.ElideRight
                    }

                    QQC2.Label {
                        Layout.fillWidth: true
                        // i18n: %1 the number of laps, %2 the game, %3 the best lap's time, %4 its number
                        text: page.current === null ? ""
                              : page.best ? i18np("%2 · %1 lap · best lap %3 (lap %4)", "%2 · %1 laps · best lap %3 (lap %4)", list.count,
                                                  page.current.game, page.formatLapTime(page.best.lapTime), page.best.lapNumber)
                                          : i18np("%2 · %1 lap · no valid lap yet", "%2 · %1 laps · no valid lap yet", list.count,
                                                  page.current.game)
                        opacity: 0.7
                        elide: Text.ElideRight
                    }
                }

                QQC2.ComboBox {
                    visible: page.combinations.length > 1
                    textRole: "label"
                    valueRole: "key"
                    model: page.combinations
                    onActivated: page.combination = currentValue
                }
            }

            // The column headings, at the rows' widths.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing

                QQC2.Label {
                    Layout.fillWidth: true
                    text: i18nc("@title:column", "Lap")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
                QQC2.Label {
                    Layout.preferredWidth: page.sectorsWidth
                    horizontalAlignment: Text.AlignRight
                    text: i18nc("@title:column the sectors' own times, in seconds", "Sectors (s)")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
                QQC2.Label {
                    Layout.preferredWidth: page.fuelWidth
                    horizontalAlignment: Text.AlignRight
                    text: i18nc("@title:column fuel used in the lap", "Fuel")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
                QQC2.Label {
                    Layout.preferredWidth: page.timeWidth
                    horizontalAlignment: Text.AlignRight
                    text: i18nc("@title:column", "Lap time")
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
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
            readonly property bool invalid: modelData.valid === false

            width: ListView.view.width
            Accessible.name: [lapText.text, whenText.text, timeText.text].join(", ")
            onClicked: details.show(modelData)

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    QQC2.Label {
                        id: lapText

                        Layout.fillWidth: true
                        // i18n: %1 the lap's number, %2 the session type
                        text: i18n("Lap %1 · %2", item.modelData.lapNumber, item.modelData.session)
                        font.bold: item.isBest
                        elide: Text.ElideRight
                    }

                    QQC2.Label {
                        id: whenText

                        Layout.fillWidth: true
                        text: {
                            const when = Qt.formatDateTime(item.modelData.finishedAt, Qt.locale(), Locale.ShortFormat);

                            if (item.isBest) {
                                return i18nc("@info the lap's date, and that it is the fastest valid one", "%1 · best lap", when);
                            }

                            return item.invalid ? i18nc("@info the lap's date, and that the game did not count it", "%1 · invalid (track limits or penalty)", when)
                                                : when;
                        }
                        color: item.invalid ? Contrast.readable(Kirigami.Theme.negativeTextColor, Kirigami.Theme.backgroundColor)
                                            : item.isBest ? Contrast.readable(Kirigami.Theme.positiveTextColor, Kirigami.Theme.backgroundColor) : Kirigami.Theme.textColor
                        opacity: item.invalid || item.isBest ? 1 : 0.7
                        elide: Text.ElideRight
                    }
                }

                QQC2.Label {
                    Layout.preferredWidth: page.sectorsWidth
                    horizontalAlignment: Text.AlignRight
                    // Sectors only where the game's are known (ACC).
                    text: item.modelData.sectorTimes.length > 0 ? item.modelData.sectorTimes.map(sector => page.formatSector(sector)).join("  ") : "–"
                    opacity: 0.7
                    font.features: { "tnum": 1 }
                }

                QQC2.Label {
                    Layout.preferredWidth: page.fuelWidth
                    horizontalAlignment: Text.AlignRight
                    // Nothing is a lap with refuelling, 0 a session without consumption: neither says anything.
                    text: item.modelData.fuelUsed ? i18n("%1 l", item.modelData.fuelUsed.toLocaleString(Qt.locale(), "f", 2)) : "–"
                    font.features: { "tnum": 1 }
                }

                QQC2.Label {
                    id: timeText

                    Layout.preferredWidth: page.timeWidth
                    horizontalAlignment: Text.AlignRight
                    text: page.formatLapTime(item.modelData.lapTime)
                    font.bold: item.isBest
                    font.strikeout: item.invalid
                    font.features: { "tnum": 1 }
                    color: item.isBest ? Contrast.readable(Kirigami.Theme.positiveTextColor, Kirigami.Theme.backgroundColor) : Kirigami.Theme.textColor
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

    LapDialog {
        id: details

        formatLapTime: page.formatLapTime
        formatSector: page.formatSector
    }
}
