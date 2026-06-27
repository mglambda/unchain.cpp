#!/usr/bin/bash

# --- Configuration ---
# 1. Dynamically get the directory where this script is located
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMMAND_PATH="$SCRIPT_DIR/simulate_click_focus.py"

# 2. Define the trigger hotkey
# Note: Do not bind this to super as some desktops (gnome) will shift focus to the activity bar, making you click on it instead of your target
HOTKEY="<Primary><Alt>c"

# 3. Define a unique ID path for the new shortcut
KEY_PATH="/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/custom_wayland_unchained/"
# ---------------------

# Fetch the current list of custom shortcuts
CURRENT_LIST=$(gsettings get org.gnome.settings-daemon.plugins.media-keys custom-keybindings)

# Safely append our new path to the array
if [ "$CURRENT_LIST" = "@as []" ] || [ "$CURRENT_LIST" = "[]" ]; then
    NEW_LIST="['$KEY_PATH']"
else
    NEW_LIST="${CURRENT_LIST%]*}, '$KEY_PATH']"
fi

# Write the new list back to the OS
gsettings set org.gnome.settings-daemon.plugins.media-keys custom-keybindings "$NEW_LIST"

# Load the actual payload
gsettings set org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:"$KEY_PATH" name 'Wayland Unchained Missile'
gsettings set org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:"$KEY_PATH" command "$COMMAND_PATH"

# Bind the trigger
gsettings set org.gnome.settings-daemon.plugins.media-keys.custom-keybinding:"$KEY_PATH" binding "$HOTKEY"

echo "Weapon armed. $HOTKEY is hot."

