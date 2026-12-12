# mannequin-esp32cam

An AI-Thinker ESP32-CAM provides live video from a mannequin research setup to a browser on the local network. The ESP32-CAM hosts the web interface and streams directly to a researcher's device during a session. The sketch and setup instructions here document how to reproduce that integration.

## Demonstration

### ESP32-CAM output

![Still from the ESP32-CAM in the mannequin research setup, with faces masked](docs/images/camera-output.png)

The ESP32-CAM captured this frame during the mannequin trial. Faces are masked in both screenshots.

### Website example over Tailscale

![Research website with an embedded camera feed and controls to open the stream, go full screen, and adjust camera settings](docs/images/tailscale-website-example.png)

The research dashboard illustrates how the camera feed can appear in a separate website when the browser can reach the stream over Tailscale. A subnet router on the camera's local network can give authorized devices on the tailnet access to the ESP32-CAM. If the dashboard uses HTTPS, serve the MJPEG feed over HTTPS through a private relay to avoid mixed-content blocking. [Tailscale subnet routers](https://tailscale.com/docs/features/subnet-routers) · [Browser mixed-content rules](https://developer.mozilla.org/en-US/docs/Web/Security/Mixed_content)

## Features

- Live Motion JPEG (MJPEG) stream and JPEG still capture through the embedded browser interface.
- Browser controls for frame size, JPEG quality, brightness, contrast, saturation, exposure, gain, white balance, image flip and mirror, and flash LED intensity. The sensor determines which controls are visible.
- Wi-Fi reconnection, a local hostname, and a task watchdog for the Arduino loop.

## Get started

### Hardware and software

