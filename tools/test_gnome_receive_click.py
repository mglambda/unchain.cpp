#!/usr/bin/env python3
import gi
import sys

gi.require_version('Gtk', '3.0')
from gi.repository import Gtk, Gdk

def on_button_press(widget, event):
    # event.x / event.y = Coordinates relative to the top-left of the window
    # event.x_root / event.y_root = Coordinates relative to the entire screen
    print("\n[🎯] BOOM! Click registered.")
    print(f"     Window Relative -> X: {event.x:.2f}, Y: {event.y:.2f}")
    print(f"     Screen Absolute -> X: {event.x_root:.2f}, Y: {event.y_root:.2f}")
    print(f"     Button Code     -> {event.button}")
    
    # Return False so the button still visually clicks and does its normal GTK animation
    return False 

def on_destroy(window):
    Gtk.main_quit()

def main():
    print("Spinning up the GTK target dummy...")
    
    window = Gtk.Window(title="Wayland Unchained Target")
    window.set_default_size(400, 300)
    window.connect("destroy", on_destroy)

    # Create a layout box so the button isn't the size of the entire window
    box = Gtk.Box(halign=Gtk.Align.CENTER, valign=Gtk.Align.CENTER)
    window.add(box)

    button = Gtk.Button(label="CLICK ME I DARE YOU")
    # We use button-press-event instead of 'clicked' because 'clicked' 
    # abstracts away the raw X/Y hardware coordinates.
    button.connect("button-press-event", on_button_press)

# The original target
    box.pack_start(button, True, True, 10)
    
    # The decoy button for tabbing
    decoy_button = Gtk.Button(label="USELESS DECOY")
    decoy_button.connect("clicked", lambda w: print("You clicked the decoy. Big L."))
    box.pack_start(decoy_button, True, True, 10)

    # --- THE DIAGNOSTIC RESIZERS ---
    
    max_button = Gtk.Button(label="MAXIMIZE (Embrace the void)")
    # lambda w: window.maximize() directly calls the GTK window manager hint
    max_button.connect("clicked", lambda w: window.maximize())
    box.pack_start(max_button, True, True, 10)

    restore_button = Gtk.Button(label="UNMAXIMIZE (Back to the tiny box)")
    restore_button.connect("clicked", lambda w: window.unmaximize())
    box.pack_start(restore_button, True, True, 10)
    


    window.show_all()
    
    print("Target is live. Tab to it with Orca and fire the missile.")
    Gtk.main()

if __name__ == "__main__":
    main()
