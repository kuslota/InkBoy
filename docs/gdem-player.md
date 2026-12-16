# GDEM0189T61 player

An optional InkBoy build for the 200 × 152 GDEM0189T61 panel on the same board. Games run at native 160 × 144 in all three display modes. The standard 1.54-inch build is unchanged.

## How it fits together

InkBoy still draws a 200 × 200 canvas. The SSD1681 driver in `esp32-ws154` has a second panel profile that shows canvas rows 24 to 175, so the game loop, menus, dithering and grayscale planner are shared. `INKBOY_GDEM_PLAYER` builds the module with `WS154_PANEL_GDEM0189T61`, which selects that profile and the grayscale and cleanup values for this panel.

Gate and source voltages are always the panel's factory ones. Fast modes load the 1.54-inch partial waveform and its end option (register 0x3F = 0x02). Voltages come from the factory full-refresh set, whose VCOM is 0x36 (about -1.35 V). The factory partial set reads back VCOM 0x00, which faded blacks and grays within a second of play. The factory end option adds two frames to every scan, 60 ms instead of 20 ms at 50 Hz.

### Even blacks

The first fast scan after a full refresh fades the blacks that refresh drew, most at the top edge, far from the driver chip. They then stay that way until something redraws them. Blacks drawn by fast scans do not fade. So the driver drives the blacks once more before the first fast image: 8 scans in grayscale, 3 in dithered mode, about 50 to 60 ms. The controller still holds the refreshed image, so this needs no extra memory (register 0x21 = 0x84).

### Darkness

Settings > Display > Darkness has five levels and is saved. It only changes VCOM for the fast modes, from the next scan.

| Level | VCOM code | Voltage | Light gray | Dark gray | Black |
|---|---|---|---|---|---|
| 1 lightest | 0x18 | -0.6 V | 103 | 83 | 41 |
| 2 | 0x20 | -0.8 V | 99 | 79 | 40 |
| 3 | 0x2A | -1.05 V | 94 | 75 | 39 |
| 4 factory | 0x36 | -1.35 V | 89 | 72 | 37 |
| 5 darkest | 0x44 | -1.7 V | 82 | 66 | 36 |

The last three columns are camera readings of one test pattern (0 is black, white reads about 155). Level 3 is interpolated from a reading at 0x28. The panel is rated for -0.2 to -3.0 V, but at -0.2 V resting blacks faded within 16 seconds, so the range starts at -0.6 V.

Not available on this panel: logo borders, fill view, the FPS strip (they need rows outside the panel) and the two grayscale options that lower drive voltages.

## Build and flash

With ESP-IDF 6.1 activated, from the project root run

```sh
idf.py -B build-gdem-player -D SDKCONFIG=sdkconfig.gdem-player -D INKBOY_GDEM_PLAYER=ON build
esptool --chip esp32s3 write-flash 0x10000 build-gdem-player/inkboy.bin
```

This keeps the partition table and settings. See [Flashing and USB access](flashing.md). Refit the original display before restoring the standard firmware.

## Testing

`python3 components/esp32-ws154/tests/test_gdem0189t61.py` checks that the 1.54-inch SPI trace is unchanged and audits the commands sent to this panel: no gate or source voltage writes, VCOM inside its limits, and the black pass.

Adding `-D INKBOY_GDEM_PROBE=ON` builds a test app that plays a built-in ROM without a controller or card. It uses `roms/big2small.gb` unless `INKBOY_GDEM_PROBE_ROM` names another file. Over USB serial send `d`, `g` or `s` for a 20-second run in dithered, grayscale or standard mode. The `g` run uses the compiled GDEM grayscale Default. Send `b` first for shade
bars instead of the game, `l` for a two-minute run, or `1` to `5` for darkness.
The black strip on the left shows whether resting blacks fade.

Send `4` then `t` for a 20-second grayscale motion sweep at factory Darkness.
The sweep uses the compiled GDEM grayscale Default and powers down the panel
when it finishes.

### Opening against movement

A game opens from a black game area, so its first grays are drawn straight from black. In play most grays are redrawn from other shades, often before the last change finished. With the first GDEM values the opening was much darker than the same screen after walking, and light gray roads stayed light where Link had passed. The Default was retuned on 2026-12-16 with scripted play in Zelda at Darkness 4.

