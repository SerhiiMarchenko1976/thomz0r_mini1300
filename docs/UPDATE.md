# Updates from GitHub (firmware 2.4 and later)

The Mini1300 downloads its own resources from this repository over HTTPS: help pages, pictures,
languages, manuals and root certificates. It also tells the user when a newer firmware is published.
There is no server to run: the device reads files from `raw.githubusercontent.com`, branch `main`.

## On the device

- **Settings > Update**: *Check now* downloads what changed; a box turns on the automatic check
  (when Ethernet comes up, then once a day; touching the screen pauses it).
- An orange dot at the top right of the main menu means a newer firmware is out. Touch it to open
  Settings > Update, then *How to install*: the screen shows the address of the
  [web flasher](https://thomz0r.github.io/mini1300-firmware/flasher/) and a QR code to scan with a phone.
  The firmware itself is installed with the web flasher, from a computer (Chrome or Edge).
- Files are written only under `/HELP`, `/MANUAL` and `/UPDATE` on the SD card, never in `/aa`
  (settings, calibrations).

| SD card                 | Content                                                   |
|-------------------------|-----------------------------------------------------------|
| `/HELP/<LANG>/`         | help pages and pictures, one folder per language          |
| `/MANUAL/<LANG>.PDF`    | manuals                                                   |
| `/UPDATE/ROOTS.PEM`     | root certificates (Mozilla bundle)                        |
| `/UPDATE/STATE.TXT`     | installed files: SHA-256, size, path                      |
| `/UPDATE/LATEST.TXT`    | latest published firmware seen (for the orange dot)       |
| `/UPDATE/SOURCE.TXT`    | optional: another base URL (fork, tests), one line        |

## Security

- TLS 1.2 (Mbed TLS 3.6), server certificate and host name checked against the root certificates
  in `/UPDATE/ROOTS.PEM`. Without that file (new card), a few roots built into the firmware are used
  (ISRG / Let's Encrypt, USERTrust / Sectigo, DigiCert), enough to reach GitHub and fetch the full bundle.
- Certificate dates are checked once the clock is set by NTP; before the first NTP answer they are ignored.
- Each file is checked against the size and SHA-256 in the manifest before it replaces the old one.
  A new `ROOTS.PEM` must also contain at least 20 readable certificates.
- SD paths must be 8.3 names in capitals under `/HELP`, `/MANUAL` or `/UPDATE`.

## Repository layout

```
device/manifest.txt      index read by the device (generated, do not edit)
device/roots.pem         root certificates, from https://curl.se/ca/cacert.pem (Mozilla)
device/sd/<DIR>/...      optional extra files copied as-is to /<DIR>/... (HELP, MANUAL or UPDATE)
docs/help/<LANG>/        help pages and pictures      -> /HELP/<LANG>/
docs/manual/*-<lang>.pdf manuals                      -> /MANUAL/<LANG>.PDF
docs/flasher/*.bin       firmware binaries (web flasher)
tools/make_manifest.py   builds device/manifest.txt
```

## Manifest format (`device/manifest.txt`)

Plain text, one record per line, fields separated by spaces, `#` starts a comment.

```
mini1300-manifest 1
date 2026-12-15
firmware <version> <repository path of the .bin> <size> <sha256>
note <one line, what the latest firmware brings>
flasher <https address of the web flasher, shown with a QR code when a newer firmware is out>
file <sha256> <size> <repository path> <SD path>
```

The first line must be exactly `mini1300-manifest 1`; a device that does not know the format stops there.

## Publishing

1. Change files under `docs/help`, `docs/manual`, `device/roots.pem`...
2. For a new firmware, copy the `.bin` to `docs/flasher/` and run
   `python3 tools/make_manifest.py --firmware 2.5 docs/flasher/mini1300-2.5.bin --note "What is new"`.
   Otherwise just `python3 tools/make_manifest.py`.
3. Commit and push to `main`. Devices pick it up at their next check (GitHub caches files for about 5 minutes).

### Adding a language

Create `docs/help/<LANG>/` (2 to 8 capital letters, e.g. `DE`), with `LANG.TXT` (first line = language
name) and the pages translated from `docs/help/EN/` (format: `docs/help/LISEZMOI.md`), run
`python3 tools/make_manifest.py`, push. A manual in that language goes to `docs/manual/<name>-de.pdf`.

### Root certificates

```
curl -o device/roots.pem https://curl.se/ca/cacert.pem
python3 tools/make_manifest.py
```

`tools/gen_builtin_roots.py` regenerates the few roots built into the firmware (`Src/net/roots_builtin.c`).
