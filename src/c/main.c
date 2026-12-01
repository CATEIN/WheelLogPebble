// Stock WheelLog watch UI, built on the pebble-wheellog package.
// Up/Down: switch between the gauge and trip details. Select: horn.
// Long Select: open WheelLog on the phone.

#include <pebble.h>
#include <pebble-wheellog/wheellog.h>
#include "layout.h"

#define ANIMATION_INTERVAL_MS 30

typedef enum { ScreenGauge, ScreenDetails } Screen;

static Window *s_window;
static Layout s_layout;
static GFont s_font_large, s_font_medium, s_font_small;

static Layer *s_screen_layers[2];
static Layer *s_arc_layer;
static TextLayer *s_time_layer, *s_speed_layer, *s_unit_layer, *s_battery_layer, *s_temperature_layer;
static TextLayer *s_ride_time_title, *s_ride_time_layer;
static TextLayer *s_distance_title, *s_distance_layer;
static TextLayer *s_top_speed_title, *s_top_speed_layer;
static BitmapLayer *s_battery_icon_layer, *s_temperature_icon_layer, *s_wheel_icon_layer;
static GBitmap *s_battery_icon, *s_temperature_icon, *s_wheel_icon;
static uint32_t s_battery_icon_id, s_temperature_icon_id;

static char s_time_text[8], s_speed_text[4], s_battery_text[5], s_temperature_text[6];
static char s_ride_time_text[12], s_distance_text[16], s_top_speed_text[16];

// Speed arc (degrees). Thresholds colour the arc as speed approaches max.
static int s_arc_current_deg, s_arc_target_deg;
static int s_arc_green_deg, s_arc_yellow_deg, s_arc_orange_deg, s_arc_red_deg;
static AppTimer *s_arc_timer;

// Screen slide transition
static Screen s_displayed = ScreenGauge, s_incoming;
static bool s_transitioning;
static bool s_direction_up;
static AppTimer *s_transition_timer;

// ---------------------------------------------------------------- arc

static int speed_to_deg(int32_t kmh_x10, int32_t max_kmh) {
  const int sweep = s_layout.angle_end_deg - s_layout.angle_start_deg;
  int deg = s_layout.angle_start_deg + (int)((int64_t)kmh_x10 * sweep / (max_kmh * 10));
  if (deg < s_layout.angle_start_deg) return s_layout.angle_start_deg;
  if (deg > s_layout.angle_end_deg) return s_layout.angle_end_deg;
  return deg;
}

static void update_arc_thresholds(int32_t max_kmh) {
  const int32_t max = max_kmh * 10, half = max / 2, step = max / 12;
  s_arc_green_deg = speed_to_deg(half, max_kmh);
  s_arc_yellow_deg = speed_to_deg(half + step * 2, max_kmh);
  s_arc_orange_deg = speed_to_deg(half + step * 4, max_kmh);
  s_arc_red_deg = speed_to_deg(half + step * 5, max_kmh);
}

static void arc_step(void *unused) {
  s_arc_timer = NULL;
  const int diff = s_arc_target_deg - s_arc_current_deg;
  const int magnitude = diff < 0 ? -diff : diff;
  if (magnitude < 2) {
    s_arc_current_deg = s_arc_target_deg;
  } else {
    const int step = magnitude / 2 > 8 ? 8 : magnitude / 2;
    s_arc_current_deg += diff < 0 ? -step : step;
  }
  layer_mark_dirty(s_arc_layer);
}

static void arc_update_proc(Layer *layer, GContext *ctx) {
  const GRect outer = layer_get_bounds(layer);
  const GRect inner = grect_inset(outer, GEdgeInsets(4));
  const int32_t start = DEG_TO_TRIGANGLE(s_layout.angle_start_deg);
  const int32_t current = DEG_TO_TRIGANGLE(s_arc_current_deg);
  const int32_t end = DEG_TO_TRIGANGLE(s_layout.angle_end_deg);

  GColor color = COLOR_FALLBACK(GColorMediumSpringGreen, GColorWhite);
#ifdef PBL_COLOR
  if (s_arc_current_deg > s_arc_red_deg) color = GColorRed;
  else if (s_arc_current_deg > s_arc_orange_deg) color = GColorOrange;
  else if (s_arc_current_deg > s_arc_yellow_deg) color = GColorChromeYellow;
  else if (s_arc_current_deg > s_arc_green_deg) color = GColorSpringBud;
#endif
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_radial(ctx, outer, GOvalScaleModeFitCircle, 10, start, current);
  graphics_context_set_fill_color(ctx, GColorLightGray);
  graphics_fill_radial(ctx, inner, GOvalScaleModeFitCircle, 2, current, end);

  if (s_arc_current_deg != s_arc_target_deg && !s_arc_timer) {
    s_arc_timer = app_timer_register(ANIMATION_INTERVAL_MS, arc_step, NULL);
  }
}

