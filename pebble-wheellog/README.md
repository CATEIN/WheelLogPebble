# pebble-wheellog

A Pebble package that implements the [WheelLog Android](https://github.com/Wheellog/Wheellog.Android)
watch protocol, so you can build your own WheelLog watch UI without dealing with AppMessage.

## Important: the UUID

WheelLog Android only sends data to, and only launches, the watch app with UUID
`185c8ae9-7e72-451a-a1c7-8f1e81df9a3d` (`WHEELLOG_APP_UUID`). Your app **must use that UUID**
in its `package.json`. It then replaces the stock WheelLog watch app, because only one app per
UUID can be installed at a time.

The package is compiled into your app; it isn't a separate service. It can't launch other
watch apps, and other apps can't share its connection.

## Install

```json
"dependencies": {
  "pebble-wheellog": "file:../path/to/pebble-wheellog"
}
```

Build the package first (`pebble build` in this folder produces `dist.zip`), then build your app.
Once published to npm, this becomes `"pebble-wheellog": "^1.0.0"`.

## Use

```c
#include <pebble-wheellog/wheellog.h>

static void data_changed(const WheelLogData *d, uint32_t changed, void *ctx) {
  if (changed & WheelLogFieldSpeed) {
    // d->speed is km/h x10; convert to the rider's units:
    int32_t shown_x10 = wheellog_to_display_units(d->speed, d->use_mph);
  }
}

int main(void) {
  wheellog_init((WheelLogHandlers){ .data_changed = data_changed }, NULL);
  ...
}
```

See [`include/wheellog.h`](include/wheellog.h) for the full API. Working examples:
the stock app in [`../src/c/main.c`](../src/c/main.c) (two screens) and
[`../examples/speedo`](../examples/speedo) (one screen with trip polling).

### Data

| Field | Unit | Set |
|---|---|---|
| `speed`, `top_speed` | km/h ×10 | live / trip |
| `battery` | % | live |
| `temperature` | °C | live |
| `voltage` | V ×100 | live |
| `current` | A ×100 (signed) | live |
| `pwm` | % (see note) | live |
| `fan_on`, `wheel_connected` | bool | live |
| `ride_time` | seconds | trip |
| `distance` | km ×10 | trip |
| `use_mph`, `max_speed` (km/h) | rider settings, persisted | always |

`valid` tells you which fields have been received at least once. `last_update` tells you when
the phone last sent anything.

**Note:** WheelLog Android currently sends the *current* value under the PWM key, so `pwm`
equals `current` until that's fixed on the phone side.

### Data sets

The phone streams **one data set at a time**: live (default) or trip.

- `wheellog_set_data_set(WheelLogDataSetTrip)` switches the set, for example when your UI changes page.
- `wheellog_set_trip_poll_interval(ms)`: while live, briefly switch to trip every `ms` to refresh
  ride time, distance and top speed. Useful for a single-screen UI.

### Commands and alarms

- `wheellog_play_horn()`
- `wheellog_launch_phone_app()`: opens WheelLog on the phone (if its Pebble service isn't running).
- Speed and current/temperature alarms vibrate by default. Use `wheellog_set_vibrate_on_alarm(false)`
  plus the `alarm` handler to do your own thing.

Commands are queued and retried with backoff if the outbox is busy or the phone is unreachable.

### Sharing AppMessage

`wheellog_init()` opens AppMessage (256-byte inbox) and owns its callbacks. If your app also uses
AppMessage (Clay, weather, …), call `wheellog_init_shared()` instead. Then open AppMessage
yourself and forward your callbacks:

```c
static void inbox(DictionaryIterator *iter, void *ctx) {
  if (wheellog_handle_inbox(iter)) return;
  // your messages...
}
// likewise wheellog_handle_outbox_sent(iter) / wheellog_handle_outbox_failed(iter, reason)
```

The package uses fixed numeric keys (`WHEELLOG_KEY_*`): 0–13, 20 and 10012–10014. If your app
declares 13 or more `messageKeys`, the auto-assigned ones (10000+) collide with 10012–10014.

Settings are persisted under keys `0x57484C01` and `0x57484C02`, so avoid those in your own `persist_*` calls.
