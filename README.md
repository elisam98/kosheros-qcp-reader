# QCP reader for Android

Verizon converts the voice notes that people send in picture messages (MMS). Whatever the sender's phone
recorded, Verizon's customers get a `.qcp` file: speech in QCELP-13, a codec from the 1990s. Android has
no reader for it, so in Google Messages such a voice note stays at 00:00 and never plays. Owners of
regular Android phones have complained about these files on Verizon's own community forum for years.

This is a small Android media extractor that plays them. It is part of KosherOS, by SafeTelecom.
The source is published at https://github.com/elisam98/kosheros-qcp-reader.

- Put the folder in an Android 16 or 17 source tree and add `libkosqcpextractor` to `PRODUCT_PACKAGES`.
- It installs to `/system_ext/lib64/extractors`. Android loads it from there by itself, in the restricted
  `media.extractor` process.
- It decodes to plain 16-bit audio, 8 kHz, one channel, so no codec has to be added.
- It reads the QLCM (`.qcp`) files with QCELP-13 speech, at a fixed or a changing rate. It does not read
  EVRC or SMV.

## Files

| File | What it is |
| --- | --- |
| `QcpExtractor.cpp`, `QcpPlayer.h` | the Android media extractor |
| `QcpFile.cpp`, `QcpFile.h` | reads the `.qcp` file |
| `qcelpdec.c`, `qcelpdata.h`, `qcelp_decoder.h` | the speech decoder, from FFmpeg 7.1; the changes are listed at the top of `qcelpdec.c` |
| `tests/check.sh` | compares the result with FFmpeg's and feeds it damaged files |
| `tests/verizon-speech.qcp` | a test clip of a computer voice, as Verizon delivered it |

## License

`qcelpdec.c` and `qcelpdata.h` come from FFmpeg and are under the GNU Lesser General Public License,
version 2.1 or later (`COPYING.LGPLv2.1`). Everything else is under the Apache License 2.0 (`LICENSE`).
