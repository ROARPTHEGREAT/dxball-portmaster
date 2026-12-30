# Changelog

## v1.0.0 — 2026-12-31
- Initial native ARM64 (`aarch64`) SDL2 PortMaster release of **DX-Ball v1.07**, verified on Anbernic RG34XXSP (Modified Stock OS).
- Zero external runtime dependencies (`GLIBC_2.17+`, `libSDL2-2.0.so.0`, `libm`, `libc`).
- True 60 Hz frame pacing with smooth Amiga palette fades, full particle effects, and 49.7-day clock fix.
- Built-in 48-voice multi-timbral General MIDI synthesizer for all 6 `.MDS` music tracks + native 48 kHz / 44.1 kHz stereo WAV mixer.
- Full native SDL2 GameController support (Mali fbdev background-event & rising-edge polling, deferred click release, precision/turbo speed triggers, arcade high-score name entry, Secret Level Editor, live **L2 + R2** aspect toggle, and **Select + Start** clean exit).
