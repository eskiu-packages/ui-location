# Changelog

All notable changes to this package are documented in this file. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Windows 10 and later: the position from `Windows.Devices.Geolocation`, `LocationDenied` when
  location is off in the privacy settings, and `location_supported()` is true.

### Fixed

- Linux: starting again while the first request was on its way no longer gives each position twice,
  and positions go on after GeoClue restarts.
- Android: a precise location listens to the network too, so it answers indoors, and a last known
  position older than two minutes is not given as new.
- iOS and macOS: positions the system marks as not valid are left out.

## [0.1.9] - 2026-12-25

### Changed

- Depends on ui 0.9.0.

### Fixed

- Android, iOS and macOS: `use_location` goes on by itself when the user turns location on in the
  system's settings; it stayed unavailable.
- Android: `precise` works on Android 12 and later, which ignores a request for the fine
  permission alone; with only the approximate location allowed, it gives that.
- Android 11 and older: with `precise` off and the network's location off, it reports
  "unavailable" instead of failing on the GPS, which that permission does not open.

## [0.1.8]

### Changed

- Depends on ui 0.8.1.

## [0.1.7]

### Changed

- Depends on ui 0.8.0.

### Changed

- The README says which platforms measure the position (none on the native Windows host), how
  an unsupported one reports it, and that the package is in Preview, tested against stand-ins.

## [0.1.6]

### Added

- `location_supported()`: whether the device can measure where it is, before `use_location`
  mounts. True on iOS and macOS, on Android with a location service, in a browser with
  `navigator.geolocation` and on Linux where GeoClue is installed; false on Windows.
- macOS: positions from CoreLocation, as on iOS.
- Linux: positions from GeoClue 2 over D-Bus.
- Windows: native code that answers `LocationUnavailable`, since Windows' location service is
  a WinRT API a MinGW-built app cannot reach.
- CI builds the example on the native desktop hosts (`tools/ci_desktop.sh`).

### Fixed

- Native desktop builds of an app using the package link (before, the externs were missing on
  macOS, Linux and Windows).