// ---------------------------------------------------------------- data

static void set_icon(BitmapLayer *layer, GBitmap **bitmap, uint32_t *current_id, uint32_t id) {
  if (*current_id == id) return;
  gbitmap_destroy(*bitmap);
  *bitmap = gbitmap_create_with_resource(id);
  *current_id = id;
  bitmap_layer_set_bitmap(layer, *bitmap);
}

static uint32_t battery_icon_for(int32_t percent) {
  if (percent > 90) return RESOURCE_ID_IMAGE_BATTERY_100;
  if (percent > 80) return RESOURCE_ID_IMAGE_BATTERY_90;
  if (percent > 70) return RESOURCE_ID_IMAGE_BATTERY_80;
  if (percent > 60) return RESOURCE_ID_IMAGE_BATTERY_70;
  if (percent > 50) return RESOURCE_ID_IMAGE_BATTERY_60;
  if (percent > 40) return RESOURCE_ID_IMAGE_BATTERY_50;
  if (percent > 30) return RESOURCE_ID_IMAGE_BATTERY_40;
  if (percent > 20) return RESOURCE_ID_IMAGE_BATTERY_30;
  if (percent > 15) return RESOURCE_ID_IMAGE_BATTERY_20;
  return RESOURCE_ID_IMAGE_BATTERY_15;
}

static void show_data(const WheelLogData *d, uint32_t changed) {
  const bool mph = d->use_mph;
  const bool units = changed & WheelLogFieldUseMph;

  if (changed & WheelLogFieldMaxSpeed) {
    update_arc_thresholds(d->max_speed);
  }
  if (changed & (WheelLogFieldSpeed | WheelLogFieldMaxSpeed) || units) {
    if (d->valid & WheelLogFieldSpeed) {
      int shown = wheellog_to_display_units(d->speed, mph) / 10;
      shown = shown < 0 ? 0 : shown > 999 ? 999 : shown;
      snprintf(s_speed_text, sizeof(s_speed_text), "%02d", shown);
    } else {
      strcpy(s_speed_text, "--");
    }
    text_layer_set_text(s_speed_layer, s_speed_text);
    s_arc_target_deg = speed_to_deg(d->speed, d->max_speed);
    layer_mark_dirty(s_arc_layer);  // the update proc animates towards the target
  }
  if (units) {
    text_layer_set_text(s_unit_layer, wheellog_speed_unit(mph));
  }
  if (changed & WheelLogFieldBattery) {
    if (d->valid & WheelLogFieldBattery) {
      snprintf(s_battery_text, sizeof(s_battery_text), "%d%%", (int)d->battery);
    } else {
      strcpy(s_battery_text, "--");
    }
    text_layer_set_text(s_battery_layer, s_battery_text);
    set_icon(s_battery_icon_layer, &s_battery_icon, &s_battery_icon_id, battery_icon_for(d->battery));
  }
  if (changed & WheelLogFieldTemperature) {
    if (d->valid & WheelLogFieldTemperature) {
      snprintf(s_temperature_text, sizeof(s_temperature_text), "%dC", (int)d->temperature);
    } else {
      strcpy(s_temperature_text, "--");
    }
    text_layer_set_text(s_temperature_layer, s_temperature_text);
  }
  if (changed & WheelLogFieldFan) {
    set_icon(s_temperature_icon_layer, &s_temperature_icon, &s_temperature_icon_id,
             d->fan_on ? RESOURCE_ID_IMAGE_TEMP_RED : RESOURCE_ID_IMAGE_TEMP);
  }
  if (changed & WheelLogFieldWheelConnected) {
    layer_set_hidden(bitmap_layer_get_layer(s_wheel_icon_layer), d->wheel_connected);
  }
  if (changed & WheelLogFieldRideTime) {
    text_layer_set_text(s_ride_time_layer, wheellog_format_duration(s_ride_time_text, sizeof(s_ride_time_text), d->ride_time));
  }
  if (d->valid & WheelLogFieldDistance && (changed & WheelLogFieldDistance || units)) {
    char unit[6];
    snprintf(unit, sizeof(unit), " %s", wheellog_distance_unit(mph));
    wheellog_format_x10(s_distance_text, sizeof(s_distance_text), wheellog_to_display_units(d->distance, mph), unit);
    text_layer_set_text(s_distance_layer, s_distance_text);
  }
  if (d->valid & WheelLogFieldTopSpeed && (changed & WheelLogFieldTopSpeed || units)) {
    char unit[6];
    snprintf(unit, sizeof(unit), " %s", wheellog_speed_unit(mph));
    wheellog_format_x10(s_top_speed_text, sizeof(s_top_speed_text), wheellog_to_display_units(d->top_speed, mph), unit);
    text_layer_set_text(s_top_speed_layer, s_top_speed_text);
  }
}

