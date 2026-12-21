# Mini1300 firmware 2.4.6

**English** · [Français](README.fr.md)

> [!NOTE]
> **Talk about the Mini1300:** a dedicated group already exists on [groups.io · Analyzer-EU1KY](https://groups.io/g/Analyzer-EU1KY). I am also starting a small [Discord community](https://discord.gg/JJGGTY7WpZ). I don't know if I can keep it alive, but for lack of anything better, let's try to find other enthusiasts there.
> I am not a ham radio operator and not an electronics expert.

Firmware for the **Mini1300** antenna analyzer (0.1–1300 MHz, STM32F746G-Discovery, Si5351).
Based on EU1KY AA v3, DH1AKF and KD8CEC 1.0A, the version shipped on the commercial units. TomZ edition.

| Original 1.0A | 2.x |
|---|---|
| ![Original main menu](docs/img/menu_original.png) | ![2.x main menu](docs/img/menu_v2.png) |

## Download

- **Firmware 2.4.6**: [mini1300-2.4.6.bin](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/mini1300-2.4.6.bin) · [release notes](https://github.com/thomz0r/mini1300-firmware/releases/tag/v2.4.6)
- **Help for the SD card**: [help-en.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-en.zip) · [help-fr.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-fr.zip), or Settings > Update
- **[Web flasher](https://thomz0r.github.io/mini1300-firmware/flasher/)** (Chrome or Edge): installs 2.4.6, or goes back to 1.05 or 1.0A.
- **Manual** (2.4.2, PDF): [English](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.2/mini1300-2.4.2-manual-en.pdf) · [Français](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.2/manuel-mini1300-2.4.2-fr.pdf). The built-in help covers every screen.
- **Desktop app** (Mac, Linux, Windows): [mini1300-app](https://github.com/thomz0r/mini1300-app), sweeps, Smith chart, live screen, network or USB.

A **microSD card is required**: settings and calibrations are kept in `/aa`, the help in `HELP/EN` or `HELP/FR`.

### SD card without Ethernet

1. Get the card on a computer: take it out and use a card reader, or open **Settings > USB Transfer**, plug a USB
   cable into the board's **USB HS** port (not the ST-Link port) and tap *Start USB*.
2. Unzip [help-en.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-en.zip) or [help-fr.zip](https://github.com/thomz0r/mini1300-firmware/releases/download/v2.4.6/help-fr.zip) at the root of the card. It creates `HELP/EN` or `HELP/FR`.
3. Eject the drive, then tap *Done* (or put the card back). Choose the language in **Settings > Help**.

The `/aa` folder (settings, calibrations, snapshots) is created at start-up: don't delete it, back it up.

## New in 2.4.6

Band sets in Multi SWR, a new Find Freq. and a frequency calibration. Your settings and calibration are kept.

- **Multi SWR > band sets** (new): 8 ready-made sets (HAM HF, LF, VHF-UHF, CB, PMR / LPD, LoRa / ISM, marine and air, broadcast) and up to 10 sets of your own, of 12 bands, named after an antenna. Each set of yours keeps its OSL file and its last check, shown in grey. Curves or list view.
- **Find Freq.** redone: *My range* (kept on the SD card), *Band set*, *All HF*, *Repeat*, *Show spectrum* and *Self-test*. The band and channel are shown, and the image side of the mixer is checked.
- **Calibration > Frequency calibration** (new): trims the Si5351 crystal, in ppm, with a signal of known frequency, for example a PMR446 talkie. The calculation is shown line by line, with *Save* and *Undo*.
- **Find Freq.** reminds you once per start while the frequency is not calibrated.
- A negative Si5351 correction is now read right.
- The automatic update no longer replaces the help of a newer firmware.
- Help pages updated (Multi SWR, Find Freq., Calibration, Frequency calibration).


## Highlights

- **Updates from GitHub** over HTTPS: help, pictures, languages, certificates. An orange dot tells you a new firmware is out.
- **Built-in help**: the **?** key opens the page of the screen, in English or French.
- **Reviewed calculations**: TDR step response (running sum), median averaging with 3σ rejection, interpolated crystal Fs and Fp.
- **Step-by-step OSL calibration** that checks each standard.
- **Ethernet**: `mini1300.local`, live screen and remote touch, desktop app, JSON API, audio and PTT.
- **NanoVNA-Saver** over the network (TCP 5025) or USB.
- **Cables**: port extension, electrical length, Line Z0.

## History

<details><summary><b>New measurements, calibration helps (2.4.5)</b></summary>

New measurements and calibration helps. Your settings and calibration are kept.

- **Sweep**: *Ref* freezes the curve in grey to compare before and after a change. The minimum box gives the bandwidth at SWR < 2 and < 1.5, and the Q of the antenna. Orange marks show where the generator changes harmonic.
- **Multi SWR**: 1 to 5 stars for each band, from the worst SWR in the band.
- **Tune SWR**: sound *Down*, *Up* (higher tone as the SWR drops) or *Off*.
- **Single Frequency > Cable** (new): velocity factor measured on a known length, 1/4 and 1/2 wave stub lengths, check of a cut stub.
- **Calibration > Identify** (new): tells whether SHORT, OPEN or LOAD 50 Ohm is connected.
- **Calibration warnings**: band or HW calibration changed since the OSL file, or analyser on for less than 15 minutes (warm-up).
- **HW Calibration**: the load is checked with the calibration in use, no doubtful value shown.
- **Snapshot**: no more text left between the bottom buttons; buttons answer at once.
- Help pages updated (Sweep, Multi SWR, Tune SWR, Single Frequency, Cable, Calibration, Identify, Info).

</details>

<details><summary><b>Simpler settings, easier HW calibration (2.4.4)</b></summary>

Simpler settings and an easier HW calibration. Your settings and calibration are kept.

- **Settings**: two tiles, *Configuration* and *Calibration* (it shows the calibration in use), then the *Device* group (Date/Time, Battery, Update) and the *Information* group (Info, USB Transfer, Help). Snapshots stay on the main menu.
- **Configuration**: three pages instead of six. The kit and cable values moved to *Calibration > Kit and cable*.
- **Expert** (in Calibration, after a confirmation): HW Calibration, hardware values, Oscillator Test, IF spectrum.
- **HW Calibration**: a drawing of the RF board explains the JP8 jumper. On clone boards WORK is a PCB trace: calibrate with a 50 Ohm load on ANT, the load is read before the scan. Original EU1KY boards still use the jumper.
- **USB Transfer**: a drawing shows which socket to use (USB HS).
- **Smaller firmware**: 154 KB less, the main menu and boot pictures are stored as PNG (same picture).
- Help pages updated (Settings, Calibration, Configuration, Expert, HW Calibration, USB, Battery, IF spectrum).

</details>

<details><summary><b>Code review fixes (2.4.3)</b></summary>

Fixes from a full review of the 2.4.2 code. Your settings and calibration are kept.

- **Tune SWR**: says *No clear dip* when the SWR stays high or flat (antenna unplugged), instead of a length hint.
- **S21 Gain**: frequencies above 100 MHz are kept; without S21 calibration the screen says *S21 calibration required* instead of a made-up gain.
- **USB serial port**: starts clean at each connection and no longer hangs when the computer stops reading.
- **OSL files**: a backup is complete or not made; a restore is checked before anything is erased; the factory copy of the HW calibration is never erased; SD card errors shown on screen.
- **Calibration and settings**: OSL tables read within bounds when the lower band limit is raised; a profile made for another band is flagged; damaged settings on the SD card are brought back within limits.
- **Network API**: `/api/config?nscans=` takes the screen values only (1, 3, 5, 7, 9, 11, 15); every route listed in the source.
- Old unused code removed.

</details>

<details><summary><b>Tune SWR, named OSL files, USB serial port (2.4.2)</b></summary>

- **Tune SWR**: finds the resonance (minimum SWR within ±10 %) and tells you to shorten or lengthen the antenna, in %.
- **Sweep**: the cursor goes to the minimum SWR after each sweep (Configuration, *Cursor on min. SWR*), as asked for by users.
- **S21 Gain**: attenuator setting (*Att* key, 0 to 60 dB) added to the displayed gain.
- **Named OSL files**: give each calibration a name, with backups.
- **Settings > Info**: firmware, boards, SD card, calibrations and state, report saved on the SD card.
- **USB serial port** on the board's USB FS socket: same AA-600 / NanoVNA protocol as TCP 5025.
- **Find Freq.** uses the One Band / Spectrum range, with hints on screen. **Configuration**: *Screen and sound* first, Beep at the top. Main menu tiles aligned.
- **RF diagnostics** over the network (`/api/rf`), used by the desktop app.
- **Fixes**: file copies on the SD card, 29 February, OSL calibration at the top of the band.

</details>

<details><summary><b>Calibration menu, web flasher address (2.4.1)</b></summary>

- **Calibration menu**: four tiles with their state, *Not calibrated* in red. HW calibration comes last (first run or expert only).
- **Not calibrated warning** before measuring: *Go calibrate* or *OK, got it*.
- **OSL assistant**: each step shows the Mini1300 with the standard to screw on (SHORT, OPEN, LOAD). No more false "signal jumped" warning at the bottom of the band.
- **Settings > Update**: when a newer firmware is out, *How to install* shows the web flasher address and a QR code.
- **Help**: drawings for the calibrations, in English and French. PDF manuals are no longer copied to the SD card.

</details>

<details><summary><b>Updates from GitHub, new settings screens (2.4.0)</b></summary>

- **Settings > Update** downloads the latest help pages, pictures, languages and root certificates
  to the SD card over HTTPS (Ethernet), automatically when the cable is plugged in, then once a day.
  Each file is checked (SHA-256) before it is installed.
- An **orange dot** at the top right of the main menu tells you a newer firmware is out.
- **Calculations reviewed**: TDR step response and DC point, averaging (median with 3-sigma rejection instead of
  repeated scans), crystal Fs and Fp interpolated, no more TDR hang when going back to the screen.
- **OSL assistant**: reference calibration to check each standard, load value check, contact check, final
  re-plug test, averaging (1, 3 or 5 scans) chosen at the start with the expected duration.
- **Configuration**: settings on pages, each with a short explanation and its factory value; changed values in
  orange; expert settings behind a confirmation; Reset page or Reset all; key beep included.
- **Accu Settings**: same style, factory values 4.20 V full and 3.30 V empty, Set as full calibrates the reading.
- **USB Transfer**: explanation screen, live connection state, Done goes back without a restart.
- **|S21| Gain Calibration**: drawing of the cable to plug, clear state (calibrated, with its date).
- **Defaults**: upper band limit 1300 MHz. The Daylight theme and the thick curves are gone.
- Details, file layout and how to add a language: [docs/UPDATE.md](docs/UPDATE.md).

</details>

<details><summary><b>New look, built-in help (2.3)</b></summary>

- **New look on every screen**: dark theme, smooth curves, large coloured SWR, gauge in Tune SWR.
- **Built-in help**: the **?** key next to Home opens the help page of the screen. Unzip `help-en.zip` (or
  `help-fr.zip`) at the root of the SD card: it creates `HELP/EN`. Choose the language in Settings > Help.
  Without the files, the analyser explains how to install them.
- **Same bottom bar everywhere**: **Home** goes back to the main menu, **Back** goes up one level.
- **Buttons coloured by function**: green starts a measurement, purple sets the frequency or band, teal changes
  the display, orange saves or recalls.
- **Sweep**: one bottom bar with bigger buttons (no more Menu1 / Menu2).
- **Single Freq.**: no more flicker of the progress bar; a big change of impedance shows at once.
- **Battery voltage**: Accu settings are saved when you leave with Home; nothing is shown when the display is off.

</details>

<details><summary><b>Review fixes (2.2-2)</b></summary>

- **OSL assistant**: the load is now checked for its value too. If it reads more than 20 % away from the value set
  in step 1 (with the previous calibration), a warning says so, with Redo or Keep.
- **OSL assistant**: after "Redo all", each standard is checked against the calibration saved on the SD card.
- **HW calibration**: no Save button when the values are out of range (jumper missing).
- **Clock by NTP**: after a failure, a new try 10 minutes later; when the box is ticked, a new sync every 24 hours
  (summer time changes are followed even if the analyser stays connected).
- **Internal clock** (no RTC module): the day changes at midnight, no more 24:00:00.

</details>

<details><summary><b>Calibration assistant, clock by NTP, more robust (2.2-1)</b></summary>

- **OSL calibration, step by step**: a first screen shows the calibration file and the kit values (tap to change
  them); then one screen per standard (short, open, load) says what to connect, with a progress bar, the time left
  and a Stop button. Each standard is checked against the previous calibration (a swapped short and open is
  reported). A final check measures the load at 8 frequencies (R, X, SWR) before anything is saved; connecting the
  short or the open there is recognised too. Cancel at any step keeps the saved calibration.
- **HW calibration protected**: warning screen, confirmation, comparison of the new values with the current ones,
  and backups on the SD card before saving (`errprev.osl`, and `errfact.osl` kept once), with a
  restore button. `/api/cal` shows the calibration state and `/api/oslfile` downloads the calibration files
  (read-only).
- **Clock by NTP**: Settings > Date/Time has a **Set by NTP** button and a box to set the clock automatically when
  the Ethernet is connected (on by default). The time zone is set on the same screen: UTC offset in 15-minute steps,
  and summer time (none, Europe or North America). Server `pool.ntp.org`. Manual entry is still there.
- **I2C bus recovery**: if the Si5351 generator (or the codec, or the touch screen) is left holding the I2C bus after
  an interrupted transfer, the firmware clocks the bus free, resets the I2C peripheral and retries once, instead of
  failing every later write. The number of recoveries is shown in `/api/info` (`i2c_recov`). Idea from the H745
  version of EU1KY, rewritten.
- **Audio DSP from the computer**: while the Audio DSP screen is open, starting the audio in the desktop app sends
  the filtered sound of the screen (what you hear in the headphones) to the computer. The network also keeps working
  in that screen (it used to be silent).

</details>

<details><summary><b>Cable length and Z0 (2.2)</b></summary>

- **Single Freq.**: with an open-ended line, the electrical length is shown in degrees ("Line: 83.0 deg") next to
  MCL and |Z|, when the reflection is strong enough to make sense (|Γ| > 0.9). From the original EU1KY firmware.
- **TDR → Line Z0**: connect a cable with its far end open and touch **Line Z0**. The analyzer finds the frequency
  where the cable is a quarter wave (up to 150 MHz), then measures at half that frequency, where Z = −j·Z0. It shows
  **Z0**, the quarter-wave frequency, the **length** computed with the TDR velocity factor, and a warning if the line
  is lossy. It says so when the far end is shorted, the load is not a line, or the line is too short. Based on an
  experimental function of EU1KY; the search is rewritten (2 % steps, then bisection to 1 kHz).

</details>

<details><summary><b>Small fixes (2.2)</b></summary>

- Audio codec: the audio output is no longer looped back into the measurement input (fix from the original
  EU1KY firmware). Measurements are unchanged within noise.
- On-screen keyboard (snapshot names, WSPR/FT8 fields): backspace now erases the character before the cursor (the
  text shown and the text saved could differ), and typing past the end lengthens the text cleanly (fix from RA4ASN).

</details>

<details><summary><b>No more flicker (2.1)</b></summary>

- The measurement screens used to erase and redraw directly in the picture being displayed, so every refresh
  blinked (the page flipping of the original EU1KY firmware had been commented out in the DH1AKF/KD8CEC line).
  Each update is now drawn in the hidden LTDC layer, then shown at the next vertical blanking: Panoramic,
  Single Freq., Tune SWR, Multi SWR, S21 tracking, L/C meter, frequency counter and TDR.
- As in the original EU1KY firmware, each display layer sits alone at the start of its own SDRAM bank, so drawing
  and data accesses no longer disturb the bank being read by the display.
- Multi SWR: a line's SWR value no longer disappears while it is being measured.
- Sweep: the cursor frequency is shown in MHz (it was in kHz, without unit).
- Button labels too wide for their button are drawn in a smaller font instead of not at all ("Ham Bands" in Find Freq.).

</details>

<details><summary><b>Fixes from the official EU1KY firmware 1.05 (2.1)</b></summary>

- **Single Freq.**: the reactance was wrong when close to zero (series X shown as more than 5 k, parallel X undefined).
- Two strings too short (Voice Keyer status, snapshot list), and one more in the S21 screen (AUTO SPEED).

</details>

<details><summary><b>Network (2.0)</b></summary>

- Ethernet on the Discovery board's RJ45: **DHCP**, the address is shown at the bottom of the main menu, and the
  analyzer also answers as **`mini1300.local`** (mDNS).
- **Serial protocol over TCP, port 5025**: AA-600 and NanoVNA commands, so **NanoVNA-Saver connects directly**
  (TCP mode, analyzer address, port 5025). 101 points in 1.75 s.
- **Light JSON API** over HTTP (no web page inside the firmware): sweep, single-frequency measurement, generator,
  settings, **live screen** and **remote touch**.
- **Desktop app** ([mini1300-app](https://github.com/thomz0r/mini1300-app), Python 3, no extra module): SWR, R/X/|Z|, Smith chart and return-loss
  plots, ham-band presets, CSV and Touchstone `.s1p` export, single-frequency measurement with equivalent L or C,
  generator control, and the **Mini1300 screen live**: a click on it is a touch on the analyzer, so every function,
  sub-menus included, can be used from the computer.

| Sweep | Remote screen |
|---|---|
| ![Sweep in the app](docs/img/app_sweep.jpg) | ![Live screen in the app](docs/img/app_screen.jpg) |

Measurements over the network (like over the serial port) run only while the main menu is displayed;
the remote screen and touch work everywhere. The API is documented at the top of `Src/net/httpd_mini.c`.

</details>

<details><summary><b>Audio and PTT over the network (2.0)</b></summary>

- **Audio / PTT** tab in the app: the sound picked up by the Mini1300 plays on the computer, and the computer's
  microphone goes out of the headphone jack while transmitting (same wiring as the Audio DSP and Voice Keyer
  functions). PTT is the PB4 output, driven by mouse or space bar, hold or toggle.
- Safety: PTT drops if the stream stops for 0.4 s; the network audio mode ends with its Exit button, from the app,
  or after 10 s without the computer. Measurements are unchanged afterwards.
- **PTT only** (`/api/ptt`), usable in any screen, must be renewed before its delay (2 s by default) or it drops.
- Protocol: UDP port 5026, see `Src/net/netaudio.c`.

</details>

<details><summary><b>Fixes from the official EU1KY firmware 1.04 (2.0)</b></summary>

- **SD card**: no more lock-up in the SD DMA callbacks while saving or reading files.
- **Memory**: the work buffers of the TDR, Track spectrum, FFT, Spectrum, LC measurement and sweep screens, and of
  the BMP decoder, now come from the 2 MB SDRAM heap instead of the small internal heap (no more silent overflow).
- **BMP**: the original header parsing of the BMP decoder is restored.
- **Snapshots**: screens are cleared with the theme background colour instead of black.
- **Touchstone**: new `Z RI R 50` format for `.s1p` files saved with a sweep snapshot (setting `S1P FILE TYPE`).

</details>

<details><summary><b>NanoVNA-Saver and cable compensation (1.0C)</b></summary>

- **NanoVNA-compatible shell** on the USB serial port (and on TCP 5025 since 2.0): `info`, `version`, `sweep`,
  `scan` with output mask, `frequencies`, `data`, `bandwidth`, `pause`, `resume`, `cable`.
  Over USB, `tools/nanovna_pont.py` bridges the port to TCP for NanoVNA-Saver.
- **Port extension**: a coax length (0–3000 cm, `CABLE_LEN` setting or `cable N` command) is removed from every
  measurement, using the TDR velocity factor. You read the antenna itself, not the antenna plus its feed line.

</details>

<details><summary><b>Modern interface (1.0D–1.0F)</b></summary>

- Anti-aliased **Roboto** fonts (4-bit) in place of the old bitmap fonts.
- New main menu: one vivid colour per function, white vector icons, rounded tiles, cleaner status bar.
- Rounded, filled buttons in all sub-screens; new image buttons (Home, Zoom, Scan, Freq, Snapshot).
- Full-screen boot image built into the firmware (no SD file needed).
- All graphics are generated by Python scripts in `mac/` (`genfonts.py`, `menu/genmenu.py`, `menu/genboutons.py`,
  `logo/genlogo.py`), so the look can be changed and rebuilt.

![Boot screen](docs/img/boot.png)

</details>

<details><summary><b>Bug fixes (1.0B)</b></summary>

Found by a review of the 1.0A sources; also proposed upstream
([maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf PR 4](https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf/pull/4)).
- **Phase averaging**: phases near ±180° were averaged as plain numbers and gave ~0°, so reactance could flip sign on
  high-SWR loads. Phase is now unwrapped before filtering.
- **Calibration (OSL) interpolation** read one entry past the table at the top of the band and used the wrong
  frequencies; it now interpolates between the exact calibration points.
- **Endless re-measure loop** with no signal; now bounded to 3 retries.
- **UART debug output** could overflow its buffer; the transmit-complete interrupt was never really disabled.
- **AA-600 protocol**: a spurious `ERROR` after each CR+LF command; out-of-band `fq` and huge `frx` now rejected.
- **miniVNA emulation**: amplitude and phase clamping was wrong (the amplitude clamp overwrote the phase).
- **Audio**: status flags shared with DMA interrupts were not `volatile`.
- Functions that did not always return a value, strict-aliasing violations, a pointer decremented instead of its
  value (`adf4350.c`), and other small fixes. FFT initialised once and power computed without `sqrt`/`powf`.

</details>

<details><summary><b>Stability and remaining screens (2.0 update)</b></summary>

- **Crashes fixed**: some original screens (Single Freq., Find Freq.) drew outside the screen; an empty rectangle
  gave a negative size, hence a huge fill that overwrote the network memory. Drawing functions are now clipped to the
  screen, and a guard zone separates the display from the Ethernet buffers.
- **Colourful theme extended** to Settings and its sub-screens (Colours, Configuration, Calibration, Accu), Quartz,
  TDR, RF Generator and Snapshots: title bar, dark background, rounded buttons.
- **Network code review**: abandoned HTTP connections are always released (the API can no longer lock up), no
  more "SYSTEM HALTED" when the cable length is set remotely without an SD card, requests started by other web
  sites are refused (firmware and app), overflow fixed in the battery display.

</details>

<details><summary><b>Memory (2.0)</b></summary>

Calibration tables and work buffers moved from internal RAM to SDRAM, freeing 263 KB for the network stack.

</details>

## Versions

| Version | Content |
|---|---|
| 1.0A | original KD8CEC firmware (branch `original-1.0A`, identical to maker99 `version1.0A`) |
| 1.0B | bug fixes from the code review |
| 1.0C | NanoVNA-compatible shell, port extension (cable compensation) |
| 1.0D | anti-aliased Roboto fonts, new main menu, rounded buttons |
| 1.0E | neon style (trial), full-screen boot image |
| 1.0F | colourful theme: one vivid colour per function |
| 2.0 | **Ethernet**: DHCP, `mini1300.local`, protocol on TCP 5025, JSON API, desktop app with remote screen; **audio and PTT over the network**; EU1KY 1.04 fixes |
| 2.1 | **no more screen flicker** (LTDC double buffering, one SDRAM bank per layer); EU1KY 1.05 fixes |
| 2.2 | cable electrical length (deg) and **Line Z0** measurement (EU1KY); audio codec loopback off; on-screen keyboard backspace fixed (RA4ASN) |
| 2.2-1 | I2C bus recovery (Si5351, codec, touch screen); Audio DSP heard from the computer; step-by-step OSL calibration, protected HW calibration; clock by NTP |
| 2.2-2 | review fixes: OSL load value checked, no HW save out of range, NTP retry and daily sync, internal clock midnight |
| 2.3 | new look on every screen; built-in help on the SD card (EN, FR); one bottom bar (Home, Back, ?); buttons coloured by function |
| 2.4.0 | updates from GitHub (help, manuals, certificates, new-firmware dot); calculations reviewed (TDR, averaging, crystal); safer OSL assistant; new Configuration, Accu, USB Transfer and S21 calibration screens |
| 2.4.1 | Calibration menu in four tiles with their state; *not calibrated* warning before measuring; OSL assistant drawings, no false jump warning; web flasher address and QR code when a new firmware is out; calibration drawings in the help |
| 2.4.2 | Tune SWR: shorten or lengthen; cursor on the minimum SWR; S21 attenuator; named OSL files; Settings > Info; USB serial port; RF diagnostics over the network |
| 2.4.3 | code review fixes: Tune SWR *No clear dip*; S21 above 100 MHz and *calibration required*; USB serial port recovery; safe OSL backups and restores; SD settings bounded; old code removed |
| 2.4.4 | simpler Settings; Expert in Calibration; HW calibration with a 50 Ohm load on clone boards; USB Transfer drawing; firmware 154 KB smaller |
| 2.4.5 | Sweep Ref curve, bandwidth and Q, harmonic marks; Multi SWR stars; Tune SWR sound up or down; Cable page (velocity factor, stubs); Calibration Identify and warnings; Snapshot fixes |
| **2.4.6** | Multi SWR band sets; Find Freq. redone; Frequency calibration (crystal trim) and its reminder; negative Si5351 correction fixed |

Each version has a git tag. Binaries are attached to the GitHub releases. Branch `upstream-fixes` holds the
generic fixes only, on top of the original 1.0A.

## Flashing

**Easiest: the [web flasher](https://thomz0r.github.io/mini1300-firmware/flasher/)** (Chrome or Edge on a computer, nothing to install):
it shows where to plug the cable, backs up the installed firmware, flashes the firmware and checks the write. It offers
2.4.6, EU1KY 1.05 and the original 1.0A. Keep the
Mini1300 on its charger during the whole operation.

From the command line:

**Back up the original flash first** (for example `pyocd cmd -t stm32f746nghx -c "savemem 0x08000000 1048576 backup.bin"`). Then:

```bash
pyocd flash -t stm32f746nghx --base-address 0x08000000 mini1300-2.4.6.bin
```

Copying the `.bin` onto the ST-Link `DIS_F746NG` (or `ST-LINK`) drive gave us an incomplete write: always read the flash back to
check. On macOS the ST-Link V2-1 virtual serial port (2016 firmware) stalls on bursts from the Mac: the tools send
byte by byte, and after a flash or debugger reset the USB cable must be unplugged and plugged back.

## Building (macOS)

Requires ARM GCC 10.3-2021.10, by default in `../outils/`, otherwise set `ARM_TOOLCHAIN` to its `bin` folder.

```bash
./build.sh          # builds bin/Release/F7Discovery.elf.bin
./build.sh clean
```

`mac/genmake.py` generates `Makefile.mac` from the EmBitz project `F7Discovery.ebp`.

## Credits and licence

- EU1KY Antenna Analyzer V3: https://github.com/EU1KY/eu1ky_aa_v3 (Yury Kuchura, EU1KY)
- Modifications by DH1AKF and KD8CEC (Ian Lee, http://www.hamskey.com)
- 1.0A mirror: https://github.com/maker99/antennaanalyzer-eu1ky-kd8cec---dh1akf
- Roboto fonts (Google), Apache 2.0 licence
- LwIP 2.1.3 (Adam Dunkels and contributors), BSD licence (`Src/net/lwip/COPYING`)
- SD, memory, BMP, snapshot and Touchstone fixes taken from EU1KY firmware 1.04
- Mbed TLS 3.6 (Arm and contributors), Apache 2.0 licence, for the HTTPS updates
- 1.0B–2.4.6 changes: TomZ

Licence: GNU GPL v3 (see `LICENSE`). Some original files also carry their author's WTFPL licence.
