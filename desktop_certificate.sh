#!/usr/bin/bash
echo "Setting up RDP."

mkdir -p ~/.config/gnome-remote-desktop
cd ~/.config/gnome-remote-desktop

openssl req -new -newkey rsa:4096 -days 365 -nodes -x509 \
  -subj "/C=DE/ST=Brandenburg/L=Potsdam/O=Doomed/CN=localhost" \
  -keyout tls.key -out tls.crt

grdctl rdp set-tls-key ~/.config/gnome-remote-desktop/tls.key
grdctl rdp set-tls-cert ~/.config/gnome-remote-desktop/tls.crt

# The -p flag prints the prompt directly.
read -p "Enter your fake RDP username: " rdp_user

# The -s flag is the "secret" utility you were crying about. 
# It stops the terminal from echoing your keystrokes.
read -s -p "Enter your meaningless RDP password: " rdp_pass

# Because -s swallows the Enter key, we have to manually print a newline 
# or your terminal will look like absolute trash.
echo ""

# Injecting the variables into the GNOME void. 
# We use quotes so bash doesn't completely choke if you put spaces in your password.
grdctl rdp set-credentials "$rdp_user" "$rdp_pass"

echo "W. Credentials updated. The portal gatekeeper is satisfied."