| | First GDEM values | Default |
|---|---|---|
| Doses from K (to D, L, W) | 2, 4, 8 | 3, 4, 10 |
| Doses from D (to K, L, W) | 5, 2, 8 | 5, 3, 6 |
| Doses from L (to K, D, W) | 4, 3, 6 | 6, 3, 5 |
| Doses from W (to K, D, L) | 8, 4, 3 | 9, 4, 2 |
| HOLD mask | 50791 | 33891 (only K→D and D→L hold) |
| Completed returns | L→K→L -1, D→W→D +1, L→W→L +1 | L→K→L -2, D→K→D -1, L→D→L -1 |
| Interrupted returns | L→K→L 150% | L→K→L 150%, D→W→D 150%, L→W→L 200% |

The first pulses toward white move the ink most, but the driver counts every pulse the same. A gray pulled back from a half-finished white therefore needs the stronger interrupted returns.

Shade error after walking a route that was not used for tuning, against the same screen freshly opened. It is the RMS over 8 × 8 tiles at two stops, on a scale where the black border is 0 and the white case 100:

| Graphics | First values, dark / light gray | Default, dark / light gray |
|---|---|---|
| Performance | 20 / 18 | 5 / 7 |
| Balanced | 17 / 19 | 4 / 8 |
| Quality | 12 / 14 | 3 / 4 |

In the probe, trails behind a moving patch fell from 7.1 to 2.0 on average and the longest smear from 3 px to 1 px. The still-image test got worse, from 3.8 to 5.4, because L→K→L lands 20 too dark there. With that return at -1 it lands 7 too dark, but the walked road stays 11 too light instead of 4.5. The dark mark did not show in Zelda, neither where Link had stood for three seconds nor after closing the inventory.

Cleanup doses (black pulses, then light and dark return) were swept on the new Default. Quality uses 6, 3 and 2. Balanced keeps 2, 2.5 and 1. Every neighboring value tried was worse.

### Grayscale calibration probe

Send `c 2 4 6 3 2 3 58983 0` followed by Enter for the inherited
1.54-inch calibration. The fields are K→D, K→L, W→D, W→L, D→L, L→D, HOLD
mask and span. Values are decimal.
Individual doses must be 1–12, and the HOLD mask must include the diagonal.
Use span 1 or 2 to compare offsets across six columns: −span, −ceil(span/2),
0, 0, +ceil(span/2), +span. Doses are clamped to 1–12. Span 0 applies the
baseline to all columns simultaneously. This changes probe settings only.

The first four columns are K/D/L/W references, seeded from black using the
command's K→D and K→L doses. The six remaining columns show, from top to
bottom, W→D, W→L, K→D, K→L, D→L, L→D, D→K→D and L→W→L. Sources and
intermediate states settle before the next stage. The probe logs each stage
and powers down before `CAL_DONE`; photograph the settled image then, with
fixed exposure and angle. `CAL_DONE error=0 off=0` indicates success. A run
times out after 120 seconds. Choose existing probe darkness with `1`–`5`
before `c`; this selection is temporary. Compare references within each photo;
D/L references themselves depend on the command's K→D/K→L doses.

### Matched grayscale calibration

Use `m 3 4 4 2 3 3 33891 0 -1 0 0 -2` to reproduce the GDEM Default.
The six direct doses and HOLD mask have the same order as in `c`. Keep span at
0. The optional signed fields are completed-return adjustments for D→K→D,
L→W→L, D→W→D and L→K→L, in that order. Omitting them uses the inherited
adjustments of 0, 0, 0 and −1. `m 2 4 6 3 2 3 58983 0`
is the 1.54-inch set for the same routes. Doses not listed, such as D→K, come
from the Default preset.

Each run seeds the display from black. After the four K/D/L/W reference
columns, the six test and control columns are ordered test, control, control,
test, test, control. From top to bottom the test routes are W→D, W→L,
D→W→D, L→K→L, D→L, L→D, D→K→D and L→W→L. Each control goes directly from
black to the row's final shade and stays there. Each stage settles before the
next begins.

The results from here to the end of Motion were measured before the Default was retuned, see Opening against movement. "GDEM Default" there means the first GDEM values.

Scores below are the mean absolute difference in 8-bit camera luma between a test patch and its neighboring control, on one panel at Darkness 4. Lower means the same gray looks the same whatever shade came before it.

