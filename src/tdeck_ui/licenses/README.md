# Third-party assets in the T-Deck Plus UI

The UI code in `src/tdeck_ui` embeds two sets of third-party artwork as generated C arrays.

## Font: Montserrat Medium

- File: `tdui_fonts.h` (anti-aliased bitmaps rendered from Montserrat Medium).
- Copyright 2011 The Montserrat Project Authors (https://github.com/JulietaUla/Montserrat).
- Licence: SIL Open Font License 1.1, full text in [OFL-Montserrat.txt](OFL-Montserrat.txt).

## APRS symbols

- File: `tdui_symbols.h` (24 px symbol sheets).
- Source: https://github.com/hessu/aprs-symbols/ by Heikki Hannikainen, OH7LZB. The set is offered for free use by any APRS application, with a pointer back to the source (the link above).
- There is no single licence for the whole set. The source and licence of each symbol are listed in [aprs-symbols-COPYRIGHT.md](aprs-symbols-COPYRIGHT.md), copied unchanged from that repository. In short:
  - Symbols drawn new by OH7LZB: CC BY-SA 2.0.
  - Symbols vectorised from the classic APRS set (WA8LMF / G4IDE / KH4G): licence of the originals unknown. These are the symbols used by most APRS software.
  - Others: public domain or CC licences that allow reuse, as listed per symbol.
- The company logos in the set (Apple `/M`, Windows `/Z`, Kenwood `\K`) are trademarks and are **not** included; the UI shows the symbol code as text for them.
