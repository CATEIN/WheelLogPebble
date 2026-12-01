#pragma once

/*
 * pebble-wheellog: the WheelLog (Android) <-> Pebble protocol as a reusable
 * Pebble package. Use it to build your own WheelLog watch UI.
 *
 * IMPORTANT: WheelLog Android only talks to (and launches) the watch app with
 * UUID WHEELLOG_APP_UUID. An app using this package must declare that UUID in
 * its package.json, which means it replaces the stock WheelLog watch app
 * (only one app per UUID can be installed at a time).
 *
 * Units are fixed-point integers exactly as WheelLog sends them; use
 * wheellog_to_display_units() to convert speeds/distances to the rider's
 * preferred units.
 */

#include <pebble.h>

#define WHEELLOG_APP_UUID "185c8ae9-7e72-451a-a1c7-8f1e81df9a3d"

// AppMessage keys used by WheelLog Android (raw numeric keys; the package does
// not use messageKeys). Avoid these in your own app's AppMessage traffic. If
// your app declares 13+ messageKeys, the auto-assigned ones (10000+) will
// collide with the command keys below.
enum {
  WHEELLOG_KEY_SPEED = 0,
  WHEELLOG_KEY_BATTERY = 1,
  WHEELLOG_KEY_TEMPERATURE = 2,
  WHEELLOG_KEY_FAN_STATE = 3,
  WHEELLOG_KEY_BT_STATE = 4,
  WHEELLOG_KEY_VIBE_ALERT = 5,
  WHEELLOG_KEY_USE_MPH = 6,
  WHEELLOG_KEY_MAX_SPEED = 7,
  WHEELLOG_KEY_RIDE_TIME = 8,
  WHEELLOG_KEY_DISTANCE = 9,
  WHEELLOG_KEY_TOP_SPEED = 10,
  WHEELLOG_KEY_READY = 11,
  WHEELLOG_KEY_VOLTAGE = 12,
  WHEELLOG_KEY_CURRENT = 13,
  WHEELLOG_KEY_PWM = 20,
  WHEELLOG_KEY_LAUNCH_APP = 10012,
  WHEELLOG_KEY_PLAY_HORN = 10013,
  WHEELLOG_KEY_DISPLAYED_SCREEN = 10014,
};

// The phone streams one data set at a time, chosen by the watch.
typedef enum {
  WheelLogDataSetLive = 0,  // speed, battery, temperature, fan, wheel link, voltage, current, pwm
  WheelLogDataSetTrip = 1,  // ride time, distance, top speed
} WheelLogDataSet;

typedef enum {
  WheelLogAlarmSpeed = 0,
  WheelLogAlarmCurrentOrTemperature = 1,
} WheelLogAlarm;

// Bit flags naming WheelLogData fields (used for `changed` and `valid`).
typedef enum {
  WheelLogFieldSpeed          = 1 << 0,
  WheelLogFieldBattery        = 1 << 1,
  WheelLogFieldTemperature    = 1 << 2,
  WheelLogFieldFan            = 1 << 3,
  WheelLogFieldWheelConnected = 1 << 4,
  WheelLogFieldVoltage        = 1 << 5,
  WheelLogFieldCurrent        = 1 << 6,
  WheelLogFieldPwm            = 1 << 7,
  WheelLogFieldRideTime       = 1 << 8,
  WheelLogFieldDistance       = 1 << 9,
  WheelLogFieldTopSpeed       = 1 << 10,
  WheelLogFieldUseMph         = 1 << 11,
  WheelLogFieldMaxSpeed       = 1 << 12,
} WheelLogField;

#define WHEELLOG_FIELDS_LIVE (WheelLogFieldSpeed | WheelLogFieldBattery | WheelLogFieldTemperature | \
                              WheelLogFieldFan | WheelLogFieldWheelConnected | WheelLogFieldVoltage | \
                              WheelLogFieldCurrent | WheelLogFieldPwm)
#define WHEELLOG_FIELDS_TRIP (WheelLogFieldRideTime | WheelLogFieldDistance | WheelLogFieldTopSpeed)
#define WHEELLOG_FIELDS_SETTINGS (WheelLogFieldUseMph | WheelLogFieldMaxSpeed)

