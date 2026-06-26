#!/usr/bin/bash
dbus-monitor --address "unix:path=/run/user/1000/at-spi/bus" "interface='org.a11y.atspi.DeviceEventController'"
