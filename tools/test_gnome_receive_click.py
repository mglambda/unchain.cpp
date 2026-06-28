#!/usr/bin/env python3
import gi
import sys
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk, Gdk

def on_global_click(widget, event):
    # This catches clicks ANYWHERE in the window. 
    print("\n[🚨] MISSILE IMPACT DETECTED!")
    print(f"     Window Relative -> X: {event.x:.2f}, Y: {event.y:.2f}")
    print(f"     Screen Absolute -> X: {event.x_root:.2f}, Y: {event.y_root:.2f}")
    print(f"     Button Code     -> {event.button}")
    
    # Return False so the event continues bubbling down to the actual buttons
    return False 

def on_button_press(widget, event):
    print("[🎯] Target button took a direct hit. No cap.")
    return False 

def on_destroy(window):
    Gtk.main_quit()

def main():
    print("Spinning up the GTK target dummy (Wide Net Edition)...")
    
    window = Gtk.Window(title="Wayland Unchained Target")
    window.set_default_size(800, 600)
    window.connect("destroy", on_destroy)
    
    # --- THE RADAR DISH ---
    # We must explicitly tell GTK we want to intercept pointer events at the window level
    window.add_events(Gdk.EventMask.BUTTON_PRESS_MASK)
    window.connect("button-press-event", on_global_click)

    box = Gtk.Box(halign=Gtk.Align.CENTER, valign=Gtk.Align.CENTER, orientation=Gtk.Orientation.VERTICAL, spacing=10)
    window.add(box)

    button = Gtk.Button(label="CLICK ME I DARE YOU")
    button.connect("button-press-event", on_button_press)
    box.pack_start(button, True, True, 0)
    
    decoy_button = Gtk.Button(label="USELESS DECOY")
    decoy_button.connect("clicked", lambda w: print("[🤡] You clicked the decoy."))
    box.pack_start(decoy_button, True, True, 0)

    max_button = Gtk.Button(label="MAXIMIZE (Embrace the void)")
    max_button.connect("clicked", lambda w: window.maximize())
    box.pack_start(max_button, True, True, 0)

    window.show_all()
    print("Target is live. Maximize it, tab to the main button, and fire.")
    Gtk.main()

if __name__ == "__main__":
    main()

