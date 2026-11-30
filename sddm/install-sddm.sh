#!/usr/bin/env bash
# Safe, atomic migration from `ly` to `sddm` with the `quickshell-lock` theme
# and hardware battery charge-limit permissions for group `wheel`.
# Does NOT restart the display manager so the active Hyprland session is untouched.
set -euo pipefail

USER_NAME="oarabile"
USER_HOME="/home/${USER_NAME}"
SRC_THEME="${USER_HOME}/Projects/dtheme/sddm/quickshell-lock"
DST_THEME="/usr/share/sddm/themes/quickshell-lock"
SYNC_DIR="/var/lib/sddm-quickshell"

echo "==> [1/6] Installing sddm package (before touching ly)..."
pacman -S --needed --noconfirm sddm

echo "==> [2/6] Installing quickshell-lock SDDM theme and sync directory..."
install -d -m 0755 "$DST_THEME"
install -m 0644 "${SRC_THEME}/metadata.desktop" "${DST_THEME}/metadata.desktop"
install -m 0644 "${SRC_THEME}/Main.qml" "${DST_THEME}/Main.qml"
install -m 0644 "${SRC_THEME}/theme.conf" "${DST_THEME}/theme.conf"

install -d -m 2775 -o root -g wheel "$SYNC_DIR"
ln -sfn "${SYNC_DIR}/theme.conf" "${DST_THEME}/theme.conf.user"

# Make Win11Concept-Light cursor available system-wide for SDDM greeter
if [[ -d "${USER_HOME}/.local/share/icons/Win11Concept-Light" && ! -e /usr/share/icons/Win11Concept-Light ]]; then
    cp -a "${USER_HOME}/.local/share/icons/Win11Concept-Light" /usr/share/icons/Win11Concept-Light
    chmod -R a+rX /usr/share/icons/Win11Concept-Light
fi

echo "==> [3/6] Writing /etc/sddm.conf.d/10-quickshell.conf and initial state..."
install -d -m 0755 /etc/sddm.conf.d
cat > /etc/sddm.conf.d/10-quickshell.conf <<'EOF'
[Theme]
Current=quickshell-lock
CursorTheme=Win11Concept-Light
CursorSize=32

[General]
DisplayServer=x11
Numlock=none

[X11]
EnableHiDPI=true

[Users]
RememberLastUser=true
RememberLastSession=true
EOF

# Pre-seed last user & Hyprland session so the very first boot defaults cleanly
if id -u sddm >/dev/null 2>&1; then
    install -d -m 0750 -o sddm -g sddm /var/lib/sddm
    if [[ ! -f /var/lib/sddm/state.conf ]]; then
        cat > /var/lib/sddm/state.conf <<EOF
[Last]
User=${USER_NAME}
Session=/usr/share/wayland-sessions/hyprland.desktop
EOF
        chown sddm:sddm /var/lib/sddm/state.conf
        chmod 0644 /var/lib/sddm/state.conf
    fi
fi

echo "==> [4/6] Configuring Acer battery 80% health_mode write access for group wheel..."
cat > /etc/tmpfiles.d/acer-battery-limit.conf <<'EOF'
z /sys/bus/wmi/drivers/acer-wmi-battery/health_mode 0664 root wheel -
EOF
cat > /etc/udev/rules.d/90-acer-battery-limit.rules <<'EOF'
ACTION=="add", SUBSYSTEM=="wmi", DRIVER=="acer-wmi-battery", RUN+="/usr/bin/chgrp wheel /sys/bus/wmi/drivers/acer-wmi-battery/health_mode", RUN+="/usr/bin/chmod 0664 /sys/bus/wmi/drivers/acer-wmi-battery/health_mode"
EOF
if [[ -e /sys/bus/wmi/drivers/acer-wmi-battery/health_mode ]]; then
    chgrp wheel /sys/bus/wmi/drivers/acer-wmi-battery/health_mode
    chmod 0664 /sys/bus/wmi/drivers/acer-wmi-battery/health_mode
fi

echo "==> [5/6] Disabling and removing ly..."
systemctl disable ly@tty2.service 2>/dev/null || true
rm -f /etc/systemd/system/multi-user.target.wants/ly@*.service
if pacman -Qi ly >/dev/null 2>&1; then
    pacman -Rns --noconfirm ly
fi
rm -rf /etc/ly

echo "==> [6/7] Syncing active wallpaper and dtheme palette into ${SYNC_DIR}..."
ACTIVE_WP="$(sudo -u "${USER_NAME}" env WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-1}" XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u "${USER_NAME}")}" awww query 2>/dev/null | sed -n 's/.*image: //p' | head -n1 || true)"
if [[ -n "$ACTIVE_WP" && -r "$ACTIVE_WP" ]]; then
    sudo -u "${USER_NAME}" "${USER_HOME}/.local/bin/dtheme" sync-sddm "$ACTIVE_WP" || true
else
    sudo -u "${USER_NAME}" "${USER_HOME}/.local/bin/dtheme" sync-sddm || true
fi

echo "==> [7/7] Unmasking display-manager.service and enabling sddm.service..."
if [[ -L /etc/systemd/system/display-manager.service && "$(readlink /etc/systemd/system/display-manager.service)" == "/dev/null" ]]; then
    rm -f /etc/systemd/system/display-manager.service
fi
systemctl daemon-reload
systemctl enable sddm.service

echo "==> Verification:"
echo "display-manager -> $(readlink -f /etc/systemd/system/display-manager.service)"
echo "sddm enabled:      $(systemctl is-enabled sddm.service)"
echo "ly installed:      $(pacman -Qi ly >/dev/null 2>&1 && echo YES || echo NO)"
echo "sddm theme files:  $(ls -1 "${DST_THEME}" | tr '\n' ' ')"
echo "sddm sync files:   $(ls -1 "${SYNC_DIR}" | tr '\n' ' ')"
echo "battery limit rw:  $(ls -l /sys/bus/wmi/drivers/acer-wmi-battery/health_mode 2>/dev/null || echo n/a)"
echo ""
echo "Done! Your active Hyprland session was not disturbed."
echo "Preview SDDM theme anytime with:"
echo "  sddm-greeter-qt6 --test-mode --theme /usr/share/sddm/themes/quickshell-lock"
