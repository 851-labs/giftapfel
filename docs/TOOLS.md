# Tools for looking and measuring

```sh
./b pixelbook [SECTION]                  # open the gallery, at a section
./b pixelbook --list                     # the sections
./b pixelbook buttons --headless --dark --shot buttons-dark   # build/shots/buttons-dark.png, without a window
./b drive start pixelbook buttons        # run it without a window and use it from here, see ./b drive help
./b hot                                  # open Pixelbook and load every saved change into it
```

## Flags

Every app that uses `pkg/replay` has these.

| Flag | What it does |
| --- | --- |
| `--page NAME`, `--light`, `--dark` | where to start and the look to hold, which is the Mac’s without them |
| `--headless` | no window, Dock icon or permission. It goes with `--shot`, `--script` and `--bench` |
| `--size WxH`, `--scale 1` or `2` | the window of `--headless`, in points, and how many pixels a point has |
| `--shot NAME`, `--out FOLDER` | capture the page at rest, then quit. Captures go to `build/shots` without `--out` |
| `--script FILE` | replay events, then quit. The start of `pkg/replay/script.blood` lists them |
| `--bench` | replay a script from the `bench` folder of the app, print a report as JSON, then quit |
| `--pictures [NAME ...]`, `--approve` | compare sections with the approved ones in `pictures`, or replace those. New ones go to `build/pictures` |
| `--hud` | show the frame HUD; ⌃⌘P toggles it |
| `--slow`, `--calm` | slow motion, and Reduce Motion for this window |
| `--listen NAME` | take requests from `./b drive` under this name, only with `--headless` |
| `--wide N` | Pixelbook: how wide the window opens, 820 at least and 1240 without it |

`--shot`, `--script` and `--bench` without `--headless` open the window behind the others and leave the keyboard alone (`GIFTAPFEL_BACKGROUND=1`). Such captures show what macOS draws too, and need the Screen Recording permission for the terminal.

What `--headless` can’t show is what macOS draws itself: its materials behind a sidebar, native panes, menus and the title bar.

## Drive

`./b drive tree` prints a line for each control, with a number, a role, a name and a place. `./b drive do 'press #12' 'type hello' 'key cmd+s'` uses them, and answers once everything rests. `./b drive shot OUT.png` takes a picture, and `./b drive stop` ends the app. Menus and file dialogs of macOS don’t open: the tree shows what they would, and `do 'pick 2'` takes an item.
