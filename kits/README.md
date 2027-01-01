# App layouts

One text file per app. `python3 scripts/kits.py` turns them into `src/kits_data.blood`; run it after every change, then `blood test`.

    Ink|dev.ink.editor|ink.exe          the app's name, its bundle ids, and its program names on Windows
    # Tools                             a group of actions
    Move|V|cap-move|V                   name, shortcut on a Mac, icon, shortcut on Windows
    Zoom in|⌘=|magnifying-glass-plus|Ctrl+=
    @ Everyday|What you reach for most. a layout and one sentence about it
    - Draw|Move,Frame,...               a layer: 19 action names in the pad's order

- The 19 places: keys 1 to 12, roller press, knob press, Figma mark (always empty), roller down, roller up, knob left, knob right. All keys and turns are filled, and a layer has 12 different keys. The presses may be empty.
- A layout has 1 to 3 layers. Layer 4 is never touched.
- Shortcuts: ⌃⌥⇧⌘ in that order, then one key as on a U.S. keyboard. No key sequences. For Windows: Ctrl, Win, Alt, Shift with plus signs, or `none`. An app without program names isn't offered there.
- If one slot needs a different action on Windows, separate the names with a slash. For example, `Save all/Save` uses Save in VS Code on Windows because Save All needs a sequence. An optional third field on a layout line gives its Windows description.
- Icons come from `assets/icons.txt`.
- Every shortcut was read from the app's own menus or files, or from its maker's documentation. Keep it that way, and say in the pull request where a new one comes from: a wrong shortcut is worse than a missing one.
