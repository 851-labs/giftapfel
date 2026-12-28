# Writing an app

[examples/hello](../examples/hello/main.blood) is the smallest one with every part. Start from a copy of it.

## Two layers

- **Metal draws the content**: text, rows, pictures, shapes. All of it is Blood, in `pkg/ui`, with finished parts in `pkg/kit`.
- **macOS draws what has to be the Mac's own**: the blur behind a sidebar, an inspector and a toolbar, Liquid Glass, and AppKit's controls, menus and alerts. They are called from Blood like any other part, and move with the content in the same frame.

| Part | Where |
| --- | --- |
| Opening a window | `giftapfel.run` |
| Several windows, that come and go with the state | `giftapfel.run_windows` |
| A window with a toolbar and no panes | `giftapfel.plain_window` |
| Sidebar, inspector, dividers, toolbar | `giftapfel.window`, with `giftapfel.Chrome` in the app’s state |
| A sidebar, a list and its page, each with its own part of the toolbar | `giftapfel.columns`, with `giftapfel.Columns` in the app’s state |
| A row on a toolbar, its title | `giftapfel.bar_row`, `giftapfel.bar_title` |
| Text cut to its room, with an ellipsis | `ui.shorten`, and `v.room_of` for how wide a box came out |
| A sidebar’s content that fades out under a search field | `giftapfel.content_edge` |
| Glass buttons, groups and boxes | `giftapfel.glass_button`, `glass_group`, `glass_box` |
| AppKit’s controls | `v.native_segments`, `native_switch`, `native_checkbox`, `native_radio`, `native_slider`, `native_popup`, `native_pulldown`, `native_button`, `native_stepper`, `native_progress`, `native_spinner`, `native_search`, `native_date`, `native_calendar`, `native_color` |
| Glass and materials anywhere | `v.native_glass_box`, `v.native_material` |
| The Mac’s colors and settings | `v.look()`, `v.look().colors` |
| SF Symbols | `v.system_symbol_styled` |
| A conversation that stays at its end, and the bubble of a message | `kit.transcript.State`, `kit.transcript.Bubble` |
| Markdown, and an answer that comes word by word | `kit.markdown.State.new`, `State.answer_of`, `State.write` |

With Keyboard Navigation on, Tab stops at AppKit’s controls as at all others. Space and the arrows are then the control’s, and every other key the app’s.

AppKit’s controls of size `.ExtraLarge` over glass are toolbar controls: segments, pop-ups, pull-downs and `.Glass` buttons then bring their own glass and look exactly as in `NSToolbar`. That uses one private feature of macOS, `_semanticContext`. For the App Store, add `"-DGIFTAPFEL_PUBLIC_API_ONLY"` to `c_flags` in `pkg/ui/package.blood`. The feature is then left out of the app, and the controls have a close public look.

In a row of a form, `ui.ControlLook { plain: true }` leaves only the words of a pop-up, faint and at the end of their room.

A toolbar button opens a menu with `GlassItem.menu`, and any native button or momentary segment with `ControlLook.menus`. It sends its message on the press, and `Cmds.pull_down` in answer to that opens the menu under it, while AppKit keeps the button lit.

`.Flat` buttons show only their symbol until the pointer is over them, and `.Glass` ones suit pictures; both can have any height. `ControlLook` also has a `tint`, the points of the `symbol`, and `titled` for a symbol with its words. AppKit can’t hide the knob of a slider until the pointer is there.

`v.native_search` sends its whole text on every change, and an empty one on Escape. The app’s focus and its caret go together: `Cmds.focus` puts the caret in it, and `v.on_key` after it hears Return.

`./b show NAME` prints a declaration with its comment.

## Several windows

`giftapfel.run_windows` takes one more function than `run`. It names the windows that the state wants, each with an id, a title, a size and the message that closing it sends:

```blood
fn windows(s: State, mut ask: ui.app.Shell<Win, Msg>) {
    if !s.shut { ask.window(.Mail, "Mail", MAIL.spec("Mail"), .Shut) }
    for d in s.drafts { ask.window(.Letter(d.id), d.title, LETTER.spec("Letter"), .Draft(d.id, .Close)) }
}
```

`draw` gets the id first. To open a window, change the state so that it asks for one. A window closes once the state stops asking for it, so the message of its close button may show an alert first. What a message asks for, such as a menu, an alert or the focus, belongs to the window it came from. The app ends with its last window. [examples/mail](../examples/mail/main.blood) writes each letter in its own.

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

Steps are separated by spaces, and places are points from the window's top left: `move:X,Y`, `down:X,Y`, `drag:X,Y`, `up:X,Y`, `click:X,Y` (`click:X,Y,2` is a double one, `click:X,Y,cmd` has a key held), `key:down`, `key:cmd+shift+n`, `type:WORDS` (`_` is a space), `scroll:DY`, `swipe:DX,DY`, `wait:MS`, `shot:FILE`, `where`, `light`, `dark`, `size:W,H`, `desk`, `window:N`, `quit`. The app needs `Dep { name: "replay", allow_ffi: true }`. A `shot` has everything that macOS draws, and needs the Screen Recording permission. It shows no desktop behind a sidebar, because it has only this window. With `GIFTAPFEL_LOOK=inactive` the window looks as it does behind another app. After `desk` there is a colorful window of the app’s own behind it, and the picture has both, and a sheet if one is open. After `window:2` the steps are for the app’s second window. While an alert is open on it, keys and the pointer go to the alert, and places are from the alert’s top left.
