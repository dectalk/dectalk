# DECtalk 4.99, classic US English (dgomez42/dectalk)

Built from the `develop` branch of this fork, which follows dectalk/dectalk `develop` and turns on
`DT499` (see `src/docs/DT499.md`):

- DECtalk PC 4.0 male voice tables with the DECtalk 4.3 female tables
- the nine voices as defined in the DECtalk user guide
- DECtalk 4.0 intonation and 4.0 timing
- singing: every note exactly A = 440, smooth glides; sung notes keep their length at every rate
- phoneme input as in the DEC versions (no Fonix changes)
- the American dictionary (`dtalk_us.dic`)

Downloads:

- `dectalk-windows.zip`: 32- and 64-bit `dectalk.dll` with `dtalk_us.dic` and the tools
- `dectalk-linux-x86_64.tar.gz`: `say`, `libtts_us.so` and the dictionaries
- `dectalk-macos-arm64.tar.gz`: `say`, the US English library and the dictionaries (Apple Silicon)

The source for this release is the tagged commit of this repository.
