#include "layout.h"

#if defined(PBL_ROUND)

// Designed for chalk (180x180) and scaled for larger round displays.
#define S(v) ((v) * w / 180)

Layout layout_for(GRect bounds) {
  const int w = bounds.size.w;
  return (Layout){
    .angle_start_deg = 0,
    .angle_end_deg = 360,
#if PBL_DISPLAY_WIDTH > 180
    .font_large = RESOURCE_ID_FONT_SQUARE_70,
    .font_medium = RESOURCE_ID_FONT_SQUARE_25,
    .font_small = RESOURCE_ID_FONT_SQUARE_20,
#else
    .font_large = RESOURCE_ID_FONT_SQUARE_50,
    .font_medium = RESOURCE_ID_FONT_SQUARE_20,
    .font_small = RESOURCE_ID_FONT_SQUARE_15,
#endif
    .time = GRect(0, S(20), w, S(50)),
    .wheel_disconnected_icon = GRect(S(130), S(50), S(24), S(24)),
    .arc = bounds,
    .speed = GRect(0, S(30), w, S(50)),
    .unit = GRect(0, S(82), w, S(20)),
    .temperature_icon = GRect(S(45), S(133), S(32), S(16)),
    .battery_icon = GRect(S(103), S(132), S(30), S(14)),
    .temperature = GRect(S(20), S(105), S(72), S(20)),
    .battery = GRect(S(92), S(105), S(72), S(20)),
    .distance_title = GRect(0, S(26), w, S(22)),
    .distance = GRect(0, S(44), w, S(22)),
    .ride_time_title = GRect(0, S(70), w, S(22)),
    .ride_time = GRect(0, S(88), w, S(22)),
    .top_speed_title = GRect(0, S(114), w, S(22)),
    .top_speed = GRect(0, S(132), w, S(22)),
  };
}

#elif PBL_DISPLAY_WIDTH > 144

// emery (200x228)
Layout layout_for(GRect bounds) {
  const int w = bounds.size.w, h = bounds.size.h;
  return (Layout){
    .angle_start_deg = 235,
    .angle_end_deg = 485,
    .font_large = RESOURCE_ID_FONT_SQUARE_70,
    .font_medium = RESOURCE_ID_FONT_SQUARE_25,
    .font_small = RESOURCE_ID_FONT_SQUARE_20,
    .time = GRect(0, 0, w, 25),
    .wheel_disconnected_icon = GRect(w - 24, 5, 24, 24),
    .arc = GRect(10, 27, w - 20, w - 20),
    .speed = GRect(0, 60, w, 70),
    .unit = GRect(0, 130, w, 33),
    .temperature_icon = GRect(0, h - 53, w / 2, 20),
    .battery_icon = GRect(w / 2, h - 53, w / 2, 20),
    .temperature = GRect(0, h - 32, w / 2, 30),
    .battery = GRect(w / 2, h - 32, w / 2, 30),
    .ride_time_title = GRect(0, 18, w, 27),
    .ride_time = GRect(0, 43, w, 27),
    .distance_title = GRect(0, 88, w, 27),
    .distance = GRect(0, 113, w, 27),
    .top_speed_title = GRect(0, 158, w, 27),
    .top_speed = GRect(0, 183, w, 29),
  };
}

#else

// aplite, basalt, diorite, flint (144x168)
Layout layout_for(GRect bounds) {
  const int w = bounds.size.w, h = bounds.size.h;
  return (Layout){
    .angle_start_deg = 235,
    .angle_end_deg = 485,
    .font_large = RESOURCE_ID_FONT_SQUARE_50,
    .font_medium = RESOURCE_ID_FONT_SQUARE_20,
    .font_small = RESOURCE_ID_FONT_SQUARE_15,
    .time = GRect(0, 0, w, 20),
    .wheel_disconnected_icon = GRect(w - 24, 5, 24, 24),
    .arc = GRect(10, 22, w - 20, w - 20),
    .speed = GRect(0, 45, w, 50),
    .unit = GRect(0, 97, w, 23),
    .temperature_icon = GRect(0, h - 43, w / 2, 20),
    .battery_icon = GRect(w / 2, h - 43, w / 2, 20),
    .temperature = GRect(0, h - 25, w / 2, 25),
    .battery = GRect(w / 2, h - 25, w / 2, 25),
    .ride_time_title = GRect(0, 9, w, 22),
    .ride_time = GRect(0, 31, w, 22),
    .distance_title = GRect(0, 62, w, 22),
    .distance = GRect(0, 84, w, 22),
    .top_speed_title = GRect(0, 115, w, 22),
    .top_speed = GRect(0, 137, w, 23),
  };
}

#endif