static void data_changed(const WheelLogData *data, uint32_t changed, void *context) {
  show_data(data, changed);
}

// ---------------------------------------------------------------- screens

static void transition_step(void *unused) {
  s_transition_timer = NULL;
  Layer *incoming = s_screen_layers[s_incoming];
  Layer *outgoing = s_screen_layers[!s_incoming];
  GRect in = layer_get_bounds(incoming);
  GRect out = layer_get_bounds(outgoing);

  int step = (in.origin.y < 0 ? -in.origin.y : in.origin.y) / 10;
  if (step <= 0) step = 1;

  if (s_direction_up) {
    if (in.origin.y + step >= 0) {
      in.origin.y = 0;
      out.origin.y = -out.size.h;
    } else {
      in.origin.y += step;
      out.origin.y += step;
    }
  } else {
    if (in.origin.y - step <= 0) {
      in.origin.y = 0;
      out.origin.y = -out.size.h;
    } else {
      in.origin.y -= step;
      out.origin.y -= step;
    }
  }
  layer_set_bounds(incoming, in);
  layer_set_bounds(outgoing, out);

  if (in.origin.y == 0) {
    s_displayed = s_incoming;
    s_transitioning = false;
  } else {
    s_transition_timer = app_timer_register(ANIMATION_INTERVAL_MS, transition_step, NULL);
  }
}

static void slide(bool up) {
  if (s_transitioning) {
    if (s_direction_up == up) return;
    s_incoming = !s_incoming;  // reverse mid-flight
  } else {
    s_incoming = !s_displayed;
    Layer *incoming = s_screen_layers[s_incoming];
    GRect bounds = layer_get_bounds(incoming);
    bounds.origin.y = up ? -bounds.size.h : bounds.size.h + 1;
    layer_set_bounds(incoming, bounds);
    s_transitioning = true;
  }
  s_direction_up = up;
  wheellog_set_data_set(s_incoming == ScreenGauge ? WheelLogDataSetLive : WheelLogDataSetTrip);
  if (!s_transition_timer) transition_step(NULL);
}

static void up_click(ClickRecognizerRef recognizer, void *context) { slide(true); }
static void down_click(ClickRecognizerRef recognizer, void *context) { slide(false); }
static void select_click(ClickRecognizerRef recognizer, void *context) { wheellog_play_horn(); }

static void select_long_click(ClickRecognizerRef recognizer, void *context) {
  wheellog_launch_phone_app();
  vibes_short_pulse();
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 1000, select_long_click, NULL);
}

// ---------------------------------------------------------------- clock

static void update_time(struct tm *tick_time, TimeUnits changed) {
  strftime(s_time_text, sizeof(s_time_text), clock_is_24h_style() ? "%H:%M" : "%I:%M", tick_time);
  text_layer_set_text(s_time_layer, s_time_text);
}

// ---------------------------------------------------------------- window

static TextLayer *add_text(Layer *parent, GRect frame, GFont font, GColor color, const char *text) {
  TextLayer *layer = text_layer_create(frame);
  text_layer_set_font(layer, font);
  text_layer_set_background_color(layer, GColorClear);
  text_layer_set_text_color(layer, color);
  text_layer_set_text_alignment(layer, GTextAlignmentCenter);
  if (text) text_layer_set_text(layer, text);
  layer_add_child(parent, text_layer_get_layer(layer));
  return layer;
}

