#!/usr/bin/bash
# Install remote desktop packages
sudo pacman -S xdg-desktop-portal-gnome gnome-remote-desktop

# 1. Force the actual daemon to wake up and stay awake in your user session
systemctl --user enable --now gnome-remote-desktop.service

# 2. Shove the gsettings toggle to 'true' directly
gsettings set org.gnome.desktop.remote-desktop.rdp enable true

# 3. If gsettings acts brand new, use GNOME's dedicated CLI tool to enforce it
grdctl rdp enable
