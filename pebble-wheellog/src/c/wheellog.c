#include <pebble.h>
#include "pebble_process_info.h"
#include <wheellog.h>

extern const PebbleProcessInfo __pbl_app_info;

// Persist keys, namespaced so they don't collide with the host app's keys.
#define PERSIST_MAX_SPEED 0x57484C01
#define PERSIST_USE_MPH   0x57484C02

#define DEFAULT_MAX_SPEED_KMH 30
#define MIN_REPORTED_VERSION 104   // WheelLog nags about older watch apps
#define INBOX_SIZE 256
#define OUTBOX_SIZE 64
#define RETRY_MIN_MS 100
#define RETRY_MAX_MS 10000
#define TRIP_POLL_TIMEOUT_MS 3000

// Outgoing commands. WheelLog handles only one command per message, so each is
// sent separately, in this priority order. READY must precede SCREEN because
// the phone resets its data set to "live" when it receives READY.
enum {
  PENDING_READY  = 1 << 0,
  PENDING_LAUNCH = 1 << 1,
  PENDING_HORN   = 1 << 2,
  PENDING_SCREEN = 1 << 3,
};

static const uint32_t s_pending_keys[] = {
  WHEELLOG_KEY_READY, WHEELLOG_KEY_LAUNCH_APP, WHEELLOG_KEY_PLAY_HORN, WHEELLOG_KEY_DISPLAYED_SCREEN,
};

static struct {
  bool initialized;
  bool owns_app_message;
  bool vibrate_on_alarm;
  WheelLogHandlers handlers;
  void *context;
  WheelLogData data;
  int32_t reported_version;

  WheelLogDataSet requested;  // what the app asked for
  WheelLogDataSet streaming;  // what the phone was told

  uint8_t pending;
  AppTimer *retry_timer;
  uint32_t retry_ms;

  uint32_t trip_poll_ms;
  bool trip_polling;
  AppTimer *poll_timer;
} s;

static const uint32_t s_vibe_speed[] = { 300, 150, 300, 150, 500 };
static const uint32_t s_vibe_current[] = { 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100 };

// ---------------------------------------------------------------- outgoing

static void flush(void);

static void retry_callback(void *unused) {
  s.retry_timer = NULL;
  flush();
}

static void schedule_retry(void) {
  if (s.retry_timer) {
    return;
  }
  s.retry_timer = app_timer_register(s.retry_ms, retry_callback, NULL);
  s.retry_ms = s.retry_ms * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : s.retry_ms * 2;
}

static void queue(uint8_t bits) {
  if (bits & PENDING_READY && s.streaming != WheelLogDataSetLive) {
    bits |= PENDING_SCREEN;
  }
  s.pending |= bits;
  flush();
}

static void flush(void) {
  if (!s.initialized || !s.pending || s.retry_timer) {
    return;
  }

  int index = 0;
  while (!(s.pending & (1 << index))) {
    index++;
  }
  const uint8_t bit = 1 << index;
  int32_t value = 0;
  if (bit == PENDING_READY) {
    value = s.reported_version;
  } else if (bit == PENDING_SCREEN) {
    value = s.streaming;
  }

  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK || !iter) {
    schedule_retry();  // busy, or AppMessage not open yet
    return;
  }
  dict_write_int32(iter, s_pending_keys[index], value);
  if (app_message_outbox_send() != APP_MSG_OK) {
    schedule_retry();
    return;
  }
  // Optimistic: a failure callback puts the bit back.
  s.pending &= ~bit;
}

static uint8_t pending_bits_in(DictionaryIterator *iter) {
  uint8_t bits = 0;
  for (unsigned i = 0; i < ARRAY_LENGTH(s_pending_keys); i++) {
    if (dict_find(iter, s_pending_keys[i])) {
      bits |= 1 << i;
    }
  }
  return bits;
}

bool wheellog_handle_outbox_sent(DictionaryIterator *iter) {
  if (!s.initialized || !pending_bits_in(iter)) {
    return false;
  }
  s.retry_ms = RETRY_MIN_MS;
  flush();
  return true;
}