typedef struct {
  int32_t speed;         // km/h x10 (245 = 24.5 km/h)
  int32_t battery;       // percent, clamped to 0..100
  int32_t temperature;   // degrees C
  int32_t voltage;       // volts x100
  int32_t current;       // amps x100, may be negative
  int32_t pwm;           // percent. NOTE: WheelLog Android currently sends the
                         // current value under this key (phone-side bug).
  int32_t ride_time;     // seconds
  int32_t distance;      // km x10 (this ride)
  int32_t top_speed;     // km/h x10
  int32_t max_speed;     // km/h, the rider's gauge full-scale setting
  bool fan_on;
  bool wheel_connected;  // phone <-> wheel Bluetooth link
  bool use_mph;          // rider prefers imperial units
  uint32_t valid;        // WheelLogField bits received at least once
                         // (settings fields are always valid: persisted or defaulted)
  time_t last_update;    // when the phone last sent anything, 0 = never
} WheelLogData;

typedef void (*WheelLogDataHandler)(const WheelLogData *data, uint32_t changed, void *context);
typedef void (*WheelLogAlarmHandler)(WheelLogAlarm alarm, void *context);

typedef struct {
  WheelLogDataHandler data_changed;  // `changed` = WheelLogField bits whose value changed
  WheelLogAlarmHandler alarm;        // called after the default vibration (if enabled)
} WheelLogHandlers;

// Start the package; it opens AppMessage and owns its callbacks.
// Sends the READY handshake to the phone.
void wheellog_init(WheelLogHandlers handlers, void *context);

// Start without touching AppMessage, for apps that use AppMessage themselves.
// The app must call app_message_open() (inbox >= 256 bytes recommended) and
// forward its callbacks to wheellog_handle_inbox / _outbox_sent / _outbox_failed.
void wheellog_init_shared(WheelLogHandlers handlers, void *context);

void wheellog_deinit(void);

// Forwarding hooks for wheellog_init_shared(). Each returns true if the
// message belonged to WheelLog.
bool wheellog_handle_inbox(DictionaryIterator *iter);
bool wheellog_handle_outbox_sent(DictionaryIterator *iter);
bool wheellog_handle_outbox_failed(DictionaryIterator *iter, AppMessageResult reason);

const WheelLogData *wheellog_get_data(void);

// Choose which data set the phone streams (default: live).
void wheellog_set_data_set(WheelLogDataSet set);
WheelLogDataSet wheellog_get_data_set(void);

// While streaming the live set, briefly switch to the trip set every
// `interval_ms` to refresh ride time / distance / top speed, so a single-screen
// UI can show everything. 0 disables (default).
void wheellog_set_trip_poll_interval(uint32_t interval_ms);

// Commands to the phone.
void wheellog_play_horn(void);
void wheellog_launch_phone_app(void);  // only acts if WheelLog's Pebble service isn't running

// Alarm vibrations. Enabled by default.
void wheellog_set_vibrate_on_alarm(bool enabled);
void wheellog_vibrate_alarm(WheelLogAlarm alarm);

// Version reported to the phone in READY (default: this app's version,
// major*100+minor, raised to 104 so WheelLog doesn't show an "update" nag).
void wheellog_set_reported_version(int32_t version);

// --- helpers ---

// km/h x10 -> mph x10, or km x10 -> mi x10 when use_mph; unchanged otherwise.
int32_t wheellog_to_display_units(int32_t metric_x10, bool use_mph);
const char *wheellog_speed_unit(bool use_mph);     // "mph" / "km/h"
const char *wheellog_distance_unit(bool use_mph);  // "mi" / "km"

// "12.3<suffix>" from a x10 value (handles negatives). Returns buf.
char *wheellog_format_x10(char *buf, size_t size, int32_t value_x10, const char *suffix);
// "12.34<suffix>" from a x100 value (handles negatives). Returns buf.
char *wheellog_format_x100(char *buf, size_t size, int32_t value_x100, const char *suffix);
// "HH:MM:SS". Returns buf.
char *wheellog_format_duration(char *buf, size_t size, int32_t seconds);
