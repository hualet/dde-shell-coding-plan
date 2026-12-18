// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: LGPL-3.0-or-later

import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Qt.labs.platform 1.1 as LP
import org.deepin.ds 1.0
import org.deepin.ds.dock 1.0
import org.deepin.dtk 1.0

AppletItem {
    id: root
    objectName: "coding plan applet"

    readonly property bool useColumnLayout: Panel.position % 2
    readonly property bool useClassicTaskbarLayout: Panel.itemAlignment === Dock.LeftAlignment
    readonly property int dockSize: Panel.rootObject.dockSize || 48
    readonly property var quotaSnapshots: Applet.quota ? Applet.quota.snapshots : []
    // Plans turned off in the settings dialog ("显示 Plan") leave the
    // taskbar; the popup follows the same filter.
    readonly property var taskbarSnapshots: quotaSnapshots.filter(function (s) { return s.visible !== false })
    readonly property int visibleRingCount: taskbarSnapshots.length
    readonly property bool isDarkTheme: DTK.themeType === ApplicationHelper.DarkType

    property int dockOrder: useClassicTaskbarLayout ? 21 : 10

    // Plain JS colors (DTK Palette.normal/normalDark are group objects, not colors).
    readonly property color ringTextColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.9)
    readonly property color ringTrackColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.12)
    readonly property color errorRingColor: "#ef4444"

    // Popup palette. Neutrals follow the theme; the tone colors of a meter
    // are the ring's, so a plan reads the same on the taskbar and in the popup.
    readonly property int popupWidth: 360
    readonly property color textPrimary: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(0, 0, 0, 0.88)
    readonly property color textSecondary: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(0, 0, 0, 0.58)
    readonly property color textMuted: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.45) : Qt.rgba(0, 0, 0, 0.40)
    readonly property color cardColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(0, 0, 0, 0.035)
    readonly property color cardBorderColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(0, 0, 0, 0.04)
    readonly property color trackColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.08)
    readonly property color hoverColor: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.07)
    readonly property color errorTextColor: root.isDarkTheme ? "#ff7b72" : "#d63732"
    // Some sources answer instantly; keep the busy state visible briefly so
    // a click always shows that it did something.
    property bool refreshHold: false
    readonly property bool refreshBusy: refreshHold || (Applet.quota ? Applet.quota.refreshing : false)

    readonly property real ringSize: dockSize * 2 / 3
    readonly property real ringsExtent: visibleRingCount * ringSize + (visibleRingCount - 1) * 4 + 16

    implicitWidth: useColumnLayout ? dockSize : Math.max(dockSize, ringsExtent)
    implicitHeight: useColumnLayout ? Math.max(dockSize, ringsExtent) : dockSize

    function severityColor(severity) {
        if (severity === "normal")
            return "#28c76f"
        if (severity === "warning")
            return "#f5a623"
        if (severity === "critical")
            return "#e5484d"
        return "#8b949e"
    }

    // Inner ring uses a slightly lighter shade of each severity color so the
    // two rings are distinguishable when both are visible.
    function severityColorInner(severity) {
        if (severity === "normal")
            return "#5dd896"
        if (severity === "warning")
            return "#fac06a"
        if (severity === "critical")
            return "#f07a80"
        return "#aeb6c2"
    }

    // Circular brand icons processed from LobeHub Icons (package/icons/<id>.png).
    readonly property var providerIcons: ({
        "codex": "icons/codex.png",
        "claude": "icons/claude.png",
        "kimi-code": "icons/kimi-code.png",
        "grok": "icons/grok.png",
        "antigravity": "icons/antigravity.png",
        "glm-coding": "icons/glm-coding.png",
        "minimax": "icons/minimax.png"
    })

    function providerIconUrl(snapshot) {
        if (snapshot && root.providerIcons[snapshot.providerId])
            return Qt.resolvedUrl(root.providerIcons[snapshot.providerId])
        return ""
    }

    // Fallback ring letters when a provider has no icon asset. Letters that
    // would collide by name: Claude ("C" like Codex) shows its maker's initial;
    // Grok ("G" like GLM Coding) shows xAI's; Antigravity ("A" like Claude)
    // shows "Y" (from agy).
    readonly property var providerInitials: ({ "claude": "A", "grok": "X", "antigravity": "Y" })

    function providerInitial(snapshot) {
        if (snapshot && root.providerInitials[snapshot.providerId])
            return root.providerInitials[snapshot.providerId]
        const name = snapshot ? snapshot.providerName : ""
        if (!name || name.length === 0)
            return "?"
        return name.charAt(0).toUpperCase()
    }

    function providerConfig(providerId) {
        const items = Applet.quota ? Applet.quota.providers : []
        for (let index = 0; index < items.length; ++index) {
            if (items[index].id === providerId)
                return items[index]
        }
        return {}
    }

    // Tone of a remaining ratio (0..1); a negative one is no reading.
    function toneFor(ratio) {
        if (ratio === undefined || ratio === null || ratio < 0)
            return "error"
        if (ratio < 0.10)
            return "critical"
        if (ratio <= 0.30)
            return "warning"
        return "normal"
    }

    function fiveHourSeverity(snapshot) {
        return root.toneFor(snapshot ? snapshot.fiveHourRemainingRatio : -1)
    }

    // A meter figure stays in the primary tone until there is something to
    // act on; the darker shades keep it readable on a light popup.
    function toneTextColor(tone) {
        if (tone === "warning")
            return root.isDarkTheme ? "#ffc06a" : "#a35a00"
        if (tone === "critical")
            return root.isDarkTheme ? "#ff8a90" : "#cf2f35"
        return root.textPrimary
    }

    // Far end of a meter fill, so the pill has some depth.
    function severityShade(severity) {
        if (severity === "normal")
            return "#1ea55c"
        if (severity === "warning")
            return "#e08f12"
        if (severity === "critical")
            return "#cf3a40"
        return "#7a828c"
    }

    // Some vendors report a text balance instead of a ratio.
    function hasReading(ratio, balanceText) {
        return (ratio !== undefined && ratio !== null && ratio >= 0)
            || (balanceText !== undefined && balanceText !== null && balanceText.length > 0)
    }

    function ratioText(ratio, balanceText) {
        if (ratio !== undefined && ratio !== null && ratio >= 0)
            return Math.round(Math.max(0, Math.min(1, ratio)) * 100) + "%"
        if (balanceText !== undefined && balanceText !== null && balanceText.length > 0)
            return balanceText
        return qsTr("N/A")
    }

    function quotaPercent(snapshot) {
        return snapshot ? root.ratioText(snapshot.remainingRatio, snapshot.balanceText) : qsTr("N/A")
    }

    function fiveHourQuotaPercent(snapshot) {
        return snapshot ? root.ratioText(snapshot.fiveHourRemainingRatio, snapshot.fiveHourBalanceText) : qsTr("N/A")
    }

    // Line icons below are path data from lucide (https://lucide.dev), which
    // asks for these notices to travel with the icons:
    //
    // ISC License
    //
    // Copyright (c) 2026 Lucide Icons and Contributors
    //
    // Permission to use, copy, modify, and/or distribute this software for any
    // purpose with or without fee is hereby granted, provided that the above
    // copyright notice and this permission notice appear in all copies.
    //
    // THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
    // WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
    // MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
    // ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
    // WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
    // ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
    // OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
    //
    // "close" (x), "console" (external-link) and "warning" (alert-triangle)
    // are derived from the Feather project and carry its notice as well:
    //
    // The MIT License (MIT)
    //
    // Copyright (c) 2013-present Cole Bemis
    //
    // Permission is hereby granted, free of charge, to any person obtaining a
    // copy of this software and associated documentation files (the
    // "Software"), to deal in the Software without restriction, including
    // without limitation the rights to use, copy, modify, merge, publish,
    // distribute, sublicense, and/or sell copies of the Software, and to
    // permit persons to whom the Software is furnished to do so, subject to
    // the following conditions:
    //
    // The above copyright notice and this permission notice shall be included
    // in all copies or substantial portions of the Software.
    //
    // THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
    // OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
    // MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
    // NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
    // LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
    // OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
    // WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
    readonly property var iconPaths: ({
        "refresh": [
            "M3 12a9 9 0 0 1 9-9 9.75 9.75 0 0 1 6.74 2.74L21 8",
            "M21 3v5h-5",
            "M21 12a9 9 0 0 1-9 9 9.75 9.75 0 0 1-6.74-2.74L3 16",
            "M8 16H3v5"
        ],
        "settings": [
            "M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.08a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2z",
            "M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0z"
        ],
        "close": [
            "M18 6 6 18",
            "m6 6 12 12"
        ],
        "console": [
            "M15 3h6v6",
            "M10 14 21 3",
            "M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"
        ],
        "warning": [
            "m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3",
            "M12 9v4",
            "M12 17h.01"
        ]
    })

    function lineIconSvg(kind, color) {
        const digit = function (value) {
            return Math.round(value * 255).toString(16).padStart(2, "0")
        }
        const paths = root.iconPaths[kind] || []
        const body = paths.map(function (path) { return '<path d="' + path + '"/>' }).join("")
        return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#'
            + digit(color.r) + digit(color.g) + digit(color.b)
            + '" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">' + body + "</svg>"
    }

    function refreshAll() {
        if (Applet.quota) {
            root.refreshHold = true
            refreshHoldTimer.restart()
            Applet.quota.refreshAll()
        }
    }

    Timer {
        id: refreshHoldTimer
        interval: 600
        onTriggered: root.refreshHold = false
    }

    function formatTime(value, withSeconds) {
        if (!value)
            return ""
        const date = new Date(value)
        if (isNaN(date.getTime()))
            return ""
        const time = withSeconds ? "HH:mm:ss" : "HH:mm"
        return date.toDateString() === new Date().toDateString()
            ? Qt.formatDateTime(date, time)
            : Qt.formatDateTime(date, "MM-dd " + time)
    }

    // When a quota window resets, local time; "" when the vendor reports none
    // (Claude Desktop's samples and untouched Antigravity pools carry none).
    function resetText(resetAt) {
        const reset = root.formatTime(resetAt, false)
        return reset.length > 0 ? qsTr("resets at %1").arg(reset) : ""
    }

    function isErrorStatus(snapshot) {
        if (!snapshot)
            return false
        return ["auth_error", "rate_limited", "unsupported", "parse_error", "network_error"]
            .indexOf(snapshot.status) >= 0
    }

    // Cards stay lean: plan name plus update time; entries that cannot be
    // refreshed show a one-line "Cannot update" reason instead.
    function cardStatusText(snapshot) {
        if (!snapshot)
            return ""
        if (snapshot.refreshing)
            return qsTr("Refreshing…")
        if (root.isErrorStatus(snapshot)) {
            const reason = snapshot.message && snapshot.message.length > 0
                ? snapshot.message
                : qsTr("Failed to read")
            return qsTr("Cannot update: %1").arg(reason)
        }
        const updated = root.formatTime(snapshot.updatedAt, false)
        return updated.length > 0 ? qsTr("Updated at %1").arg(updated) : ""
    }

    // ---------------------------------------------------------------------
    // Popup building blocks
    // ---------------------------------------------------------------------

    // Monochrome line icon on lucide's 24-unit grid. Inlined SVG rather than
    // a theme icon, so every action shares one stroke and the popup palette.
    component LineIcon: Image {
        id: lineIcon

        property string kind: "close"
        property color color: root.textSecondary
        property real size: 16

        // Image has no writable implicit size: sized by hand, or by a layout
        // through the preferred hints.
        width: lineIcon.size
        height: lineIcon.size
        Layout.preferredWidth: lineIcon.size
        Layout.preferredHeight: lineIcon.size
        // Rasterized at 4x and scaled down, crisp at any device pixel ratio.
        sourceSize: Qt.size(lineIcon.size * 4, lineIcon.size * 4)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        // SVG reads "#rrggbbaa", so the alpha travels as opacity instead.
        opacity: color.a
        source: "data:image/svg+xml;base64," + Qt.btoa(root.lineIconSvg(kind, color))
    }

    // Icon-only action: a line icon on a round hover plate.
    component IconAction: Item {
        id: button

        property string kind

        signal clicked

        implicitWidth: 28
        implicitHeight: 28
        Accessible.role: Accessible.Button

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: root.hoverColor
            visible: buttonMouseArea.containsMouse && button.enabled
        }

        LineIcon {
            anchors.centerIn: parent
            kind: button.kind
            color: !button.enabled ? root.textMuted
                : (buttonMouseArea.containsMouse ? root.textPrimary : root.textSecondary)
        }

        MouseArea {
            id: buttonMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    // Quiet outlined pill, for the popup's one text action.
    component PillButton: Item {
        id: pill

        property string text

        signal clicked

        implicitWidth: pillText.implicitWidth + 28
        implicitHeight: 26
        Accessible.role: Accessible.Button
        Accessible.name: pill.text

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: pillMouseArea.containsMouse ? root.hoverColor : "transparent"
            border.width: 1
            border.color: root.textMuted
        }

        Text {
            id: pillText

            anchors.centerIn: parent
            text: pill.text
            font.pixelSize: 12
            color: root.textPrimary
        }

        MouseArea {
            id: pillMouseArea

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: pill.clicked()
        }
    }

    // Circular brand icon; falls back to a letter like the taskbar ring does.
    component ProviderBadge: Item {
        id: badge

        property var snapshot

        Image {
            id: badgeIcon

            anchors.fill: parent
            source: root.providerIconUrl(badge.snapshot)
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
            visible: status === Image.Ready
        }

        Text {
            anchors.centerIn: parent
            visible: badgeIcon.status !== Image.Ready
            text: root.providerInitial(badge.snapshot)
            font.pixelSize: Math.max(9, badge.width * 0.5)
            font.bold: true
            color: root.textSecondary
        }
    }

    // Slim pill bar: a quiet track under a gradient fill from the tone color
    // to its shade. QML gradients only run top to bottom, so the fill is
    // drawn upright and rotated flat.
    component PillBar: Item {
        id: bar

        property real ratio: 0
        property color tone: "#8b949e"
        property color shade: "#7a828c"

        implicitHeight: 6

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: root.trackColor
        }

        Rectangle {
            // A sliver of quota still shows as a dot.
            width: bar.height
            height: bar.ratio > 0 ? Math.max(bar.height, bar.width * bar.ratio) : 0
            x: 0
            y: bar.height
            radius: width / 2
            transformOrigin: Item.TopLeft
            rotation: -90

            Behavior on height {
                NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
            }

            gradient: Gradient {
                GradientStop { position: 0; color: bar.tone }
                GradientStop { position: 1; color: bar.shade }
            }
        }
    }

    // One quota window: the remaining figure next to the window name and its
    // reset time, over a slim pill bar in the tone color the ring uses.
    component PlanMeter: ColumnLayout {
        id: meter

        property real ratio: -1
        property string figure: qsTr("N/A")
        property string windowName
        property string resetText

        readonly property string tone: root.toneFor(ratio)

        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                // A fixed column, so both window names start at the same x.
                Layout.alignment: Qt.AlignBaseline
                Layout.preferredWidth: 56
                text: meter.figure
                font.pixelSize: 20
                font.weight: Font.DemiBold
                color: root.toneTextColor(meter.tone)
                elide: Text.ElideRight
            }

            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                text: meter.windowName
                font.pixelSize: 12
                color: root.textSecondary
                elide: Text.ElideRight
            }

            Text {
                Layout.alignment: Qt.AlignBaseline
                text: meter.resetText
                font.pixelSize: 11
                color: root.textMuted
            }
        }

        PillBar {
            Layout.fillWidth: true
            ratio: meter.ratio > 0 ? Math.min(1, meter.ratio) : 0
            tone: root.severityColor(meter.tone)
            shade: root.severityShade(meter.tone)
        }
    }

    // One plan: the brand icon in a left gutter, the name and actions above
    // one meter per quota window, then a single status line.
    component PlanCard: Control {
        id: card

        property var snapshot: ({})

        readonly property bool failed: root.isErrorStatus(snapshot) && !(snapshot && snapshot.refreshing)

        topPadding: 12
        bottomPadding: 11
        leftPadding: 12 + providerBadge.width + 12
        rightPadding: 10

        background: Rectangle {
            radius: 12
            color: root.cardColor
            border.width: 1
            // A plan that cannot be read gets an edge in the error tone.
            border.color: card.failed ? Qt.alpha(root.errorTextColor, 0.32) : root.cardBorderColor
        }

        contentItem: ColumnLayout {
            id: cardContent

            spacing: 0

            RowLayout {
                id: cardHeader

                Layout.fillWidth: true
                spacing: 0

                Text {
                    // A long label gives way first; the name follows if needed.
                    Layout.maximumWidth: Math.min(implicitWidth, cardContent.width * 0.6)
                    text: card.snapshot.providerName || ""
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: root.textPrimary
                    elide: Text.ElideRight
                }

                Text {
                    visible: !!(card.snapshot.label && card.snapshot.label.length > 0)
                    Layout.maximumWidth: cardContent.width * 0.4
                    text: " · " + (card.snapshot.label || "")
                    font.pixelSize: 13
                    color: root.textSecondary
                    elide: Text.ElideRight
                }

                Item {
                    Layout.fillWidth: true
                }

                IconAction {
                    kind: "console"
                    Accessible.name: qsTr("Open usage console")

                    onClicked: {
                        if (Applet.quota && card.snapshot.providerId)
                            Applet.quota.openConsole(card.snapshot.providerId)
                    }
                }

                IconAction {
                    visible: card.snapshot.source === "manual"
                    kind: "close"
                    Accessible.name: qsTr("Remove account")

                    onClicked: {
                        if (Applet.quota && card.snapshot.entryId)
                            Applet.quota.removeAccount(card.snapshot.entryId)
                    }
                }
            }

            PlanMeter {
                Layout.fillWidth: true
                Layout.topMargin: 10
                visible: root.hasReading(card.snapshot.fiveHourRemainingRatio, card.snapshot.fiveHourBalanceText)
                ratio: card.snapshot.fiveHourRemainingRatio !== undefined ? card.snapshot.fiveHourRemainingRatio : -1
                figure: root.fiveHourQuotaPercent(card.snapshot)
                windowName: qsTr("5-hour quota")
                resetText: root.resetText(card.snapshot.fiveHourResetAt)
            }

            PlanMeter {
                Layout.fillWidth: true
                Layout.topMargin: 10
                visible: root.hasReading(card.snapshot.remainingRatio, card.snapshot.balanceText)
                ratio: card.snapshot.remainingRatio !== undefined ? card.snapshot.remainingRatio : -1
                figure: root.quotaPercent(card.snapshot)
                windowName: qsTr("Weekly quota")
                resetText: root.resetText(card.snapshot.weeklyResetAt)
            }

            // Cards stay lean below the meters: update time, or for entries
            // that cannot be refreshed a one-line reason.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                visible: cardStatus.text.length > 0
                spacing: 5

                LineIcon {
                    visible: card.failed
                    size: 13
                    kind: "warning"
                    color: root.errorTextColor
                }

                Text {
                    id: cardStatus

                    Layout.fillWidth: true
                    text: root.cardStatusText(card.snapshot)
                    font.pixelSize: 11
                    color: card.failed ? root.errorTextColor : root.textMuted
                    elide: Text.ElideRight
                }
            }
        }

        ProviderBadge {
            id: providerBadge

            x: 12
            y: card.topPadding + (cardHeader.height - height) / 2
            width: 22
            height: 22
            snapshot: card.snapshot
            // A plan that cannot be read steps back.
            opacity: card.failed ? 0.45 : 1
        }
    }

    // Centered note with the one action that resolves it.
    component EmptyState: ColumnLayout {
        id: emptyState

        property string message
        property bool decorated: true

        Layout.topMargin: 16
        Layout.bottomMargin: 8
        spacing: 10

        DciIcon {
            // The applet's own icon, installed by this package.
            Layout.alignment: Qt.AlignHCenter
            visible: emptyState.decorated
            name: "dde-shell-coding-plan"
            sourceSize: Qt.size(56, 56)
        }

        Text {
            Layout.fillWidth: true
            text: emptyState.message
            font.pixelSize: 12
            color: root.textSecondary
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        PillButton {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 4
            text: qsTr("Settings")

            onClicked: {
                if (Applet.showSettings)
                    Applet.showSettings()
            }
        }
    }

    // Everything the click panel shows: a header with the refresh and
    // settings actions, then one card per visible plan or a note when there
    // is none.
    component PopupContent: Control {
        id: popupContent

        implicitWidth: root.popupWidth
        leftPadding: 16
        rightPadding: 16
        topPadding: 14
        bottomPadding: 14

        contentItem: Flickable {
            id: flick

            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: column.implicitHeight
            implicitHeight: column.implicitHeight

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: column

                width: flick.width
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 2
                    spacing: 2

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            // Fill, so the row stretches and keeps the actions right.
                            Layout.fillWidth: true
                            text: qsTr("Coding Plan")
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: root.textPrimary
                        }

                        Text {
                            readonly property string lastRefresh: Applet.quota
                                ? root.formatTime(Applet.quota.lastRefreshAt, true) : ""

                            // When the round finished, so a click that changes
                            // no number still shows that it did something.
                            text: root.refreshBusy ? qsTr("Refreshing…")
                                : (lastRefresh.length > 0 ? qsTr("Last refresh %1").arg(lastRefresh) : "")
                            visible: text.length > 0
                            font.pixelSize: 11
                            color: root.textMuted
                        }
                    }

                    IconAction {
                        kind: "refresh"
                        enabled: !root.refreshBusy
                        Accessible.name: qsTr("Refresh All")

                        // Spins for as long as the round runs.
                        NumberAnimation on rotation {
                            running: root.refreshBusy && DTK.hasAnimation
                            from: 0
                            to: 360
                            duration: 900
                            loops: Animation.Infinite
                        }

                        onClicked: root.refreshAll()
                    }

                    IconAction {
                        kind: "settings"
                        Accessible.name: qsTr("Settings")

                        onClicked: {
                            if (Applet.showSettings)
                                Applet.showSettings()
                        }
                    }
                }

                // Count-driven model so snapshot updates edit cards in place
                // instead of tearing down and rebuilding every card (and
                // replaying PillBar animations) on each provider reply.
                Repeater {
                    model: root.visibleRingCount

                    PlanCard {
                        Layout.fillWidth: true
                        snapshot: root.taskbarSnapshots[index] || ({})
                    }
                }

                EmptyState {
                    Layout.fillWidth: true
                    visible: root.quotaSnapshots.length === 0
                    message: qsTr("No logged-in coding CLI detected (Codex / Claude / Kimi / GLM). Add an account in Settings.")
                }

                EmptyState {
                    Layout.fillWidth: true
                    decorated: false
                    visible: root.quotaSnapshots.length > 0 && root.taskbarSnapshots.length === 0
                    message: qsTr("All plans are switched off. Turn them on in Settings.")
                }
            }
        }
    }

    PanelToolTip {
        id: toolTip
        text: Applet.quota ? Applet.quota.tooltipText : ""
        toolTipX: DockPanelPositioner.x
        toolTipY: DockPanelPositioner.y
    }

    HoverHandler {
        onHoveredChanged: {
            if (hovered && !popup.popupVisible && toolTip.text.length > 0) {
                const point = root.mapToItem(null, root.width / 2, root.height / 2)
                toolTip.DockPanelPositioner.bounding = Qt.rect(point.x, point.y, toolTip.width, toolTip.height)
                toolTip.open()
            } else {
                toolTip.close()
            }
        }
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.ReleaseWithinBounds

        onTapped: {
            if (popup.popupVisible) {
                popup.close()
            } else {
                Panel.requestClosePopup()
                popup.open()
            }
            toolTip.close()
        }
    }

    // Main settings entry: right-click the taskbar item.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        preventStealing: true

        onClicked: function (mouse) {
            if (popup.popupVisible)
                popup.close()
            toolTip.close()
            settingsMenuLoader.active = true
            settingsMenuLoader.item.open()
            mouse.accepted = true
        }

        onPressed: function (mouse) {
            mouse.accepted = true
        }
    }

    Loader {
        id: settingsMenuLoader
        active: false

        sourceComponent: LP.Menu {
            LP.MenuItem {
                text: qsTr("Settings")

                onTriggered: {
                    if (Applet.showSettings)
                        Applet.showSettings()
                }
            }
        }
    }

    // In horizontal dock mode the rings sit side by side; in vertical (left/
    // right) dock mode they stack so they don't overflow the narrow column.
    Repeater {
        model: root.visibleRingCount

        Canvas {
            id: ring
            width: root.ringSize
            height: root.ringSize
            // Stack vertically in column layout, lay out horizontally otherwise.
            x: root.useColumnLayout
                ? (parent.width - width) / 2
                : (parent.width - root.ringsExtent) / 2 + index * (root.ringSize + 4)
            y: root.useColumnLayout
                ? (parent.height - root.ringsExtent) / 2 + index * (root.ringSize + 4)
                : (parent.height - height) / 2
            readonly property var snapshot: root.taskbarSnapshots[index]
            readonly property real ringWidth: Math.max(2.2, Math.min(3.2, width * 0.095))
            readonly property real ringGap: 1
            readonly property real iconSize: Math.max(10, width - 2 * (ringWidth * 2 + ringGap + 0.5))

            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if (!snapshot)
                    return
                const center = width / 2
                const ringWidth = ring.ringWidth
                const ringGap = ring.ringGap
                const outerRadius = center - ringWidth / 2
                const innerRadius = center - ringWidth - ringGap - ringWidth / 2
                const isError = snapshot.severity === "error"

                const weeklyRaw = snapshot.remainingRatio
                const weeklyRatio = (weeklyRaw !== undefined && weeklyRaw !== null && weeklyRaw >= 0)
                    ? Math.max(0, Math.min(1, weeklyRaw))
                    : 0

                const fiveHourRaw = snapshot.fiveHourRemainingRatio
                const fiveHourValid = (fiveHourRaw !== undefined && fiveHourRaw !== null && fiveHourRaw >= 0)
                const fiveHourRatio = fiveHourValid ? Math.max(0, Math.min(1, fiveHourRaw)) : 0

                function clampRaw(v) {
                    return (v !== undefined && v !== null && v >= 0) ? Math.max(0, Math.min(1, v)) : -1
                }

                ctx.lineWidth = ringWidth
                ctx.strokeStyle = root.ringTrackColor
                ctx.beginPath()
                ctx.arc(center, center, outerRadius, 0, Math.PI * 2)
                ctx.stroke()

                ctx.lineWidth = ringWidth
                ctx.strokeStyle = root.ringTrackColor
                ctx.beginPath()
                ctx.arc(center, center, innerRadius, 0, Math.PI * 2)
                ctx.stroke()

                if (isError) {
                    ctx.lineWidth = ringWidth
                    ctx.strokeStyle = root.errorRingColor
                    ctx.beginPath()
                    ctx.arc(center, center, outerRadius, 0, Math.PI * 2)
                    ctx.stroke()

                    ctx.lineWidth = ringWidth
                    ctx.strokeStyle = root.errorRingColor
                    ctx.beginPath()
                    ctx.arc(center, center, innerRadius, 0, Math.PI * 2)
                    ctx.stroke()
                } else {
                    const outerSeverity = clampRaw(weeklyRaw) < 0
                        ? "error"
                        : (clampRaw(weeklyRaw) < 0.10 ? "critical"
                            : (clampRaw(weeklyRaw) <= 0.30 ? "warning" : "normal"))
                    ctx.lineWidth = ringWidth
                    ctx.strokeStyle = root.severityColor(outerSeverity)
                    ctx.beginPath()
                    ctx.arc(center, center, outerRadius, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * weeklyRatio)
                    ctx.stroke()

                    if (fiveHourValid) {
                        ctx.lineWidth = ringWidth
                        ctx.strokeStyle = root.severityColorInner(root.fiveHourSeverity(snapshot))
                        ctx.beginPath()
                        ctx.arc(center, center, innerRadius, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * fiveHourRatio)
                        ctx.stroke()
                    }
                }
            }

            Connections {
                target: Applet.quota
                function onSnapshotsChanged() {
                    ring.requestPaint()
                }
            }

            Connections {
                target: root
                function onIsDarkThemeChanged() {
                    ring.requestPaint()
                }
            }

            Image {
                id: providerIcon
                anchors.centerIn: parent
                width: ring.iconSize
                height: ring.iconSize
                source: root.providerIconUrl(parent.snapshot)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                visible: status === Image.Ready
            }

            Text {
                anchors.centerIn: parent
                visible: providerIcon.status !== Image.Ready
                text: root.providerInitial(parent.snapshot)
                font.pixelSize: Math.max(9, parent.width * 0.35)
                font.bold: true
                color: root.ringTextColor
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: root.visibleRingCount === 0
        text: "+"
        font.pixelSize: 20
        color: root.ringTextColor
    }

    PanelPopup {
        id: popup
        // A long plan list scrolls inside instead of running off the screen.
        readonly property real maxHeight: {
            const screenHeight = Screen.height > 0 ? Screen.height : 800
            return Math.max(240, screenHeight - root.dockSize - 32)
        }

        width: popupContent.implicitWidth
        height: Math.min(popupContent.implicitHeight, maxHeight)
        popupX: DockPanelPositioner.x
        popupY: DockPanelPositioner.y

        Component.onCompleted: {
            DockPanelPositioner.bounding = Qt.binding(function () {
                const point = root.mapToItem(null, root.width / 2, root.height / 2)
                return Qt.rect(point.x, point.y, popup.width, popup.height)
            })
        }

        PopupContent {
            id: popupContent
            width: popup.width
            height: popup.height
        }
    }

}
