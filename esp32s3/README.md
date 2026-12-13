# Zafira ESP32-S3 BLE Endpoint (ESP-IDF)

This project is an ESP-IDF application for ESP32-S3 that exposes a BLE GATT endpoint.
It advertises with a configurable name, accepts BLE write messages from a phone, classifies
incoming payloads, and logs them to the serial console.

## Features

- BLE peripheral endpoint for phone connections.
- One custom GATT service (profile UUID configurable at build time).
- One writable characteristic for receiving phone messages.
- Message classification and console logging:
	- Empty payload
	- ASCII text
	- JSON-like text
	- Binary payload (hex dump)

## Build-Time Configuration

Configuration options are defined in `main/Kconfig.projbuild` and available through:

```bash
idf.py menuconfig
```

Path in menu:

- `Zafira BLE Endpoint` -> `BLE advertised device name`
- `Zafira BLE Endpoint` -> `BLE profile UUID (128-bit canonical format)`

Defaults:

- Advertised name: `Zafira`
- Profile UUID: `99999999-9999-9999-9999-999999999999`

## Build and Flash

From an ESP-IDF command prompt:

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

## BLE Behavior

- Device advertises as configured name (default `Zafira`).
- Phone can connect and write data to the custom writable characteristic.
- Incoming messages are classified and logged.

## MID Clock Synchronization

The time-sync characteristic accepts Android's five-byte packed RDS clock-time
payload. The display task validates and logs the UTC date/time and local offset,
then passes the payload to `opel_mid_set_time()` to update the hardware clock.
Invalid payloads are rejected without sending a frame; transmission failures are
logged.

## MID Text Refresh and Scrolling

The display task sends Android's media text immediately, then refreshes the current
window every 250 ms, including during scrolling pauses and when no further BLE
updates arrive. Radio and call fields are used unchanged; streaming fields are
joined as `artist: track`, without additional labels or character conversion.
The MID driver's existing character encoding still applies (its text API is ASCII).

Text fitting the selected display width stays static (including exactly 8 or 10
characters). Longer text pauses on its first window for 1.5 seconds, then advances
one position every 500 ms. The final window remains for 3 seconds before the cycle
restarts. These pauses do not stop the 250 ms refreshes.

New text resets the scroll; identical updates preserve its position. An explicit
Android Idle payload (`0xFF`) stops sending until the next valid non-idle media
message. Invalid media payloads are logged and leave the previous text running.
Before the first media message, no text frames are sent.

`DISPLAY_TYPE` in `main/ble_endpoint.c` selects the library's 8- or 10-character
display type and the matching scroll width; the default remains MID10.
All MID operations stay on the existing display task. Refresh timing is best-effort
if a synchronous driver call blocks or the hardware does not acknowledge frames.

The standalone host test in `test/test_media_display.c` exercises refresh deadlines,
both widths, scroll pauses, media decoding, replacement/Idle behavior, and clock
wraparound. Compile it together with `main/media_display.c`, adding `main` to the
include path, using a host C compiler with assertions enabled.

## Notes

- The characteristic UUID is derived from the configured service UUID at runtime.
- UUID format must be canonical 128-bit string format:
	`xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx`.