| Calibration | Mean difference |
|---|---|
| 1.54-inch values | 5.8 to 7.4 |
| Plus one pulse on W→D, D→W→D and L→W→L | 2.6 to 3.3 |
| Plus one pulse on D→K | 2.8 to 4.5 |
| Plus fuller white and black | 2.6 to 2.8 |
| Plus faster W→D, see Motion (GDEM Default) | 2.9 to 3.3 |

| Route | 1.54-inch values | GDEM Default |
|---|---|---|
| D→W→D | +12.8 | -5.3 |
| L→W→L | +12.8 | -3.9 |
| W→D | +5.6 | 0.0 |
| D→K→D | +6.9 | +2.8 |

The last three rows of the first table were measured on 2026-12-16 in alternating runs.

Four D→K pulses stop short of full black, so dark gray came back too light. One pulse less on the way back overshoots to -17. Six D→K pulses reach -4 and delay black further. One more pulse on L→K, W→L, W→D or the L→K→L return also made its own route worse, so this is the best whole-pulse setting found.

### White

Every grayscale session starts with the game area drawn black by the full refresh. White is then lifted out of black with fast pulses, so it is darker than the margins, which the two-second refresh made white. Camera luma below full-refresh white (about 170), from the `w` command:

| Pulses | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|
| K→W | 28 | 22 | 21 | 16 | 16 | 12 | 13 | 6 |
| D→W | 22 | 18 | 18 | 14 | 14 | 12 | 11 | 6 |
| L→W | 18 | 16 | 15 | 12 | 12 | 10 | 10 | 6 |

These routes send two pulses per image, so 8 take as long as 7 and 6 as long as 5. The Default uses K→W 8, D→W 8, L→W 6 and W→K 8. Only D→W gets slower, by one image. K→W 12, D→W 10, L→W 10, W→D 8 and W→L 4 bring white about 7 levels closer still with a mean gray difference of 3.0 to 3.2, but need two more images for K→W. Their fast motion has not been compared.

### Motion

In the moving-patch test (`u` is the 1.54-inch set, `v` the Default), measured before the white change, the trail a white patch leaves on dark gray fell from +14 to about 0, on light gray from +9 to about -3, and the one a black patch leaves on dark gray from +15 to +12.

The probe's `f` command takes the HOLD mask, the 12 doses in the order K→D, K→L, K→W, D→K, D→L, D→W, L→K, L→D, L→W, W→K, W→D, W→L, and the completed returns D→K→D, L→W→L, D→W→D, L→K→L, L→D→L. It stops a 12-pixel patch mid-flight at 60 pixels per second, so the photo shows the smear a player sees. Measured 2026-12-16, with 28.7 image slots per second:

| W→D setting | Images | Smear behind white on dark gray | Dark gray left behind (untouched: 67) | Mean gray difference, still |
|---|---|---|---|---|
| 7 pulses, one per image (HOLD on, old Default) | 7 | about 18 px | 77 | 2.6 to 2.7 |
| 4 pulses, two per image (HOLD off, Default) | 2 | about 4 px | 69 | 2.9 to 3.0 |

W→D is the only long smear. The other routes clear within a few pixels but can leave a tint. Five paired pulses overshoot W→D by 8. With four, keep the D→W→D return at +1.

HOLD off was then tried on the other routes that have it on. The Default's mean difference in the same runs was 2.9 to 3.3:

| Route, HOLD off | Images | Result |
|---|---|---|
| L→D, 2 pulses | 1 instead of 3 | Mean 2.8 to 3.2 and a trail 4 above untouched instead of 8. Works, but not used by the Default |
| K→L, 3 pulses | 2 instead of 4 | L→K→L misses by -9 with the return at -1 and by +17 at 0 |
| W→L, 2 pulses | 1 instead of 3 | L→W→L misses by -10 with the return at +1 and by +14 at 0 |
| K→D | 1 instead of 2 | One pulse gives 55 and two give 92, instead of 74 |
| D→L | 1 instead of 2 | One pulse is 25 too dark, two are 14 too light |

When photographing a fullscreen QuickTime preview, discard the first screenshot after a pause. It can be several seconds old.

## Status

On 2026-12-15 a game ran for 20 seconds in dithered and two minutes in grayscale mode without errors, and resting blacks stayed even. On 2026-12-16 the grayscale doses were calibrated on one unit at Darkness 4. The retuned Default then walked through Zelda for 68 seconds in each graphics profile at about 29 images per second without errors. Sessions over two minutes, temperature behavior and power use remain untested.