bool wheellog_handle_outbox_failed(DictionaryIterator *iter, AppMessageResult reason) {
  if (!s.initialized) {
    return false;
  }
  const uint8_t bits = pending_bits_in(iter);
  if (!bits) {
    return false;
  }
  s.pending |= bits;
  if (bits & PENDING_READY && s.streaming != WheelLogDataSetLive) {
    s.pending |= PENDING_SCREEN;
  }
  schedule_retry();
  return true;
}

// ---------------------------------------------------------------- data sets

static void set_streaming(WheelLogDataSet set) {
  if (s.streaming != set) {
    s.streaming = set;
    queue(PENDING_SCREEN);
  }
}

static void cancel_poll_timer(void) {
  if (s.poll_timer) {
    app_timer_cancel(s.poll_timer);
    s.poll_timer = NULL;
  }
}

static void poll_callback(void *unused);

static void schedule_poll(uint32_t delay_ms) {
  cancel_poll_timer();
  if (s.trip_poll_ms && s.requested == WheelLogDataSetLive) {
    s.poll_timer = app_timer_register(delay_ms, poll_callback, NULL);
  }
}

static void end_trip_poll(void) {
  s.trip_polling = false;
  set_streaming(WheelLogDataSetLive);
  schedule_poll(s.trip_poll_ms);
}

static void poll_callback(void *unused) {
  s.poll_timer = NULL;
  if (s.trip_polling) {
    end_trip_poll();  // timed out waiting for trip data
    return;
  }
  s.trip_polling = true;
  set_streaming(WheelLogDataSetTrip);
  s.poll_timer = app_timer_register(TRIP_POLL_TIMEOUT_MS, poll_callback, NULL);
}

void wheellog_set_data_set(WheelLogDataSet set) {
  s.requested = set;
  s.trip_polling = false;
  set_streaming(set);
  if (set == WheelLogDataSetLive) {
    schedule_poll(s.trip_poll_ms);
  } else {
    cancel_poll_timer();
  }
}

WheelLogDataSet wheellog_get_data_set(void) {
  return s.requested;
}

void wheellog_set_trip_poll_interval(uint32_t interval_ms) {
  s.trip_poll_ms = interval_ms;
  if (s.trip_polling) {
    end_trip_poll();
  } else if (interval_ms) {
    schedule_poll(interval_ms < 500 ? interval_ms : 500);  // fetch trip data soon
  } else {
    cancel_poll_timer();
  }
}

// ---------------------------------------------------------------- incoming

static int32_t tuple_int(const Tuple *t) {
  if (t->type == TUPLE_INT) {
    switch (t->length) {
      case 1: return t->value->int8;
      case 2: return t->value->int16;
      default: return t->value->int32;
    }
  }
  if (t->type == TUPLE_UINT) {
    switch (t->length) {
      case 1: return t->value->uint8;
      case 2: return t->value->uint16;
      default: return (int32_t)t->value->uint32;
    }
  }
  return 0;
}

static uint32_t s_received;  // fields present in the message being handled

static void set_int(int32_t *field, int32_t value, uint32_t bit, uint32_t *changed) {
  s_received |= bit;
  if (!(s.data.valid & bit) || *field != value) {
    *field = value;
    *changed |= bit;
  }
  s.data.valid |= bit;
}

static void set_bool(bool *field, bool value, uint32_t bit, uint32_t *changed) {
  s_received |= bit;
  if (!(s.data.valid & bit) || *field != value) {
    *field = value;
    *changed |= bit;
  }
  s.data.valid |= bit;
}