static BitmapLayer *add_bitmap(Layer *parent, GRect frame) {
  BitmapLayer *layer = bitmap_layer_create(frame);
  bitmap_layer_set_alignment(layer, GAlignCenter);
  bitmap_layer_set_compositing_mode(layer, GCompOpSet);
  layer_add_child(parent, bitmap_layer_get_layer(layer));
  return layer;
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(root);
  const Layout *l = &s_layout;
  s_layout = layout_for(bounds);

  s_font_large = fonts_load_custom_font(resource_get_handle(l->font_large));
  s_font_medium = fonts_load_custom_font(resource_get_handle(l->font_medium));
  s_font_small = fonts_load_custom_font(resource_get_handle(l->font_small));

  // Gauge screen
  Layer *gauge = s_screen_layers[ScreenGauge] = layer_create(bounds);
  s_time_layer = add_text(gauge, l->time, s_font_small, GColorWhite, NULL);
  s_arc_layer = layer_create(l->arc);
  layer_set_update_proc(s_arc_layer, arc_update_proc);
  layer_add_child(gauge, s_arc_layer);
  s_speed_layer = add_text(gauge, l->speed, s_font_large, GColorWhite, NULL);
  s_unit_layer = add_text(gauge, l->unit, s_font_medium, GColorWhite, NULL);
  s_battery_layer = add_text(gauge, l->battery, s_font_medium, GColorWhite, NULL);
  s_temperature_layer = add_text(gauge, l->temperature, s_font_medium, GColorWhite, NULL);
  s_temperature_icon_layer = add_bitmap(gauge, l->temperature_icon);
  s_battery_icon_layer = add_bitmap(gauge, l->battery_icon);
  s_wheel_icon_layer = add_bitmap(gauge, l->wheel_disconnected_icon);
  s_wheel_icon = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_BLUETOOTH_DISCONNECTED);
  bitmap_layer_set_bitmap(s_wheel_icon_layer, s_wheel_icon);
  layer_add_child(root, gauge);

  // Details screen, parked above the window
  Layer *details = s_screen_layers[ScreenDetails] = layer_create(bounds);
  s_ride_time_title = add_text(details, l->ride_time_title, s_font_medium, GColorWhite, "RIDE TIME");
  s_ride_time_layer = add_text(details, l->ride_time, s_font_medium, GColorLightGray, NULL);
  s_distance_title = add_text(details, l->distance_title, s_font_medium, GColorWhite, "DISTANCE");
  s_distance_layer = add_text(details, l->distance, s_font_medium, GColorLightGray, NULL);
  s_top_speed_title = add_text(details, l->top_speed_title, s_font_medium, GColorWhite, "TOP SPEED");
  s_top_speed_layer = add_text(details, l->top_speed, s_font_medium, GColorLightGray, NULL);
  GRect parked = bounds;
  parked.origin.y = -bounds.size.h;
  layer_set_bounds(details, parked);
  layer_add_child(root, details);

  s_arc_current_deg = s_arc_target_deg = l->angle_start_deg;

  // Paint everything we know, including persisted settings.
  const WheelLogData *data = wheellog_get_data();
  show_data(data, data->valid | WHEELLOG_FIELDS_LIVE);

  time_t now = time(NULL);
  update_time(localtime(&now), MINUTE_UNIT);
}

static void window_unload(Window *window) {
  if (s_arc_timer) app_timer_cancel(s_arc_timer);
  if (s_transition_timer) app_timer_cancel(s_transition_timer);
  s_arc_timer = s_transition_timer = NULL;

  TextLayer *texts[] = {
    s_time_layer, s_speed_layer, s_unit_layer, s_battery_layer, s_temperature_layer,
    s_ride_time_title, s_ride_time_layer, s_distance_title, s_distance_layer, s_top_speed_title, s_top_speed_layer,
  };
  for (unsigned i = 0; i < ARRAY_LENGTH(texts); i++) text_layer_destroy(texts[i]);
  bitmap_layer_destroy(s_battery_icon_layer);
  bitmap_layer_destroy(s_temperature_icon_layer);
  bitmap_layer_destroy(s_wheel_icon_layer);
  gbitmap_destroy(s_battery_icon);
  gbitmap_destroy(s_temperature_icon);
  gbitmap_destroy(s_wheel_icon);
  s_battery_icon = s_temperature_icon = s_wheel_icon = NULL;
  s_battery_icon_id = s_temperature_icon_id = 0;
  layer_destroy(s_arc_layer);
  layer_destroy(s_screen_layers[ScreenGauge]);
  layer_destroy(s_screen_layers[ScreenDetails]);
  fonts_unload_custom_font(s_font_large);
  fonts_unload_custom_font(s_font_medium);
  fonts_unload_custom_font(s_font_small);
}

static void init(void) {
  // Start the protocol first so the window paints persisted settings.
  wheellog_init((WheelLogHandlers){ .data_changed = data_changed }, NULL);

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, click_config_provider);
  window_set_window_handlers(s_window, (WindowHandlers){ .load = window_load, .unload = window_unload });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, update_time);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  wheellog_deinit();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
