# GDEM0189T61 first light

This standalone build performs one OTP-based full refresh of a 200 × 152 test pattern. The register sequence follows the [Good Display GDEM0189T61 vendor sample](https://www.good-display.com/companyfile/2150.html), including descending Y addressing and full-refresh control 0xF7. It does not start the player or configure touch. The normal build remains the default.

With ESP-IDF 6.1 activated, from the project root run

```sh
idf.py -B build-gdem-first-light -D SDKCONFIG=sdkconfig.gdem-first-light -D INKBOY_GDEM0189T61_FIRST_LIGHT=ON build
```

Hold BOOT before connecting USB and release it after entering ROM download mode. If the battery is powering the board, a real reset or power cycle with BOOT held is needed. See [Flashing and USB access](flashing.md).

If the installed partition table matches this project, flash only the app to preserve settings

```sh
esptool --chip esp32s3 write-flash 0x10000 build-gdem-first-light/inkboy.bin
```

For a full flash of the bootloader, partition table, OTA data and app, run

```sh
idf.py -B build-gdem-first-light flash
```

A full flash can change the installed partition data. The build directory contains `flash_args` and the referenced images.

After boot, open the USB serial port at 115200 baud. Send `?` to confirm the first-light image is ready without activating the panel. Send uppercase `P` to perform one full refresh. The firmware sleeps the controller, cuts panel power and enters deep sleep. BOOT wakes it to the waiting state. Inspect the panel and serial result before another trial. The border should be continuous, with four distinct corner markers and a central striped bar. A BUSY timeout aborts and attempts to cut panel power.

For gameplay, see the [GDEM0189T61 player](gdem-player.md). Refit the original display before restoring standard firmware. Build without the first-light option in a separate build directory and flash its app image. The first-light photo showed a continuous border and distinct markers. Motion quality and repeated refresh behavior require separate testing.
