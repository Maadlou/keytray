# App layouts

One text file per app. `python3 scripts/kits.py` turns them into `src/kits_data.blood`; run it after every change, then `blood test`.

    Ink|dev.ink.editor                  the app's name and its bundle ids, with commas between them
    # Tools                             a group of actions
    Move|V|cap-move                     name, shortcut, icon
    Zoom in|⌘=|magnifying-glass-plus
    @ Everyday|What you reach for most. a layout and one sentence about it
    - Draw|Move,Frame,...               a layer: 19 action names in the pad's order

- The 19 places: keys 1 to 12, roller press, knob press, Figma mark (always empty), roller down, roller up, knob left, knob right. All keys and turns are filled, and a layer has 12 different keys. The presses may be empty.
- A layout has 1 to 3 layers. Layer 4 is never touched.
- Shortcuts: ⌃⌥⇧⌘ in that order, then one key as on a U.S. keyboard. No key sequences.
- Icons come from `assets/icons.txt`.
- Every shortcut was read from the app's own menus or files, or from its maker's documentation. Keep it that way, and say in the pull request where a new one comes from: a wrong shortcut is worse than a missing one.
