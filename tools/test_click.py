#!/usr/bin/env python3
import gi
import time
import os
print(f"DEBUG: AT_SPI_BUS_ADDRESS is: {os.environ.get('AT_SPI_BUS_ADDRESS')}")
# Begging GNOME to give us the accessibility bindings
gi.require_version('Atspi', '2.0')
from gi.repository import Atspi

print("Summoning the AT-SPI registry via GObject Introspection...")

# You actually have to initialize the AT-SPI loop in gi, 
# otherwise it just screams into a local void instead of the D-Bus void.
Atspi.init()

target_x = 500
target_y = 500

print(f"Injecting raw GenerateMouseEvent at X:{target_x}, Y:{target_y}")

# b1p = Button 1 Press
Atspi.generate_mouse_event(target_x, target_y, "b1p")

# The mandatory micro-nap so the D-Bus queue doesn't choke
time.sleep(0.05)

# b1r = Button 1 Release
Atspi.generate_mouse_event(target_x, target_y, "b1r")

# Clean up before we leave
Atspi.exit()

print("Payload delivered. Check your C++ terminal to see if the wiretap caught it.")

