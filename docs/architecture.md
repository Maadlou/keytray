# Architecture

A Mac and Windows app for the Work Louder x Figma Creator Micro (12 keys, a roller, a knob, two touch marks, 4 layers), written in
[Blood](https://github.com/anomalyco/blood). It should feel like Elgato's Stream Deck app: pick a key on a picture of the pad,
give it something to do, and profiles follow the app in front. An agent can do the same over MCP.

## Run it

For Windows, see [the build instructions](../README.md#windows). On a Mac, run these commands from the repo folder.

```sh
export PATH=$HOME/.local/blood:$PATH
blood check && blood test                                  # types, then tests
blood build keytray.main -o build/keytray                  # about 7 s
./build/keytray --shot keys build/keys.png 1440 900        # a screen as a picture, no window. Add 1 for a screen with large pixels
./build/keytray                                            # the app (KEYTRAY_ASSETS=assets by default)
./build/keytray --mcp                                      # the MCP server an agent starts
scripts/bundle.sh                                          # build/Keytray.app, signed and tried out
scripts/test-native.sh                                     # the native half; only reads from the pad, KEYTRAY_PAD=off leaves it alone
```

`bundle.sh` signs with the Mac's Apple Development certificate when there is one, so macOS keeps the Accessibility permission and opening
at login after every build. Both go by the identifier `app.keytray.mac` and the signer: changing either means allowing Keytray again.

The look is fixed by the Ink file: pictures in `design/screens/*.png` (1440 x 900 points), exact sizes, colours and words in
`design/ink/*.js`. Match them. Where the app does more than the design shows, use the same parts and the same plain words.

## Files

| File | Holds |
| --- | --- |
| `model.blood` | The document: profiles, layers, actions, caps, lights. Saved as JSON |
| `bridge.blood`, `native/kt.h` | Every native call, both sides |
| `native/engine.m`, `act.m`, `link.m`, `pad.c` | Events and macOS; doing actions; the agents' socket and single instance; USB |
| `native/pad_rules.h`, `scene_core.h`, `scene_lights.h` | What both systems share: what the pad may be asked, and the 3D view up to the drawing |
| `native/win/*.c`, `assets/scene.hlsl` | The same on Windows, one file for each on the Mac |
| `system.blood`, `from_mac.blood` | Where Windows and the Mac differ, and keys that came from a Mac |
| `keys.blood` | Keycode names, action names and icons, the action library |
| `edit.blood` | Changing the document, undo, History, what differs from the pad |
| `pad.blood` | VIA: read, compile, write, read back, back up, lights |
| `store.blood` | Files in `~/Library/Application Support/Keytray` |
| `run.blood` | Native events in, actions out, active profile, layer tracking, menu bar |
| `stage.blood`, `native/scene.m`, `native/scene_lights.h`, `assets/scene.metal` | The 3D pad and bag: camera, dragging, picking, labels, drawing, light effects. The shader is compiled when the app starts |
| `ui_kit.blood`, `icons.blood` | Shared parts and icons |
| `ui_keys`, `ui_caps`, `ui_lights`, `ui_agent`, `ui_first`, `ui_peek` | Screens, each with its own `Ui` state, `Msg` and `on_*` |
| `agent.blood` | MCP server process and the app's answers to it |
| `app.blood`, `main.blood`, `demo.blood` | State, messages, main loop, `--shot`, made-up content |

The UI thread owns `State`. Native threads only queue events (`kt_post`) and wake it. `draw_*` functions only read.

## How a key works

`doc` is what's being edited, `live` is what's on the pad and what key presses run. **Put on pad** compiles `doc`, writes what differs,
reads it back, and copies `doc` to `live`. With `prefs.right_away` that happens after every edit.

- A slot whose action is on-pad kind (`Keys`, `Media`, `Layer`, `Raw`) and equal in every profile is stored as its own keycode. It works
  on any computer, without Keytray.
- Every other slot gets a **hidden shortcut**: one of F13, F16 to F20 with 1 to 3 left modifiers (84 of them, 76 needed). There is one per
  layer and slot, fixed by position, so a press also tells the app which layer the pad is on. Trigger id = `layer * 32 + slot`.
  The app catches it with `RegisterEventHotKey` (no permission needed) and runs the active profile's action. `Keys`, `Media` and `Text`
  run this way need Accessibility permission: say so, plainly, where it matters, and offer the button.
- Keytray can't do `Layer` and `Raw` for the pad (`Kind.pad_only`), so those are the same in every profile; `edit.blood` keeps them so.
- The pad uses the highest layer that's on. Holding a layer only works from a lower one, so others aren't offered.
- Steps go through `State.go_on`, one wait at a time (`Msg.NextStep`), so other keys keep working during a wait.
- An empty slot is `0x0000`. The smiley (3,3) is always `TO(next layer)` and can't be changed.
- The active profile is the first whose `apps` has the bundle id in front, else the first profile. A `Profile` action pins one until 0.

Matrix (row, column): key 1 (0,1), key 2 (0,2), keys 3 to 6 row 1, keys 7 to 10 row 2, key 11 (3,1), key 12 (3,2), roller press (0,0),
knob press (0,3), Figma mark (3,0), smiley (3,3). Dials: roller id 0, knob id 1; direction 0 is back/left, 1 forward/right.

## Agents

`keytray --mcp` sends `{"client","by","tool","args"}` through `Mac.call` for each tool call; `State.answer` gives back `{"ok","text"}`. `client` is
what the agent calls itself, `by` tells one conversation from another with the same name: only the one that suggested something may add to it,
take it back or hear the answer. What an agent
asks for is a list of `Ask`. With `prefs.ask_first` they wait in `State.proposal` and the Agent tab draws `State.preview()` with a yellow ring
around `State.proposed_slots()`. A yes applies them to `doc` in one edit and puts them on the pad.

Nothing an agent sends is trusted: `plain` makes names and notes one short line, characters that can't be seen are turned down, `web_address`
decides what a key may open, `says_what` shows the whole of what a key will do whatever its label says, and a yes doesn't count within a second of
the suggestion changing. No tool can say yes.

`scripts/test-mcp.sh` talks to `--mcp` over JSON-RPC like Claude does. Its app runs with `--headless`: no window, menu bar or pad, and `HOME` and
`KEYTRAY_HOME` in a folder of its own.

## The stage

`draw_stage` and `draw_bag` note where they are. After every turn of the main loop `refresh` (in `main.blood`) looks up those places, `State.pose`
works out the camera, caps and lights from the state, and each view is drawn at exactly its size when something about it changed. Every message but
`Tick` counts as a possible change, so nobody has to ask for a new picture. Everything glides on springs in `Stage.now`; `pose` only sets `Stage.goal`.
On a screen with large pixels (scale 1) the views are drawn at twice their size, which Blood shrinks to clean edges. Only when pictures take
too long while the camera moves is the pad drawn at three quarters, until it rests. Timers run only while something moves.
The edge glows as `shown_lights` says on every screen, inside the shell: `look_in` in the shader follows the view through the frosted acrylic past the
eight lights and the board, and leaves its clear part see-through. `Shot.dark` is 0 by day, `DIM` in the dark theme, 1 on Lights.
`Stage.spot` gives a slot's place for labels.

## Caps and keys

A look is its caps plus what the 12 keys on a profile's first layer do. `Doc.show_look` keeps the keys of the look that was on show in
`Profile.look_keys` and brings back those of the new one; the four built-in looks start from `LOOK_KEYS`. `Doc.put_cap` makes a key do what
the icon on its cap says, and swaps what two keys do along with their caps. `Doc.fitted_keys` is behind "Set up these keys".

## App layouts

`kits/*.txt` holds each app's shortcuts and two or three layouts for them (format in `kits/README.md`); `scripts/kits.py` makes `src/kits_data.blood`.
`read_kit` reads one. `ui_kits` shows them in place of the Keys tab while `kits_ui.open`, and the pad shows `State.kit_at`. `Doc.use_kit` fills layers
1 to 3 of the app's profile, or makes one; `put_kit_layer` puts one layer anywhere, such as in the profile used everywhere, where it's stored on the pad.
Slots for which `Doc.keeps` holds (going to a layer, or a lone ⌘ or ⌥) stay as they are: they'd stop working from the pad in every app.
`Doc.offers_of` gives the actions a profile's app has, for the list of actions, the search and what printed caps do. Agents use the `app_layouts` tool.

## Caps, bag and lights in the 3D views

`pad_caps`, `knob_color`, `lifted_key`, `bag_caps`, `bag_taken` and `shown_lights` (in `ui_caps`, `ui_lights`) say what the 3D views show; the stage
paints from them.
Edge effects (QMK rgblight) carry their speed in the effect number; the pad ignores `Zone.speed` there. Key effects use `Zone.speed`. So change
zones with `Zone.doing(edge, index)` and `Zone.paced(edge, 0 to 1)`, with `edge_effects()` and `key_effects()` for the plain names. `Lights.layer` is 0 to 5.

## Editing, for the screens

Change `doc` only through `edit.blood`: `State.assign`, `swap_slots`, `add_profile`, `save_look`, `set_lights` and so on, or `State.edit` / `edit_as` for
anything else (`edit_as` has a `key`, so a slider or a text field becomes one undo step). After every message `State.settle` in `run.blood` does what
follows: saves, shows the lights on the pad (at most every `LIGHTS_MS`, the last value always), puts keys on it with `right_away`. So a screen never talks to the pad to make an edit happen.
`State.waiting()` is the number for "N changes not on the pad yet", `changes()` the list, `put_on_pad()` the button. Lights are apart: `keep_lights()`,
`undo_lights()`, `lights_kept()`. Say trouble with `State.say_problem(text, fix)`; `State.fix` is the button on the notice (`Msg.UseFix`).
`State.try_action` runs an action from the app. `pad_layer` is only certain while
`knows_layer()`: some pads never say which keys are down, and then the smiley goes unseen until the next hidden shortcut. `active` indexes `live.profiles`, `pinned` is a profile id or 0, `pressed` lists held slots.
`profile` always indexes `doc.profiles`. A profile that's only suggested is `agent_ui.new_profile`, and only the Agent tab shows it.
Typed text is one field a line. The window moves the cursor in it, so `note_cursor` asks after every frame.
Ranges on this pad: edge effect 0 to 40, edge speed 0 to 3, keys effect 0 to 32, layer lights 0 to 5; the rest 0 to 255.

## VIA

Raw HID, vendor 0x574C, product 0xE6E3, usage page 0xFF60, usage 0x61, 32-byte reports, protocol 12. Byte 0 is the command:
0x01 protocol, 0x02 keyboard value (0x03 = pressed keys), 0x04/0x05 get/set keycode [layer,row,col,hi,lo],
0x07/0x08/0x09 set/get/save lighting [channel,value,...] (channel 0 layer lights, 2 edge, 3 keys; value 1 brightness, 2 effect, 3 speed,
4 hue+saturation; changes are temporary until save), 0x0C macro count, 0x0D buffer size, 0x0E read macros, 0x11 layer count,
0x12 bulk keymap read [offset hi,lo,size up to 28], 0x14/0x15 get/set dial [layer,id,direction,hi,lo].

**Never send 0x06, 0x0A, 0x0B, 0x0F, 0x10, 0x13** (resets, bootloader, bulk writes). `native/pad_rules.h` refuses everything not listed above, so a bug
can't erase the pad. Key and dial writes go to flash memory with limited life: write only what differs, never on a profile change.
Always back up before the first write. Keycodes: `TO(n)=0x5200+n`, `MO(n)=0x5220+n`, `TG(n)=0x5260+n`, left modifiers ctrl 0x0100, shift 0x0200,
option 0x0400, command 0x0800, then the USB HID usage. Mute 0xA8, volume 0xA9/0xAA, next 0xAB, previous 0xAC, stop 0xAD, play 0xAE, brightness up/down 0xBD/0xBE.

A question waits half a second at most, also when macOS can't get rid of it (`send_thread` in `pad.c`), so a hung pad costs the window about a
second. A pad that takes over 1.5 s to say what's on it isn't written to.

While developing, start the app with `KEYTRAY_PAD=read` to refuse every write to the pad, or `KEYTRAY_PAD=off` to pretend none is there.

Tests stand in for the Mac with `Mac.Fake` (`fake_mac_tests.blood`): a pad in memory that answers VIA, counts writes and can fail. A new native call
goes in three places in `bridge.blood`: `Mac`, `Mac.Live` and `MacSys`, and in `Mac.Fake`.
`story_tests.blood` tells what happens to a real pad (pulled out mid-write, held keys, damaged files), and throws thousands of random events at it.

`put_on_pad` reads, backs up if this pad state has no backup, writes the difference, reads back and rolls back on any mismatch. When the pad was
changed by something else, `live` follows the pad, so the difference shows up as waiting changes and the user picks a side.

## Native events

`Mac.next` gives one line, kind first:
`pad 0|1|2` · `hot ID` and `hotup ID` · `app BUNDLE\tNAME\tPATH` (now in front) · `matrix HHHHHHHH` (4 rows, one byte each) ·
`apps` then `BUNDLE\tNAME\tPATH` lines · `shortcuts` then name lines · `recorded CODE` (QMK, decimal; 0 = cancelled with Escape) · `menu ID` ·
`ask ID JSON` (from an agent) · `chosen PATH` (a file picked in the open panel) · `gone CLIENT` (that agent left) · `theme 0|1` · `press 0|1` (Accessibility changed; 0 also when a key couldn't be pressed for lack of it) · `failed TEXT` · `reopen` (show the window) ·
`pinch FACTOR` (two fingers on the trackpad; what the distance to the pad is multiplied by), `mic 0|1` (the microphone was just muted or turned back on; macOS shows nothing itself, so say it).
`Mac.menu` takes lines of `ID\tTITLE\tFLAGS` (flags: c ticked, d disabled); `-` is a divider.

## Windows

`native/win` does what the Mac's files do, behind the same `kt.h`. What's different:

- Blood's window code uses Direct3D 12 and takes pictures as bytes, so `scene.c` draws with Direct3D 11 and reads each picture back (`kt_scene_pixels`).
  Change `scene.metal` and `scene.hlsl` together.
- Blood can't watch a descriptor there. `kt_post` posts the window Blood's own wake message, and the loop in `main.blood` asks `Mac.waiting`.
- `RegisterHotKey` doesn't say when a key comes up, so the engine looks every 10 ms while one is down.
- Apps go by program name, such as `figma.exe`, where the Mac has bundle ids, and open through `shell:AppsFolder`.
- Agents come in over a named pipe that only this user can open. Its name is made from the folder Keytray saves in, `%APPDATA%\Keytray` or `KEYTRAY_HOME`.
- Shortcuts in `keys.blood` and `kits` have a fourth field for Windows. `code_parse` reads what people type on this system. Each column uses its own parser, so Delete on a Mac maps to Backspace on Windows.
- There are no macOS Shortcuts and no Accessibility permission. Keys can't reach apps that run as administrator.

Build it in an x64 Native Tools prompt, or Blood refuses Visual Studio's headers.

## Writing for people

Short, plain, present tense, no em dashes, no jargon ("hidden shortcut", not "hyper trigger"; "layer", "cap", "bag", "pad"). Buttons say what happens.
Yellow is only for the one button that puts things on the pad or finishes a step. Everything reachable by keyboard and named for VoiceOver.

## The Keys tab

Lists note where they and their chosen row are while drawing, and `State.scroll_there` brings that row into view after it. A key held for 0.28 s
(`LIFT_MS`) is carried to another one; moving sooner turns the pad. Names are one line, kept that way in `normalized`. Look at a screen at its worst
with `--shot keys-open-worst out.png 440 640`: `-worst`, `-tiny`, `-empty` and `-dark` go on any name (see `demo.blood`).

## Language notes

Blood 0.0.28; its source is at [anomalyco/blood](https://github.com/anomalyco/blood). `blood guide <topic>`, `blood map --sig 'ui.*slider*'`, `blood show --docs NAME`.
`let` is mutable; no `;`; `pub`/`priv` always; closures `{ x => .. }`; `needs`/`fails` after the return type; strings are byte-indexed. Text cannot
cross to C as `str`: use `std.bytes.of_str(s)`. A widget's `on_click`/`on_drag` attaches to the element declared just before it. In `v.stack`, place a
child with padding on a wrapping row. Keys (ids) must be unique among siblings.
