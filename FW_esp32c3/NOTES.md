# Railway crossing gate: notes for continuing

Firmware for the ESP32-C3-WROOM-02 on our own PCB (`../hw`, KiCad). ESP-IDF 6.1.
Last update: 2026-12-29.

## Status

| Part | State |
|---|---|
| Lights, sensors, sound, servo | tested on the first board |
| Train logic, gate sequence, web page | written; first try on the board looks good |
| Second gate | being assembled |
| ESP-NOW link, master/slave | written and simulated on a PC, **not tested on boards** |

Worth checking on the board: all three track modes, the time limit, WAV upload,
settings after restart, new train while the gate is opening.

## Build and flash

1. Connect a USB-serial adapter to J3 (3.3 V signals, TX/RX crossed, GND).
2. Hold SW1, press and release SW2, release SW1.
3. `idf.py -p COM12 flash monitor` (the port may differ)

`sdkconfig.defaults` holds the settings the firmware needs: own partition table,
1 ms tick, no USB console (sensors use the USB pins).

## Configuration page

SW1 switches the access point on and off. WiFi `RailwayGate-XXXX`, password
`railway123` (`AP_PASSWORD` in `web.c`), page `http://192.168.4.1`.

XXXX is the end of the chip's WiFi MAC address. It is different for each gate
and never changes, so write it on the gate.

## Source files (`main/`)

| File | Purpose |
|---|---|
| `main.c` | start, button |
| `control.c` | 2 ms loop: sensors, train logic, gate |
| `board_pins.h` | pinout |
| `settings.c/h` | all settings, stored in NVS |
| `sensors.c`, `passage.c` | filter and edges; one train passing one sensor |
| `train_tracker.c` | trains on a one-way track, with counting |
| `mode_one_way.c`, `mode_single_track.c`, `mode_two_tracks.c` | the three track options |
| `crossing.c` | selects the option, sends start/stop to the gate |
| `gate.c` | closing gate sequence |
| `lights.c`, `servo.c`, `audio.c` | hardware |
| `link.c`, `radio.c` | connection of the two gates |
| `web.c`, `index.html` | access point and page |

## Decisions

- A new train while the gate is opening closes it at once, without the waiting time.
- Mute when closed only silences the sound. It keeps running, because the red
  lights follow its position.
- An interrupted WAV upload falls back to the built-in sound.
- Lost train: after the time limit (default 60 s, 0 = off) back to IDLE.
- Trains are counted. Two trains closer than "train end" time count as one.
- One track, both directions: trains may follow each other, but not come
  against each other.

## Hardware notes

- Red right (GPIO8) and white (GPIO2) are on during reset, because of pull-ups.
- J2: 1 GND, 2 +5V, 3 STOP_2, 4 START_2, 5 STOP, 6 START. Active = 0.
- J4 servo: 1 signal, 2 +5V, 3 GND. J5 speaker: neither pin may touch GND.
- The 5 V converter U1 is not fitted in the schematic. Then JP1 pads 1-2 are
  bridged and J1 gets **5 V only**.
- LED resistors: 200R (red) and 330R (white). The PCB file was updated to these
  values on 2026-12-29.
- Amplifier: the PCB file now has the chip U6 with C15 and C16 fitted and the
  module U4 not fitted. Fit only one of U4 and U6, they share the same signals.
- Speaker 1 W / 8 ohm: volume max 85 % with JP2 open.

## Second board

Flash the same firmware. Test lights, sound and servo from the page with
"Test: close" before mounting the gate. Set its own servo UP and DOWN positions.
Then set it to slave with the same pair number as the first gate.

## ESP-NOW link

Files: `link.c` (what is sent and how the slave behaves), `radio.c` (WiFi, ESP-NOW).

- One gate is master (has the sensors), the other slave. Set on the page, together
  with the same pair number in both gates. Default is master, pair number 1.
- The master repeats the wanted state and the shared settings: 5 times per second,
  and every 10 ms for 0.3 s after a change.
- A change is announced 60 ms ahead with the remaining time, so both gates start
  together. During the sequence the gates are not synchronised, each uses its own
  clock. Correct it only if a difference is visible or audible.
- Never sent: role, pair number, servo UP and DOWN, uploaded WAV (upload the same
  file to each gate).
- Signal lost for `link_lost_ms` (default 3 s): the slave opens and goes to IDLE.
  When the master is heard again, the slave follows it again.
- "Test: close" on the master moves both gates, on the slave only the slave.
- Both gates need the same firmware. After adding or renaming a setting, flash both.
- WiFi is on all the time. The button only adds the access point.

If the radio is not reliable, the board is prepared for a serial link (J6; U5
and R67-R69 are not fitted). It uses the same UART as the console.