bool wheellog_handle_inbox(DictionaryIterator *iter) {
  if (!s.initialized) {
    return false;
  }
  WheelLogData *d = &s.data;
  uint32_t changed = 0;
  bool ours = false;
  bool phone_ready = false;
  int32_t alarm = -1;
  s_received = 0;

  for (Tuple *t = dict_read_first(iter); t; t = dict_read_next(iter)) {
    const int32_t v = tuple_int(t);
    switch (t->key) {
      case WHEELLOG_KEY_SPEED: set_int(&d->speed, v, WheelLogFieldSpeed, &changed); break;
      case WHEELLOG_KEY_BATTERY:
        set_int(&d->battery, v < 0 ? 0 : v > 100 ? 100 : v, WheelLogFieldBattery, &changed);
        break;
      case WHEELLOG_KEY_TEMPERATURE: set_int(&d->temperature, v, WheelLogFieldTemperature, &changed); break;
      case WHEELLOG_KEY_FAN_STATE: set_bool(&d->fan_on, v > 0, WheelLogFieldFan, &changed); break;
      case WHEELLOG_KEY_BT_STATE: set_bool(&d->wheel_connected, v > 0, WheelLogFieldWheelConnected, &changed); break;
      case WHEELLOG_KEY_VOLTAGE: set_int(&d->voltage, v, WheelLogFieldVoltage, &changed); break;
      case WHEELLOG_KEY_CURRENT: set_int(&d->current, v, WheelLogFieldCurrent, &changed); break;
      case WHEELLOG_KEY_PWM: set_int(&d->pwm, v, WheelLogFieldPwm, &changed); break;
      case WHEELLOG_KEY_RIDE_TIME: set_int(&d->ride_time, v, WheelLogFieldRideTime, &changed); break;
      case WHEELLOG_KEY_DISTANCE: set_int(&d->distance, v, WheelLogFieldDistance, &changed); break;
      case WHEELLOG_KEY_TOP_SPEED: set_int(&d->top_speed, v, WheelLogFieldTopSpeed, &changed); break;
      case WHEELLOG_KEY_USE_MPH:
        set_bool(&d->use_mph, v == 1, WheelLogFieldUseMph, &changed);
        persist_write_bool(PERSIST_USE_MPH, d->use_mph);
        break;
      case WHEELLOG_KEY_MAX_SPEED:
        if (v > 0) {
          set_int(&d->max_speed, v, WheelLogFieldMaxSpeed, &changed);
          persist_write_int(PERSIST_MAX_SPEED, v);
        }
        break;
      case WHEELLOG_KEY_VIBE_ALERT: alarm = v; break;
      case WHEELLOG_KEY_READY: phone_ready = true; break;
      default: continue;
    }
    ours = true;
  }

  if (!ours) {
    return false;
  }
  d->last_update = time(NULL);

  if (phone_ready) {
    // WheelLog's service (re)started: tell it which data set we want.
    queue(PENDING_SCREEN);
  }
  if (s.trip_polling && (s_received & WHEELLOG_FIELDS_TRIP)) {
    end_trip_poll();
  }
  if (changed && s.handlers.data_changed) {
    s.handlers.data_changed(d, changed, s.context);
  }
  if (alarm == WheelLogAlarmSpeed || alarm == WheelLogAlarmCurrentOrTemperature) {
    if (s.vibrate_on_alarm) {
      wheellog_vibrate_alarm(alarm);
    }
    if (s.handlers.alarm) {
      s.handlers.alarm(alarm, s.context);
    }
  }
  return true;
}

// ---------------------------------------------------------------- AppMessage glue

static void inbox_received(DictionaryIterator *iter, void *context) {
  wheellog_handle_inbox(iter);
}

static void outbox_sent(DictionaryIterator *iter, void *context) {
  wheellog_handle_outbox_sent(iter);
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  wheellog_handle_outbox_failed(iter, reason);
}

// ---------------------------------------------------------------- lifecycle

