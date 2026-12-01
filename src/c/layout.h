#pragma once

#include <pebble.h>

// Positions and fonts for the stock WheelLog UI on the current platform.
typedef struct {
  int angle_start_deg;  // speed arc sweep
  int angle_end_deg;
  uint32_t font_large;  // resource IDs: speed digits
  uint32_t font_medium; // unit, battery/temperature, details screen
  uint32_t font_small;  // clock
  // Main screen
  GRect time;
  GRect wheel_disconnected_icon;
  GRect arc;
  GRect speed;
  GRect unit;
  GRect temperature_icon;
  GRect battery_icon;
  GRect temperature;
  GRect battery;
  // Details screen: title/value rows
  GRect ride_time_title, ride_time;
  GRect distance_title, distance;
  GRect top_speed_title, top_speed;
} Layout;

Layout layout_for(GRect bounds);
