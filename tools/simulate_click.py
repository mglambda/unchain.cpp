#!/usr/bin/env python3
import gi
import time
import sys

# Begging the OS for the AT-SPI bindings
gi.require_version('Atspi', '2.0')
from gi.repository import Atspi

def find_focused_node(node):
    """
    A brute-force, recursive depth-first search to find the focused element.
    It's not elegant, but it gets the job done and it's flat.
    """
    if not node:
        return None
        
    state = node.get_state_set()
    if state.contains(Atspi.StateType.FOCUSED):
        return node
        
    # Dig through the children like we're looking for loose change
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        found = find_focused_node(child)
        if found:
            return found
            
    return None

def main():
    print("Booting up the rogue AT-SPI client...")
    Atspi.init()

    desktop = Atspi.get_desktop(0)
    if not desktop:
        print("Massive L. Cannot even find the desktop.")
        sys.exit(1)

    print("Interrogating the active application...")
    active_app = None
    
    # We only care about the active app so we don't waste CPU cycles 
    # searching background windows that don't have focus anyway.
    for i in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(i)
        if app and app.get_state_set().contains(Atspi.StateType.ACTIVE):
            active_app = app
            break

    if not active_app:
        # Fallback: if the WM is being weird, just search the whole desktop
        active_app = desktop

    print("Hunting for the FOCUSED state...")
    target_node = find_focused_node(active_app)

    if not target_node:
        print("Radio silence. Nothing has focus. Try tabbing to something first.")
        Atspi.exit()
        sys.exit(1)

    print(f"Target acquired: {target_node.get_name()} | Role: {target_node.get_role_name()}")

    # Try to rip the geometry out of it
    component = target_node.get_component_iface()
    if not component:
        print("Target has no physical bounding box. It's a digital ghost.")
        Atspi.exit()
        sys.exit(1)

    # Grab the absolute screen coordinates
    # Atspi.CoordType.SCREEN is hardcoded to 0 in the enum
    extents = component.get_extents(Atspi.CoordType.SCREEN)

    # Math our way to the center 
    center_x = int(extents.x + (extents.width / 2))
    center_y = int(extents.y + (extents.height / 2))

    print(f"Coordinates locked at X:{center_x} Y:{center_y}. Firing the D-Bus payload...")

    # The legacy blast. 
    # This completely bypasses the Wayland checks in the modern Atspi.Device object.
    Atspi.generate_mouse_event(center_x, center_y, "b1p")
    time.sleep(0.05) # Micro-nap so the broker doesn't choke on the events
    Atspi.generate_mouse_event(center_x, center_y, "b1r")

    print("Payload delivered. Wayland-unchained should have caught it.")
    Atspi.exit()

if __name__ == "__main__":
    main()