- AI-Thinker ESP32-CAM with its camera ribbon connected. The standard module specification lists the OV2640 camera. [AI-Thinker product specification](https://d229kd5ey79jzj.cloudfront.net/1205/ESP32-CAM%20Product%20Specification.pdf)
- ESP32-CAM USB programmer base, or a USB-to-UART adapter with 3.3 V logic and a stable 5 V supply for the board's 5V input. A bare board needs a common ground and crossed UART lines from adapter TX to `U0R` and adapter RX to `U0T`.
- A 2.4 GHz Wi-Fi network and a browser on a device that can reach the camera over that network.
- Arduino IDE 2.x and the `esp32` board package by Espressif Systems, version **3.3.8** for the verified build. The board package provides Wi-Fi, mDNS, the camera driver, and the HTTP server. [Espressif installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)

### Install and configure

1. Clone or download the repository. Keep `CameraWebServer.ino` inside the `CameraWebServer/` sketch folder.
2. Add the Espressif package index under **File > Preferences > Additional Boards Manager URLs**, then install `esp32` by Espressif Systems at version `3.3.8` in Boards Manager.

   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

3. In the sketch folder, copy [`secrets.example.h`](CameraWebServer/secrets.example.h) to `secrets.h` and replace the SSID and password placeholders. The local header is ignored by Git.
4. Open [`CameraWebServer.ino`](CameraWebServer/CameraWebServer.ino), select the board and port below, then click **Verify**.

### Arduino IDE settings

| Setting | Value |
| --- | --- |
| Board | AI Thinker ESP32-CAM (`esp32:esp32:esp32cam`) |
| Port | The serial port for the programmer |
| Flash size | 4 MB, set by the board profile |
| PSRAM | Enabled by the board profile |
| Flash mode and frequency | QIO, 80 MHz (board defaults) |
| Partition scheme | Huge APP (3MB No OTA/1MB SPIFFS), the board menu default |
| Upload speed | 460800 baud, set by the board profile |
| Serial Monitor | 115200 baud |

Keep the sketch's [`partitions.csv`](CameraWebServer/partitions.csv) in place. Espressif's build recipes use this file in preference to the menu's partition table. It provides one application slot of `0x3c0000` bytes. [Espressif partition-table guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/tutorials/partition_table.html)

### Upload and open the camera

1. Put the board in download mode if the programmer does not do it automatically. For a bare module, connect GPIO0 to GND and reset the board. Click **Upload**. [Espressif boot mode guide](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html)
2. After upload, remove any GPIO0-to-GND jumper. Open Serial Monitor at **115200 baud** and reset the board. The sketch prints a `[Camera] Ready: http://…` line when it obtains an IP address and starts the server.
3. From a browser on the same local network, open `http://mannequin-cam.local/` or use the address printed in Serial Monitor. Use the IP address if the client cannot resolve the multicast DNS (mDNS) hostname.
4. Select **Start Stream** to see the live view or **Get Still** for a single frame. To open the stream directly, enter `http://<camera-ip>:81/stream`, substituting the address from Serial Monitor.

## System architecture

```mermaid
flowchart LR
    Mannequin["Mannequin research setup"] -->|"Mounted camera"| Sensor["Camera sensor"]
    subgraph Board["AI-Thinker ESP32-CAM"]
        Sensor -->|"JPEG frames"| Server["Embedded HTTP servers"]
    end
    Server <-->|"Wi-Fi station connection"| LAN["Local Wi-Fi network"]
    LAN <-->|"HTTP 80: interface and stills<br/>HTTP 81: live stream"| Browser["Researcher's browser"]
```

The sketch sets up the camera first, then joins Wi-Fi in station mode using the local header. The Arduino loop starts the HTTP servers after the first connection with an assigned IP address. It also advertises `mannequin-cam.local` over mDNS. The hostname lives in [`CameraWebServer.ino`](CameraWebServer/CameraWebServer.ino).

The server on port 80 serves the sensor-specific HTML interface at `/`, reports camera settings through `/status`, and applies changes through `/control`. It also serves JPEG stills at `/capture` and BMP images at `/bmp`. The server on port 81 handles `/stream`. Its handler takes frames from the camera and sends them as successive JPEG parts in a `multipart/x-mixed-replace` response until the stream ends. [HTTP handlers](CameraWebServer/app_httpd.cpp)

## Hardware configuration and pin mapping

[`board_config.h`](CameraWebServer/board_config.h) selects `CAMERA_MODEL_AI_THINKER`, and [`camera_pins.h`](CameraWebServer/camera_pins.h) supplies the GPIO values below. The sketch uses them to initialize the camera driver with a 20 MHz external camera clock and JPEG output. With PSRAM, the driver initializes at UXGA with two frame buffers and uses the latest-frame grab mode. Without PSRAM, it initializes at SVGA with one buffer in internal RAM. After initialization it sets the live view to QVGA (320 × 240) with JPEG quality set to 25 at startup.

| Signal | ESP32 GPIO |
| --- | --- |
| Camera data D0–D7 (Y2–Y9) | 5, 18, 19, 21, 36, 39, 34, 35 |
| XCLK / PCLK | 0 / 22 |
| VSYNC / HREF | 25 / 23 |
| SCCB data / clock | 26 / 27 |
| Power-down | 32 |
| Camera reset | Unassigned (`-1`) |
| Flash LED | 4 |

GPIO0 doubles as the boot mode strap. Release it from GND before resetting into normal operation.

## Changes from Espressif's example

- The board configuration selects AI-Thinker, and the sketch uses stronger JPEG compression at startup. The OV3660 setup also explicitly applies JPEG quality 25.
- Wi-Fi starts without blocking setup. The loop retries about every 15 seconds, resets the Wi-Fi interface on the third retry, and restarts the board after five minutes without a connection.
- The sketch re-registers its mDNS hostname after reconnecting. If registration fails while Wi-Fi is up, it retries every 30 seconds.
- A 30-second task watchdog monitors the Arduino task when initialization succeeds. Camera initialization failure triggers a restart after five seconds.
- This repository moves Wi-Fi credentials into a local header. The HTTP handlers, embedded pages, pin map, and partition table match Espressif's 3.3.8 example.

## Repository structure

| Path | Purpose |
| --- | --- |
| [`CameraWebServer/CameraWebServer.ino`](CameraWebServer/CameraWebServer.ino) | Camera and Wi-Fi setup, mDNS, and recovery loop |
| [`CameraWebServer/app_httpd.cpp`](CameraWebServer/app_httpd.cpp) | HTTP routes, still capture, MJPEG streaming, sensor controls, and LED control |
| [`CameraWebServer/board_config.h`](CameraWebServer/board_config.h) and [`camera_pins.h`](CameraWebServer/camera_pins.h) | Camera model selection and GPIO mappings |
| [`CameraWebServer/camera_index.h`](CameraWebServer/camera_index.h) | Gzipped HTML interfaces for the OV2640, OV3660, and OV5640 sensors |
| [`CameraWebServer/partitions.csv`](CameraWebServer/partitions.csv) | Sketch-specific 4 MB flash partition table |
| [`CameraWebServer/ci.yml`](CameraWebServer/ci.yml) | Upstream example build matrix, preserved for reference |
| [`CameraWebServer/secrets.example.h`](CameraWebServer/secrets.example.h) | Template for the ignored `secrets.h` file |
| [`docs/images/`](docs/images/README.md) | Camera output, website example, and capture guide |
| [`LICENSE`](LICENSE) and [`docs/licenses/`](docs/licenses/arduino-esp32-LICENSE.md) | ESP32 example and upstream licensing texts |

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Verify reports `secrets.h: No such file or directory` | Copy `secrets.example.h` to `secrets.h` beside `CameraWebServer.ino`. |
| Upload stalls at `Connecting…` | Check the port, data cable and UART connections. Close Serial Monitor. Confirm GPIO0 is held low at reset if using a manual programmer. |
| Camera initialization fails or the board keeps resetting | Check the ribbon connector, stable board power, and the AI-Thinker model selection. Read the initialization error at 115200 baud. |
| The board never prints a usable IP address | Check the credentials and 2.4 GHz Wi-Fi availability. |
| The IP address works but the hostname fails | Use the IP address. mDNS may be blocked by network segmentation or client settings. |
| The page loads but the video stalls | Check that TCP port 81 is reachable on the local network. Try a smaller frame size or a higher JPEG quality number for stronger compression. |

## Security and known limitations

- The web interface, live video, stills, and control endpoints use plain HTTP without login. A device that can reach the camera can view the feed or change settings. Keep the camera on a trusted research network and leave ports 80 and 81 unforwarded at the router. Repository visibility has no effect on the board's network access.
- Keep Wi-Fi credentials and compiled firmware images out of Git. The firmware embeds the credentials, and Serial Monitor prints the SSID and assigned address. Review screenshots and logs before sharing.
- The sketch provides live viewing and individual stills. Recording, SD card storage, audio, and cloud services are outside its scope.
- The stream's responsiveness depends on frame size, compression, and Wi-Fi conditions. Frame rate and simultaneous viewer capacity are unmeasured.

## Verification

The sketch compiled with Arduino CLI 1.5.1, Espressif's `esp32` core 3.3.8, and the default `esp32:esp32:esp32cam` board settings. The build reported 1,107,825 bytes of program storage (35% of the board profile's reported budget) and 71,904 bytes of global memory (21%). To reproduce the build with the board core and local header in place, run this from the repository root.

```sh
arduino-cli compile --fqbn esp32:esp32:esp32cam CameraWebServer
```

The screenshots show output from the existing research setup. A fresh upload and live test of the repository build are pending. To test on the board, confirm the address in Serial Monitor, start and stop the stream, retrieve a still, and change a control such as brightness. Check that the page is reachable again after a brief Wi-Fi interruption.

## References and acknowledgments

- Espressif's [CameraWebServer example in Arduino-ESP32 3.3.8](https://github.com/espressif/arduino-esp32/tree/3.3.8/libraries/ESP32/examples/Camera/CameraWebServer) supplies the original sketch and browser interface.
- Espressif's [esp32-camera driver](https://github.com/espressif/esp32-camera) provides sensor initialization and frame capture. The [ESP-IDF HTTP server documentation](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/protocols/esp_http_server.html) describes the server used by the sketch.

The Espressif copyright and Apache-2.0 notice in [`app_httpd.cpp`](CameraWebServer/app_httpd.cpp) are preserved. See the [Apache 2.0 license text](LICENSE) and the [Arduino-ESP32 upstream LGPL 2.1 license text](docs/licenses/arduino-esp32-LICENSE.md).
