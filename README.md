# Quale Machine

A light and rhythm app for a group dancing, singing and chanting. It runs in Chrome on a Mac.

Open it at https://kevinpatrickfield-hub.github.io/quale-machine/

**Pulsing light can trigger seizures in some people.** Ask everyone in the room first, and read the note the app shows before each session.

`index.html` is the whole app. `sw.js` lets it open without internet and fetches the newest version each time it is opened. Whatever is on `main` is live.

`elecrow/` is the touchscreen controller for an Elecrow CrowPanel 7.0" Basic (ESP32-S3). The app installs it from its setup page, over the USB cable. The program's source is in `elecrow/source/`, and `build.sh` there makes the pieces the app installs. The installer uses Espressif's esptool-js (Apache 2.0), the program uses LovyanGFX and the Arduino core for ESP32, and its letters are Barlow (SIL Open Font License). The app’s playing screen uses Barlow too.
