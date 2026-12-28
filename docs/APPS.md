# Writing an app

[examples/hello](../examples/hello/main.blood) is the smallest one with every part. Start from a copy of it.

## Two layers

- **Metal draws the content**: text, rows, pictures, shapes. All of it is Blood, in `pkg/ui`, with finished parts in `pkg/kit`.
- **macOS draws what has to be the Mac's own**: the blur behind a sidebar, an inspector and a toolbar, Liquid Glass, and AppKit's controls, menus and alerts. They are called from Blood like any other part, and move with the content in the same frame.

| Part | Where |
| --- | --- |
| Opening a window | `giftapfel.run` |
| Sidebar, inspector, dividers, toolbar | `giftapfel.window`, with `giftapfel.Chrome` in the app’s state |
| A sidebar, a list and its page, each with its own part of the toolbar | `giftapfel.columns`, with `giftapfel.Columns` in the app’s state |
| A row on a toolbar, its title | `giftapfel.bar_row`, `giftapfel.bar_title` |
| Glass buttons, groups and boxes | `giftapfel.glass_button`, `glass_group`, `glass_box` |
| AppKit’s controls | `v.native_segments`, `native_switch`, `native_checkbox`, `native_radio`, `native_slider`, `native_popup`, `native_pulldown`, `native_button`, `native_stepper`, `native_progress`, `native_spinner` |
| Glass and materials anywhere | `v.native_glass_box`, `v.native_material` |
| The Mac’s colors and settings | `v.look()`, `v.look().colors` |
| SF Symbols | `v.system_symbol_styled` |

With Keyboard Navigation on, Tab stops at AppKit’s controls as at all others. Space and the arrows are then the control’s, and every other key the app’s.

`./b show NAME` prints a declaration with its comment.

## Good to know

- Read the window's size with `v.width()` and `v.height()`. The fields `v.vw` and `v.vh` have the same numbers, but a frame that reads those isn't drawn again when the window is resized.
- Content starts `giftapfel.BAR` below the top, as padding *inside* its scroll view, so that it scrolls under the toolbar. Tell the toolbar which scroll view that is with `Frame.scroll`.
- What lies on native glass needs the style `overlay: true`. `glass_box` and the others do that.
- Leave what lies over a sidebar or an inspector without a background, or it hides the blur.
- Use whole and half points, and font sizes of AppKit: 11, 13, 15, 17, 22, 26.

## Looking at it

A window can open behind everything and be used by a script. It never takes the keyboard or the mouse:

```sh
./b build hello.main -o build/hello
GIFTAPFEL_BACKGROUND=1 GIFTAPFEL_ACTS="light move:400,300 scroll:-200 wait:400 shot:build/shots/a.png wait:100 quit" build/hello
```

Steps are separated by spaces, and places are points from the window's top left: `move:X,Y`, `down:X,Y`, `drag:X,Y`, `up:X,Y`, `click:X,Y` (`click:X,Y,2` is a double one, `click:X,Y,cmd` has a key held), `key:down`, `key:cmd+shift+n`, `type:WORDS` (`_` is a space), `scroll:DY`, `swipe:DX,DY`, `wait:MS`, `shot:FILE`, `where`, `light`, `dark`, `size:W,H`, `desk`, `quit`. The app needs `Dep { name: "replay", allow_ffi: true }`. A `shot` has everything that macOS draws, and needs the Screen Recording permission. It shows no desktop behind a sidebar, because it has only this window. With `GIFTAPFEL_LOOK=inactive` the window looks as it does behind another app. After `desk` there is a colorful window of the app’s own behind it, and the picture has both, and a sheet if one is open.
