#!/usr/bin/env python3
import gi
import time
import sys

gi.require_version('Atspi', '2.0')
from gi.repository import Atspi

LOG_FILE = "/tmp/missile.log"

def log(msg):
    with open(LOG_FILE, "a") as f:
        f.write(msg + "\n")

def find_deepest_focused_node(node):
    if not node:
        return None
        
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        found = find_deepest_focused_node(child)
        if found:
            return found
            
    if node.get_state_set().contains(Atspi.StateType.FOCUSED):
        return node
        
    return None

def main():
    with open(LOG_FILE, "w") as f:
        f.write("--- MISSILE LAUNCHED ---\n")
        
    log("Taking a 3-second nap. Go focus your stupid GTK window.")
    
    # 3... 2... 1...
    time.sleep(3)
    
    Atspi.init()
    desktop = Atspi.get_desktop(0)
    if not desktop:
        log("Massive L. Cannot even find the desktop.")
        sys.exit(1)

    log(f"Scanning {desktop.get_child_count()} garbage apps on this desktop...")
    
    target_node = None
    
    for i in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(i)
        if not app:
            continue
            
        app_name = app.get_name()
        log(f"Checking app: {app_name}")
        
        # Blacklist all the GNOME shell UI components
        if app_name in ["gnome-shell", "Main stage"]:
            log(" -> Ignored (Compositor trash)")
            continue
            
        # Stop caring about ACTIVE. Just look for the FOCUSED button.
        focused = find_deepest_focused_node(app)
        if focused:
            target_node = focused
            log(f" -> WINNER. Found focused node inside {app_name}")
            break

    if not target_node:
        log("Absolute radio silence. Everything is broken and life is meaningless.")
        Atspi.exit()
        sys.exit(1)

    log(f"Target acquired: '{target_node.get_name()}' | Role: {target_node.get_role_name()}")

    component = target_node.get_component_iface()
    if not component:
        log("Target has no physical bounding box. RIP.")
        Atspi.exit()
        sys.exit(1)

    extents = component.get_extents(Atspi.CoordType.SCREEN)
    center_x = int(extents.x + (extents.width / 2))
    center_y = int(extents.y + (extents.height / 2))

    log(f"Coordinates locked at X:{center_x} Y:{center_y}.")

    Atspi.generate_mouse_event(center_x, center_y, "b1p")
    time.sleep(0.05)
    Atspi.generate_mouse_event(center_x, center_y, "b1r")

    log("Payload delivered. If it missed, blame Wayland.")
    Atspi.exit()

if __name__ == "__main__":
    main()