static void start(WheelLogHandlers handlers, void *context, bool owns_app_message) {
  if (s.initialized) {
    wheellog_deinit();
  }
  memset(&s, 0, sizeof(s));
  s.handlers = handlers;
  s.context = context;
  s.owns_app_message = owns_app_message;
  s.vibrate_on_alarm = true;
  s.retry_ms = RETRY_MIN_MS;

  const int32_t version = __pbl_app_info.process_version.major * 100 + __pbl_app_info.process_version.minor;
  s.reported_version = version < MIN_REPORTED_VERSION ? MIN_REPORTED_VERSION : version;

  s.data.max_speed = persist_exists(PERSIST_MAX_SPEED) ? persist_read_int(PERSIST_MAX_SPEED) : DEFAULT_MAX_SPEED_KMH;
  if (s.data.max_speed <= 0) {
    s.data.max_speed = DEFAULT_MAX_SPEED_KMH;
  }
  s.data.use_mph = persist_exists(PERSIST_USE_MPH) && persist_read_bool(PERSIST_USE_MPH);
  s.data.valid = WHEELLOG_FIELDS_SETTINGS;

  if (owns_app_message) {
    app_message_register_inbox_received(inbox_received);
    app_message_register_outbox_sent(outbox_sent);
    app_message_register_outbox_failed(outbox_failed);
    app_message_open(INBOX_SIZE, OUTBOX_SIZE);
  }

  s.initialized = true;
  queue(PENDING_READY);
}

void wheellog_init(WheelLogHandlers handlers, void *context) {
  start(handlers, context, true);
}

void wheellog_init_shared(WheelLogHandlers handlers, void *context) {
  start(handlers, context, false);
}

void wheellog_deinit(void) {
  if (!s.initialized) {
    return;
  }
  cancel_poll_timer();
  if (s.retry_timer) {
    app_timer_cancel(s.retry_timer);
    s.retry_timer = NULL;
  }
  if (s.owns_app_message) {
    app_message_deregister_callbacks();
  }
  s.initialized = false;
}

const WheelLogData *wheellog_get_data(void) {
  return &s.data;
}

void wheellog_play_horn(void) {
  queue(PENDING_HORN);
}

void wheellog_launch_phone_app(void) {
  queue(PENDING_LAUNCH);
}

void wheellog_set_vibrate_on_alarm(bool enabled) {
  s.vibrate_on_alarm = enabled;
}

void wheellog_vibrate_alarm(WheelLogAlarm alarm) {
  VibePattern pattern;
  if (alarm == WheelLogAlarmSpeed) {
    pattern = (VibePattern){ .durations = s_vibe_speed, .num_segments = ARRAY_LENGTH(s_vibe_speed) };
  } else {
    pattern = (VibePattern){ .durations = s_vibe_current, .num_segments = ARRAY_LENGTH(s_vibe_current) };
  }
  vibes_enqueue_custom_pattern(pattern);
}

void wheellog_set_reported_version(int32_t version) {
  s.reported_version = version;
}

// ---------------------------------------------------------------- helpers

int32_t wheellog_to_display_units(int32_t metric_x10, bool use_mph) {
  return use_mph ? (int32_t)((int64_t)metric_x10 * 10000 / 16093) : metric_x10;
}

const char *wheellog_speed_unit(bool use_mph) {
  return use_mph ? "mph" : "km/h";
}

const char *wheellog_distance_unit(bool use_mph) {
  return use_mph ? "mi" : "km";
}

static char *format_fixed(char *buf, size_t size, int32_t value, int32_t scale, const char *fmt,
                          const char *suffix) {
  const char *sign = value < 0 ? "-" : "";
  const int32_t mag = value < 0 ? -value : value;
  snprintf(buf, size, fmt, sign, (int)(mag / scale), (int)(mag % scale), suffix ? suffix : "");
  return buf;
}

char *wheellog_format_x10(char *buf, size_t size, int32_t value_x10, const char *suffix) {
  return format_fixed(buf, size, value_x10, 10, "%s%d.%01d%s", suffix);
}

char *wheellog_format_x100(char *buf, size_t size, int32_t value_x100, const char *suffix) {
  return format_fixed(buf, size, value_x100, 100, "%s%d.%02d%s", suffix);
}

char *wheellog_format_duration(char *buf, size_t size, int32_t seconds) {
  if (seconds < 0) {
    seconds = 0;
  }
  snprintf(buf, size, "%02d:%02d:%02d", (int)(seconds / 3600), (int)(seconds / 60 % 60), (int)(seconds % 60));
  return buf;
}
