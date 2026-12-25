// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Text {
    property real px: 15
    property bool strong: false
    font.family: Look.ui
    font.pixelSize: px * Look.k
    font.bold: strong
    color: Look.ink
    textFormat: Text.PlainText // titles come from book files
    elide: Text.ElideRight
}
