<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/eskiu-lang/eskiu/main/assets/logo-dark.svg">
    <img src="https://raw.githubusercontent.com/eskiu-lang/eskiu/main/assets/logo-light.svg" alt="Eskiu logo" width="72">
  </picture>
</p>

<h2 align="center">location</h2>
<p align="center">Where the device is, for apps on eskiu-packages/ui.</p>
<p align="center"><sub>Part of the <a href="https://github.com/eskiu-lang">Eskiu</a> project</sub></p>
<p align="center">
  <a href="https://eskiu-lang.org/ui.html">eskiu-lang.org/ui</a> &nbsp;&middot;&nbsp;
  <a href="#use-it">Use it</a> &nbsp;&middot;&nbsp;
  <a href="examples/where">Example</a> &nbsp;&middot;&nbsp;
  <a href="https://github.com/eskiu-packages/ui">ui</a>
</p>

<p align="center">
  <a href="https://github.com/eskiu-packages/ui-location/actions/workflows/ci.yml"><img src="https://github.com/eskiu-packages/ui-location/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <img src="https://img.shields.io/badge/version-0.1.7-6448d4" alt="Version 0.1.7">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="License: MIT"></a>
</p>

---

A component calls `use_location` and gets the latest position while it is mounted; the
platform's own service measures it: CoreLocation on iOS and macOS, `LocationManager` on
Android, `navigator.geolocation` on the web and GeoClue on Linux. The first use asks the user
for permission. Windows has no location yet: there `use_location` says `LocationUnavailable`.

| Platform | Position from |
|---|---|
| iOS, macOS | CoreLocation |
| Android | `LocationManager` |
| Web | `navigator.geolocation` |
| Linux | GeoClue 2 over D-Bus |
| Windows | none yet (`LocationUnavailable`) |

[docs/README.md](docs/README.md#platforms) has the details.

![The Where example on iOS, Android and the web: the position, its accuracy and the distance to four cities](assets/where.png)

## Add it

In an app made with `ui new`:

```bash
eskiuc add location --git https://github.com/eskiu-packages/ui-location --rev v0.1.7
```

The package brings what each platform needs through its `ui.toml`: the CoreLocation framework
and a usage text on iOS and macOS, the location permissions on Android. Put your own text in the app's
`ui.toml`, which wins over the package's:

```toml
[ios.plist]
NSLocationWhenInUseUsageDescription = "Shows the shops near you"
```

## Use it

```eskiu
import <location>;

void Here() {
    Location here = use_location(true);
    if (here.status == LocationReady) {
        String text;
        defer String_free(&text);
        String_format(&text, "%.5f, %.5f (± %.0f m)", here.latitude, here.longitude, here.accuracy);
        Text(text.data);
    } else if (here.status == LocationDenied) {
        Text("Allow the location in Settings");
    } else {
        ActivityIndicator(Style{}, true);
    }
}
```

| Name | What it is |
|---|---|
| `use_location(bool precise)` | The latest position while the scope is mounted; the scope renders again with each new one. The first component to mount starts the service and the last one to unmount stops it. `precise` asks for the device's best accuracy rather than about a hundred meters, which saves power. |
| `Location` | `status`, `latitude` and `longitude` (degrees), `accuracy` (meters), `has_altitude` and `altitude` (meters), `speed` (m/s) and `heading` (degrees from north, -1 when unknown), `time` (ms since 1970). |
| `LocationStatus` | `LocationWaiting` until the first position, then `LocationReady`, or `LocationDenied` (no permission) or `LocationUnavailable` (the service is off or cannot find the device). |
| `location_supported()` | Whether the device can measure where it is (iOS and macOS; Android with a location service; a browser with `navigator.geolocation`; Linux with GeoClue; not Windows), before `use_location` mounts. It does not ask for permission. |
| `location_last()` | The latest position or failure, without subscribing. |
| `location_distance(a, b)` | The distance between two positions in meters, over the Earth's surface. |

## Status

ui-location is in Preview, as ui's device packages are (ui's
[docs/stability.md](https://github.com/eskiu-packages/ui/blob/main/docs/stability.md)): `eskiuc
test` checks it against stand-ins for the platform, not on devices, and its API may still change
in a minor release.

It works on iOS, Android, the web, macOS and Linux (with GeoClue). The native Windows host
has no location: there `location_supported()` is false and `use_location` says
`LocationUnavailable`. A `--webview` build uses the web's `navigator.geolocation` where the
webview offers it. Wherever the service is missing or off, `use_location` reports
`LocationUnavailable` (or `LocationDenied`) instead of waiting forever.

## Documentation

- [Platforms](docs/README.md#platforms)
- [The example](docs/README.md#the-example)
- [Tests](docs/README.md#tests)
- [API reference](docs/api.md): every public function and type

## License

MIT
