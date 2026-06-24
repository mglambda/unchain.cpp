#!/usr/bin/bash

busctl --user monitor org.freedesktop.portal.Desktop
journalctl --user -f -u xdg-desktop-portal.service -u xdg-desktop-portal-gnome.service
