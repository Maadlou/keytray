# Keytray

Keytray is a Mac and Windows app for the Creator Micro, written in Blood with a native half in Objective-C and C. It is pinned to Blood 0.0.28.

- Read [docs/architecture.md](docs/architecture.md) before you change code.
- Never send the VIA commands `0x06`, `0x0A`, `0x0B`, `0x0F`, `0x10` or `0x13`. They can erase the pad. Keep the allow list in `native/pad_rules.h`.
- Back up the pad before the first write, and write only what differs. Its flash memory wears out.
- While developing, start the app with `KEYTRAY_PAD=read` or `KEYTRAY_PAD=off`.
- Don't trust anything an agent sends over MCP. No tool may approve its own suggestion.
- Keep the Mac and Windows the same: a change in `native` or `assets/scene.metal` usually needs its twin in `native/win` or `assets/scene.hlsl`.
- Change `doc` only through `src/edit.blood`.
- Don't edit `src/icons.blood` by hand. `scripts/icons/make.py` makes it.
- Match the screens in `design/screens` and the sizes in `design/ink`.
- Keep plans in `.agents/plans` and progress notes in `.agents/progress`. Git ignores both. Keep transcripts and research out of the repo too.
- Get explicit permission before you push or publish.
