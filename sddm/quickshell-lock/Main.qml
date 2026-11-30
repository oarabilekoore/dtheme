import QtQuick
import QtQuick.Layouts
import QtQuick.Effects

// SDDM Qt6 Theme replicating ~/.config/quickshell/LockScreen.qml:
//   Stage 1 (Curtain): Full crisp wallpaper, upper-center bold clock & date,
//                      bottom-center cue. Click, swipe, or type any key to lift.
//   Stage 2 (Sign-In): Frosted blurred wallpaper, centered avatar & display name,
//                      Fluent bottom-accent password box with peek & submit arrow,
//                      session picker, and Windows-style bottom-right power menu.
FocusScope {
    id: root
    width: 1600
    height: 900
    focus: true

    // ---- Synced theme tokens from theme.conf / theme.conf.user (/var/lib/sddm-quickshell/theme.conf)
    function cfgStr(key, fallback) {
        if (typeof config !== "undefined" && config && config[key] !== undefined && String(config[key]).length > 0) {
            return String(config[key]);
        }
        return fallback;
    }

    function cfgInt(key, fallback) {
        if (typeof config !== "undefined" && config && config[key] !== undefined) {
            const n = parseInt(config[key]);
            if (!isNaN(n)) return n;
        }
        return fallback;
    }

    function alpha(c, a) {
        const col = Qt.color(c);
        return Qt.rgba(col.r, col.g, col.b, a);
    }

    function toFileUrl(p) {
        const s = String(p || "").trim();
        if (s.length === 0) return "";
        return s.startsWith("file://") ? s : ("file://" + s);
    }

    readonly property string fontFamily: cfgStr("fontFamily", "JetBrainsMono Nerd Font")
    readonly property int fontSize: 13
    readonly property int fontSizeSmall: 11
    readonly property int cornerRadius: cfgInt("cornerRadius", 0)

    readonly property color cBackground: cfgStr("colorBackground", "#050505")
    readonly property color cForeground: cfgStr("colorForeground", "#ededed")
    readonly property color cSurface: cfgStr("colorSurface", "#0a0a0a")
    readonly property color cOnSurface: cfgStr("colorOnSurface", "#fafafa")
    readonly property color cSurfaceVariant: cfgStr("colorSurfaceVariant", "#141414")
    readonly property color cOnSurfaceVariant: cfgStr("colorOnSurfaceVariant", "#a1a1aa")
    readonly property color cPrimary: cfgStr("colorPrimary", "#458e3b")
    readonly property color cOnPrimary: cfgStr("colorOnPrimary", "#fafafa")
    readonly property color cOutline: cfgStr("colorOutline", "#52525b")
    readonly property color cOutlineVariant: cfgStr("colorOutlineVariant", "#262626")
    readonly property color cError: cfgStr("colorError", "#d53903")
    readonly property color cWarning: cfgStr("colorWarning", "#e0a80d")

    readonly property string wallpaperUrl: toFileUrl(cfgStr("background", "/var/lib/sddm-quickshell/wallpaper"))
    readonly property string syncedAvatarUrl: toFileUrl(cfgStr("avatar", "/var/lib/sddm-quickshell/face"))

    // ---- Users & Sessions
    property var usersList: []
    property int currentUserIdx: 0
    property var sessionsList: []
    property int currentSessionIdx: 0

    readonly property var activeUserObj: (currentUserIdx >= 0 && currentUserIdx < usersList.length)
                                         ? usersList[currentUserIdx]
                                         : ({ name: (typeof userModel !== "undefined" && userModel && userModel.lastUser) ? userModel.lastUser : "oarabile", realName: "", icon: "" })
    readonly property string userName: activeUserObj.name || "oarabile"
    readonly property string displayName: {
        const rn = (activeUserObj.realName || "").trim();
        if (rn.length > 0) return rn;
        return userName.length > 0 ? (userName.charAt(0).toUpperCase() + userName.slice(1)) : "User";
    }
    readonly property string avatarUrl: {
        const ic = String(activeUserObj.icon || "").trim();
        if (ic.length > 0 && ic !== "face-plain" && !ic.endsWith("default.face.icon")) {
            return toFileUrl(ic);
        }
        return syncedAvatarUrl;
    }

    readonly property string activeSessionName: (currentSessionIdx >= 0 && currentSessionIdx < sessionsList.length)
                                                ? sessionsList[currentSessionIdx].name
                                                : "Hyprland"

    // ---- Interaction State (mirrors LockScreen.qml)
    property bool signInOpen: false
    property bool showPassword: false
    property bool powerMenuOpen: false
    property bool sessionMenuOpen: false
    property bool userMenuOpen: false
    property string confirmPowerAction: ""

    property string passwordText: ""
    property string statusMessage: ""
    property bool statusIsError: false
    property bool authenticating: false
    property bool capsLockOn: (typeof keyboard !== "undefined" && keyboard) ? !!keyboard.capsLock : false
    property int shakeNonce: 0
    property date now: new Date()

    function syncFocus() {
        if (root.signInOpen) passInput.forceActiveFocus();
        else curtainKeys.forceActiveFocus();
    }

    function openSignIn(initialChar) {
        if (!root.signInOpen) {
            root.signInOpen = true;
            root.powerMenuOpen = false;
            root.sessionMenuOpen = false;
            root.userMenuOpen = false;
            root.confirmPowerAction = "";
        }
        if (initialChar && initialChar.length > 0) {
            root.passwordText = root.passwordText + initialChar;
            root.statusIsError = false;
            root.statusMessage = "";
        }
        Qt.callLater(root.syncFocus);
        curtainIdleTimer.restart();
    }

    function returnToCurtain() {
        if (root.authenticating) return;
        root.signInOpen = false;
        root.showPassword = false;
        root.powerMenuOpen = false;
        root.sessionMenuOpen = false;
        root.userMenuOpen = false;
        root.confirmPowerAction = "";
        root.passwordText = "";
        root.statusMessage = "";
        root.statusIsError = false;
        curtainIdleTimer.stop();
        Qt.callLater(root.syncFocus);
    }

    function submitPassword() {
        if (root.authenticating) return;
        if (root.passwordText.length === 0) return;

        curtainIdleTimer.stop();
        root.powerMenuOpen = false;
        root.sessionMenuOpen = false;
        root.userMenuOpen = false;
        root.authenticating = true;
        root.statusMessage = "Welcome…";
        root.statusIsError = false;

        if (typeof sddm !== "undefined" && sddm) {
            sddm.login(root.userName, root.passwordText, root.currentSessionIdx);
        }
    }

    function triggerPowerAction(action) {
        if (action === "sleep") {
            root.powerMenuOpen = false;
            root.confirmPowerAction = "";
            if (typeof sddm !== "undefined" && sddm) sddm.suspend();
            return;
        }
        if (root.confirmPowerAction !== action) {
            root.confirmPowerAction = action;
            powerConfirmReset.restart();
            return;
        }
        root.powerMenuOpen = false;
        root.confirmPowerAction = "";
        powerConfirmReset.stop();
        if (typeof sddm !== "undefined" && sddm) {
            if (action === "reboot") sddm.reboot();
            else if (action === "poweroff") sddm.powerOff();
        }
    }

    // Hidden collectors to safely read SDDM's C++ QAbstractListModels into JS arrays
    Repeater {
        id: userCollector
        model: (typeof userModel !== "undefined") ? userModel : 0
        delegate: Item {
            Component.onCompleted: {
                const uName = (model && model.name) ? String(model.name) : "";
                const uReal = (model && model.realName) ? String(model.realName) : "";
                const uIcon = (model && model.icon) ? String(model.icon) : "";
                let arr = root.usersList.slice();
                arr[index] = { name: uName, realName: uReal, icon: uIcon };
                root.usersList = arr;
                if (typeof userModel !== "undefined" && userModel) {
                    if (index === userModel.lastIndex || (userModel.lastUser && uName === userModel.lastUser)) {
                        root.currentUserIdx = index;
                    }
                }
            }
        }
    }

    Repeater {
        id: sessionCollector
        model: (typeof sessionModel !== "undefined") ? sessionModel : 0
        delegate: Item {
            Component.onCompleted: {
                const sName = (model && model.name) ? String(model.name) : "";
                const sFile = (model && model.file) ? String(model.file) : "";
                let arr = root.sessionsList.slice();
                arr[index] = { name: sName, file: sFile };
                root.sessionsList = arr;
                if (typeof sessionModel !== "undefined" && sessionModel) {
                    if (sessionModel.lastIndex >= 0 && index === sessionModel.lastIndex) {
                        root.currentSessionIdx = index;
                    } else if (sessionModel.lastIndex < 0 && sName.toLowerCase() === "hyprland") {
                        root.currentSessionIdx = index;
                    }
                }
            }
        }
    }

    // SDDM authentication feedback
    Connections {
        target: (typeof sddm !== "undefined") ? sddm : null
        function onLoginSucceeded() {
            root.statusMessage = "Welcome…";
            root.statusIsError = false;
        }
        function onLoginFailed() {
            root.authenticating = false;
            root.passwordText = "";
            root.statusIsError = true;
            root.statusMessage = "The password is incorrect. Try again.";
            root.shakeNonce++;
            curtainIdleTimer.restart();
        }
        function onInformationMessage(message) {
            if (message && message.length > 0) {
                root.statusMessage = message;
            }
        }
    }

    Connections {
        target: (typeof keyboard !== "undefined") ? keyboard : null
        ignoreUnknownSignals: true
        function onCapsLockChanged() {
            root.capsLockOn = !!keyboard.capsLock;
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: true
        onTriggered: root.now = new Date()
    }

    Timer {
        id: curtainIdleTimer
        interval: 30000
        repeat: false
        onTriggered: {
            if (root.signInOpen && !root.authenticating && root.passwordText.length === 0
                && !root.powerMenuOpen && !root.sessionMenuOpen && !root.userMenuOpen) {
                root.returnToCurtain();
            }
        }
    }

    Timer {
        id: powerConfirmReset
        interval: 3500
        repeat: false
        onTriggered: root.confirmPowerAction = ""
    }

    Component.onCompleted: {
        fadeInAnim.start();
        Qt.callLater(root.syncFocus);
    }

    Item {
        id: container
        anchors.fill: parent
        opacity: 0

        NumberAnimation {
            id: fadeInAnim
            target: container
            property: "opacity"
            from: 0
            to: 1
            duration: 220
            easing.type: Easing.OutCubic
        }

        // ---- Wallpaper Layer (Crisp on Curtain -> Frosted Blur on Sign-In)
        Rectangle {
            anchors.fill: parent
            color: root.cBackground
        }

        Image {
            id: wpImage
            anchors.fill: parent
            source: root.wallpaperUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: false
            smooth: true
            visible: false
        }

        MultiEffect {
            anchors.fill: parent
            scale: root.signInOpen ? 1.06 : 1.0
            source: wpImage
            visible: wpImage.status === Image.Ready
            blurEnabled: true
            blurMax: 52
            blur: root.signInOpen ? 0.72 : 0.0
            brightness: root.signInOpen ? -0.18 : -0.04

            Behavior on blur { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
            Behavior on brightness { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
        }

        // Subtle vignette for crisp legibility on both light & dark wallpapers
        Rectangle {
            anchors.fill: parent
            opacity: root.signInOpen ? 1.0 : 0.65
            Behavior on opacity { NumberAnimation { duration: 260 } }
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, root.signInOpen ? 0.42 : 0.34) }
                GradientStop { position: 0.5; color: Qt.rgba(0, 0, 0, root.signInOpen ? 0.34 : 0.08) }
                GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, root.signInOpen ? 0.58 : 0.45) }
            }
        }

        // =============================================================
        // STAGE 1: WINDOWS 11 CURTAIN (Crisp wallpaper + Upper Clock)
        // =============================================================
        Item {
            id: curtainLayer
            anchors.fill: parent
            y: root.signInOpen ? -height * 0.22 : 0
            opacity: root.signInOpen ? 0.0 : 1.0
            visible: opacity > 0.01

            Behavior on y { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

            Item {
                id: curtainKeys
                focus: !root.signInOpen
                Keys.onPressed: (ev) => {
                    if (ev.key === Qt.Key_CapsLock || ev.key === Qt.Key_Shift
                        || ev.key === Qt.Key_Control || ev.key === Qt.Key_Alt || ev.key === Qt.Key_Meta) {
                        return;
                    }
                    const isPrintable = ev.text && ev.text.length === 1
                                        && ev.key !== Qt.Key_Return && ev.key !== Qt.Key_Enter
                                        && ev.key !== Qt.Key_Space && ev.key !== Qt.Key_Escape
                                        && ev.key !== Qt.Key_Tab && ev.key !== Qt.Key_Backspace;
                    root.openSignIn(isPrintable ? ev.text : "");
                    ev.accepted = true;
                }
            }

            MouseArea {
                anchors.fill: parent
                property real pressY: 0
                onPressed: (m) => { pressY = m.y; }
                onReleased: (m) => {
                    if (Math.abs(pressY - m.y) > 25 || Math.abs(pressY - m.y) < 12) {
                        root.openSignIn("");
                    }
                }
            }

            // Iconic Upper-Center Clock & Date (exact match to LockScreen.qml)
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round(parent.height * 0.14)
                spacing: 6

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Qt.formatTime(root.now, "HH:mm")
                    font.family: root.fontFamily
                    font.pixelSize: 108
                    font.bold: true
                    font.letterSpacing: -3
                    color: "#ffffff"
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.45)
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Qt.formatDate(root.now, "dddd, d MMMM")
                    font.family: root.fontFamily
                    font.pixelSize: 21
                    font.weight: Font.Medium
                    color: Qt.rgba(1, 1, 1, 0.92)
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.45)
                }
            }

            // Bottom-center subtle cue
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 32
                text: "Click or press any key to unlock"
                font.family: root.fontFamily
                font.pixelSize: 12
                color: Qt.rgba(1, 1, 1, 0.72)
                style: Text.Raised
                styleColor: Qt.rgba(0, 0, 0, 0.45)
            }
        }

        // =============================================================
        // STAGE 2: SIGN-IN SCREEN (Avatar + Fluent Input Box)
        // =============================================================
        Item {
            id: signInLayer
            anchors.fill: parent
            opacity: root.signInOpen ? 1.0 : 0.0
            scale: root.signInOpen ? 1.0 : 0.96
            visible: opacity > 0.01

            Behavior on opacity { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.powerMenuOpen = false;
                    root.sessionMenuOpen = false;
                    root.userMenuOpen = false;
                    root.confirmPowerAction = "";
                    passInput.forceActiveFocus();
                    curtainIdleTimer.restart();
                }
            }

            Column {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -18
                spacing: 16
                width: 320

                // User Avatar (exact match to LockScreen.qml)
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 128
                    height: 128
                    radius: root.cornerRadius
                    color: root.alpha(root.cSurface, 0.72)
                    border.width: 2
                    border.color: Qt.rgba(1, 1, 1, 0.22)
                    clip: true

                    Image {
                        id: avatarImg
                        anchors.fill: parent
                        source: root.avatarUrl
                        fillMode: Image.PreserveAspectCrop
                        visible: status === Image.Ready
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: avatarImg.status !== Image.Ready
                        text: "󰀄"
                        font.family: root.fontFamily
                        font.pixelSize: 58
                        color: Qt.rgba(1, 1, 1, 0.85)
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: root.usersList.length > 1
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: {
                            root.currentUserIdx = (root.currentUserIdx + 1) % root.usersList.length;
                            root.passwordText = "";
                            root.statusMessage = "";
                            root.statusIsError = false;
                            passInput.forceActiveFocus();
                        }
                    }
                }

                // Display Name
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.displayName
                    font.family: root.fontFamily
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                    color: "#ffffff"
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.45)
                }

                Item { width: 1; height: 4 }

                // Fluent Password Input Box (bottom accent bar + peek + submit)
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 304
                    height: 42

                    Rectangle {
                        id: inputBox
                        width: parent.width
                        height: parent.height
                        x: 0
                        radius: root.cornerRadius
                        color: root.alpha(root.cSurface, 0.88)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.16)
                        clip: true

                        SequentialAnimation {
                            id: shakeAnim
                            NumberAnimation { target: inputBox; property: "x"; to: -10; duration: 45; easing.type: Easing.InOutQuad }
                            NumberAnimation { target: inputBox; property: "x"; to: 10;  duration: 60; easing.type: Easing.InOutQuad }
                            NumberAnimation { target: inputBox; property: "x"; to: -7;  duration: 55; easing.type: Easing.InOutQuad }
                            NumberAnimation { target: inputBox; property: "x"; to: 5;   duration: 50; easing.type: Easing.InOutQuad }
                            NumberAnimation { target: inputBox; property: "x"; to: 0;   duration: 45; easing.type: Easing.OutQuad }
                        }

                        Connections {
                            target: root
                            function onShakeNonceChanged() {
                                shakeAnim.restart();
                                passInput.forceActiveFocus();
                            }
                        }

                        // Fluent bottom accent line
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: root.statusIsError ? root.cError
                                 : (passInput.activeFocus ? root.cPrimary : root.cOutline)
                            Behavior on color { ColorAnimation { duration: 120 } }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 4
                            anchors.bottomMargin: 2
                            spacing: 4

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    visible: passInput.text.length === 0
                                    text: root.authenticating ? "Signing in…" : "Password"
                                    font.family: root.fontFamily
                                    font.pixelSize: root.fontSize
                                    color: root.cOnSurfaceVariant
                                    elide: Text.ElideRight
                                }

                                TextInput {
                                    id: passInput
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    focus: root.signInOpen
                                    enabled: !root.authenticating
                                    echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                                    passwordCharacter: "•"
                                    passwordMaskDelay: 0
                                    color: root.cForeground
                                    selectionColor: root.cPrimary
                                    selectedTextColor: root.cOnPrimary
                                    font.family: root.fontFamily
                                    font.pixelSize: root.fontSize + 1
                                    clip: true
                                    text: root.passwordText

                                    onTextEdited: {
                                        root.passwordText = text;
                                        curtainIdleTimer.restart();
                                        if (root.statusIsError) {
                                            root.statusIsError = false;
                                            root.statusMessage = "";
                                        }
                                    }

                                    onAccepted: root.submitPassword()

                                    Keys.onPressed: (ev) => {
                                        curtainIdleTimer.restart();
                                        if (ev.key === Qt.Key_Escape) {
                                            if (root.powerMenuOpen || root.sessionMenuOpen || root.userMenuOpen) {
                                                root.powerMenuOpen = false;
                                                root.sessionMenuOpen = false;
                                                root.userMenuOpen = false;
                                                root.confirmPowerAction = "";
                                            } else if (root.passwordText.length > 0) {
                                                root.passwordText = "";
                                                root.statusMessage = "";
                                                root.statusIsError = false;
                                            } else {
                                                root.returnToCurtain();
                                            }
                                            ev.accepted = true;
                                        }
                                    }
                                }
                            }

                            // Show/Hide password peek button
                            Rectangle {
                                visible: root.passwordText.length > 0 && !root.authenticating
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                                radius: root.cornerRadius
                                color: eyeM.containsMouse ? root.alpha(root.cForeground, 0.10) : "transparent"

                                Text {
                                    anchors.centerIn: parent
                                    text: root.showPassword ? "󰈉" : "󰈈"
                                    font.family: root.fontFamily
                                    font.pixelSize: 14
                                    color: root.cOnSurfaceVariant
                                }
                                MouseArea {
                                    id: eyeM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onPressed: root.showPassword = true
                                    onReleased: { root.showPassword = false; passInput.forceActiveFocus(); }
                                    onCanceled: root.showPassword = false
                                }
                            }

                            // Submit arrow button
                            Rectangle {
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                radius: root.cornerRadius
                                color: (root.passwordText.length > 0 && !root.authenticating)
                                       ? (subM.containsMouse ? Qt.lighter(root.cPrimary, 1.12) : root.cPrimary)
                                       : (subM.containsMouse ? root.alpha(root.cForeground, 0.10) : "transparent")
                                Behavior on color { ColorAnimation { duration: 120 } }

                                Text {
                                    anchors.centerIn: parent
                                    text: root.authenticating ? "󰔟" : "󰁔"
                                    font.family: root.fontFamily
                                    font.pixelSize: 15
                                    font.bold: true
                                    color: (root.passwordText.length > 0 && !root.authenticating)
                                           ? root.cOnPrimary
                                           : root.cOnSurfaceVariant
                                }
                                MouseArea {
                                    id: subM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.submitPassword()
                                }
                            }
                        }
                    }
                }

                // Caps Lock + Error / Welcome Feedback
                Column {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 4
                    width: 304

                    Text {
                        visible: root.capsLockOn
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "󰪛  Caps Lock is on"
                        font.family: root.fontFamily
                        font.pixelSize: 11
                        font.bold: true
                        color: root.cWarning
                    }

                    Text {
                        visible: root.statusMessage.length > 0
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: root.statusMessage
                        font.family: root.fontFamily
                        font.pixelSize: root.fontSizeSmall
                        font.bold: root.statusIsError
                        color: root.statusIsError ? root.cError : "#ffffff"
                    }
                }
            }
        }

        // =============================================================
        // BOTTOM-LEFT SESSION PICKER (Visible on Sign-In)
        // =============================================================
        Item {
            visible: root.signInOpen && root.sessionsList.length > 0
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: 28
            anchors.bottomMargin: 24
            width: sessBtn.width
            height: sessBtn.height

            Rectangle {
                visible: root.sessionMenuOpen
                anchors.left: parent.left
                anchors.bottom: sessBtn.top
                anchors.bottomMargin: 8
                width: 220
                implicitHeight: smCol.implicitHeight + 12
                radius: root.cornerRadius
                color: root.alpha(root.cSurface, 0.94)
                border.width: 1
                border.color: root.cOutlineVariant

                ColumnLayout {
                    id: smCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 6
                    spacing: 2

                    Repeater {
                        model: root.sessionsList
                        delegate: Rectangle {
                            id: smItem
                            required property int index
                            required property var modelData
                            readonly property bool selected: root.currentSessionIdx === index
                            Layout.fillWidth: true
                            height: 32
                            radius: root.cornerRadius
                            color: selected ? root.alpha(root.cPrimary, 0.22)
                                 : (smM.containsMouse ? root.cSurfaceVariant : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8
                                Text {
                                    text: smItem.selected ? "󰄬" : "󰖲"
                                    font.family: root.fontFamily
                                    font.pixelSize: 13
                                    color: smItem.selected ? root.cPrimary : root.cOnSurfaceVariant
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: smItem.modelData ? smItem.modelData.name : ""
                                    elide: Text.ElideRight
                                    font.family: root.fontFamily
                                    font.pixelSize: root.fontSizeSmall
                                    font.bold: smItem.selected
                                    color: root.cForeground
                                }
                            }

                            MouseArea {
                                id: smM
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.currentSessionIdx = smItem.index;
                                    root.sessionMenuOpen = false;
                                    passInput.forceActiveFocus();
                                    curtainIdleTimer.restart();
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                id: sessBtn
                height: 36
                width: sessRow.implicitWidth + 20
                radius: root.cornerRadius
                color: root.sessionMenuOpen || sessBtnM.containsMouse
                       ? Qt.rgba(1, 1, 1, 0.18)
                       : Qt.rgba(0, 0, 0, 0.34)
                border.width: root.sessionMenuOpen ? 1 : 0
                border.color: Qt.rgba(1, 1, 1, 0.28)

                Row {
                    id: sessRow
                    anchors.centerIn: parent
                    spacing: 8
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "󰖲"
                        font.family: root.fontFamily
                        font.pixelSize: 14
                        color: "#ffffff"
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.activeSessionName
                        font.family: root.fontFamily
                        font.pixelSize: 11
                        color: Qt.rgba(1, 1, 1, 0.90)
                    }
                }

                MouseArea {
                    id: sessBtnM
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.sessionMenuOpen = !root.sessionMenuOpen;
                        root.powerMenuOpen = false;
                        root.confirmPowerAction = "";
                        curtainIdleTimer.restart();
                    }
                }
            }
        }

        // =============================================================
        // SHARED BOTTOM-RIGHT UTILITY STRIP (Mirrors LockScreen.qml)
        // =============================================================
        Item {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 28
            anchors.bottomMargin: 24
            width: utilRow.implicitWidth
            height: utilRow.implicitHeight

            // Upward Power Menu Popover (exact match to LockScreen.qml)
            Rectangle {
                visible: root.signInOpen && root.powerMenuOpen
                anchors.right: parent.right
                anchors.bottom: utilRow.top
                anchors.bottomMargin: 8
                width: 176
                implicitHeight: pmCol.implicitHeight + 12
                radius: root.cornerRadius
                color: root.alpha(root.cSurface, 0.94)
                border.width: 1
                border.color: root.cOutlineVariant

                ColumnLayout {
                    id: pmCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 6
                    spacing: 2

                    Repeater {
                        model: [
                            { id: "sleep",    glyph: "󰤄", label: "Sleep",     danger: false },
                            { id: "reboot",   glyph: "󰑐", label: "Restart",   danger: true  },
                            { id: "poweroff", glyph: "󰐥", label: "Shut down", danger: true  }
                        ]
                        delegate: Rectangle {
                            id: pmItem
                            required property var modelData
                            readonly property bool armed: root.confirmPowerAction === modelData.id
                            Layout.fillWidth: true
                            height: 34
                            radius: root.cornerRadius
                            color: armed ? root.cError
                                 : (pmM.containsMouse ? root.cSurfaceVariant : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10
                                Text {
                                    text: pmItem.modelData.glyph
                                    font.family: root.fontFamily
                                    font.pixelSize: 14
                                    color: pmItem.armed ? root.cOnPrimary
                                         : (pmItem.modelData.danger && pmM.containsMouse ? root.cError : root.cForeground)
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: pmItem.armed ? ("Confirm " + pmItem.modelData.label) : pmItem.modelData.label
                                    font.family: root.fontFamily
                                    font.pixelSize: root.fontSizeSmall
                                    font.bold: pmItem.armed
                                    color: pmItem.armed ? root.cOnPrimary : root.cForeground
                                }
                            }

                            MouseArea {
                                id: pmM
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.triggerPowerAction(pmItem.modelData.id)
                            }
                        }
                    }
                }
            }

            Row {
                id: utilRow
                spacing: 10

                // Keyboard layout pill (if multiple layouts exist)
                Rectangle {
                    visible: root.signInOpen && typeof keyboard !== "undefined" && keyboard && keyboard.layouts && keyboard.layouts.length > 1
                    height: 36
                    width: kbRow.implicitWidth + 18
                    radius: root.cornerRadius
                    color: kbM.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0, 0, 0, 0.34)

                    Row {
                        id: kbRow
                        anchors.centerIn: parent
                        spacing: 6
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "󰌌"
                            font.family: root.fontFamily
                            font.pixelSize: 14
                            color: "#ffffff"
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (typeof keyboard !== "undefined" && keyboard && keyboard.layouts && keyboard.layouts[keyboard.currentLayout])
                                  ? keyboard.layouts[keyboard.currentLayout].shortName.toUpperCase()
                                  : "US"
                            font.family: root.fontFamily
                            font.pixelSize: 11
                            font.bold: true
                            color: "#ffffff"
                        }
                    }

                    MouseArea {
                        id: kbM
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (typeof keyboard !== "undefined" && keyboard && keyboard.layouts.length > 1) {
                                keyboard.currentLayout = (keyboard.currentLayout + 1) % keyboard.layouts.length;
                            }
                            curtainIdleTimer.restart();
                        }
                    }
                }

                // Power Menu Icon Button (shown on Sign-In screen, mirrors LockScreen.qml)
                Rectangle {
                    visible: root.signInOpen
                    width: 36
                    height: 36
                    radius: root.cornerRadius
                    color: root.powerMenuOpen || pwrBtnM.containsMouse
                           ? Qt.rgba(1, 1, 1, 0.18)
                           : Qt.rgba(0, 0, 0, 0.34)
                    border.width: root.powerMenuOpen ? 1 : 0
                    border.color: Qt.rgba(1, 1, 1, 0.28)

                    Text {
                        anchors.centerIn: parent
                        text: "󰐥"
                        font.family: root.fontFamily
                        font.pixelSize: 16
                        color: "#ffffff"
                    }

                    MouseArea {
                        id: pwrBtnM
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.powerMenuOpen = !root.powerMenuOpen;
                            root.sessionMenuOpen = false;
                            root.confirmPowerAction = "";
                            curtainIdleTimer.restart();
                        }
                    }
                }
            }
        }
    }
}
