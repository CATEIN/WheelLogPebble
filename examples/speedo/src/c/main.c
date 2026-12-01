// Minimal custom WheelLog UI built on pebble-wheellog: one screen showing
// speed, battery bar, voltage and trip distance. Select = horn.

#include <pebble.h>
#include <pebble-wheellog/wheellog.h>

static Window *s_window;
static Layer *s_canvas;

static void draw(Layer *layer, GContext *ctx) {
  const WheelLogData *d = wheellog_get_data();
  const GRect b = layer_get_bounds(layer);
  char buf[40];

  // Battery bar along the top
  const int32_t battery = d->valid & WheelLogFieldBattery ? d->battery : 0;
  graphics_context_set_fill_color(ctx, GColorDarkGray);
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w, 8), 0, GCornerNone);
  graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(battery > 20 ? GColorGreen : GColorRed, GColorWhite));
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w * battery / 100, 8), 0, GCornerNone);

  graphics_context_set_text_color(ctx, d->wheel_connected ? GColorWhite : GColorLightGray);

  // Speed
  if (d->valid & WheelLogFieldSpeed) {
    wheellog_format_x10(buf, sizeof(buf), wheellog_to_display_units(d->speed, d->use_mph), NULL);
  } else {
    strcpy(buf, "--");
  }
  graphics_draw_text(ctx, buf, fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD),
                     GRect(0, b.size.h / 2 - 50, b.size.w, 50), GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, wheellog_speed_unit(d->use_mph), fonts_get_system_font(FONT_KEY_GOTHIC_18),
                     GRect(0, b.size.h / 2, b.size.w, 20), GTextOverflowModeFill, GTextAlignmentCenter, NULL);

  // Voltage and trip distance
  char volts[12], dist[16];
  wheellog_format_x100(volts, sizeof(volts), d->voltage, " V");
  char unit[5];
  snprintf(unit, sizeof(unit), " %s", wheellog_distance_unit(d->use_mph));
  wheellog_format_x10(dist, sizeof(dist), wheellog_to_display_units(d->distance, d->use_mph), unit);
  snprintf(buf, sizeof(buf), "%s  %s", d->valid & WheelLogFieldVoltage ? volts : "--", d->valid & WheelLogFieldDistance ? dist : "--");
  graphics_draw_text(ctx, buf, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(0, b.size.h / 2 + 26, b.size.w, 30), GTextOverflowModeFill, GTextAlignmentCenter, NULL);

  if (!d->wheel_connected) {
    graphics_draw_text(ctx, "wheel disconnected", fonts_get_system_font(FONT_KEY_GOTHIC_14),
                       GRect(0, b.size.h - 22, b.size.w, 18), GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
}

static void data_changed(const WheelLogData *data, uint32_t changed, void *context) {
  layer_mark_dirty(s_canvas);
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  wheellog_play_horn();
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
}

int main(void) {
  wheellog_init((WheelLogHandlers){ .data_changed = data_changed }, NULL);
  // Stream live data, refreshing trip data (distance) every 10 seconds.
  wheellog_set_trip_poll_interval(10000);

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, click_config);
  Layer *root = window_get_root_layer(s_window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, draw);
  layer_add_child(root, s_canvas);
  window_stack_push(s_window, true);

  app_event_loop();

  layer_destroy(s_canvas);
  window_destroy(s_window);
  wheellog_deinit();
}
