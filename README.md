# WheelLogPebble

Pebble watch app for [WheelLog Android](https://github.com/Wheellog/Wheellog.Android): speed gauge,
battery, temperature and trip details for electric unicycles.

## Layout

| Path | What |
|---|---|
| [`pebble-wheellog/`](pebble-wheellog) | **The WheelLog protocol as a Pebble package.** Use it to build your own look. |
| [`src/c/`](src/c) | The stock UI, built on the package |
| [`examples/speedo/`](examples/speedo) | Minimal single-screen custom UI |

Supports aplite, basalt, chalk, diorite, emery (Pebble Time 2), flint (Pebble 2 Duo) and gabbro (Pebble Round 2).

## Controls

- **Up/Down**: switch between the gauge and trip details
- **Select**: horn (plays on the phone)
- **Long Select**: open WheelLog on the phone

## Build

```sh
cd pebble-wheellog && pebble build && cd ..   # build the package (dist.zip) first
pebble build                                  # then the app
pebble install --emulator emery
```

## Custom looks

Copy `examples/speedo`, keep its UUID (WheelLog Android only talks to
`185c8ae9-7e72-451a-a1c7-8f1e81df9a3d`), and draw whatever you like from `wheellog_get_data()`.
See the [package README](pebble-wheellog/README.md).
