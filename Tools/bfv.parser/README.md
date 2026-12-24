# Binary File Viewer Parsers (`bfv.parser`)

JavaScript parser scripts for the VS Code **Binary File Viewer** extension, allowing interactive inspection of raw RGB565 bitmaps and flash structures inside `.binE`, `.binF`, `.bin`, and `.rgb565` dumps.

## Files

| Script | Target Extension | Purpose |
| :--- | :---: | :--- |
| `binE.js` | `.binE` | Structured parser for `XD0011` Variant E flash dumps |
| `binE_raw_image.js` | `.binE` | Raw RGB565 image viewer with adjustable width for `.binE` |
| `binF.js` | `.binF` | Structured parser for `XD0011` Variant F flash dumps |
| `binF_raw_image.js` | `.binF` | Raw RGB565 image viewer with adjustable width for `.binF` |
| `bin_image.js` | `.bin`, `.BIN` | Generic raw RGB565 image viewer for `.bin` files |
| `rgb565_image.js` | `.rgb565` | Direct viewer for standalone `.rgb565` image blobs |
