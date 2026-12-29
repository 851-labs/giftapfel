# Writing an app

[examples/hello](../examples/hello/main.blood) is the smallest one with every part. Start from a copy of it.

## The parts

Metal draws everything in a window, and all of it is called from Blood. The engine is `pkg/ui`, controls are in `pkg/kit`, and the window is in `pkg/giftapfel`.

| Part | Where |
| --- | --- |
| Opening a window | `giftapfel.run`, or `replay.app.run` for one that also takes the options of [TOOLS.md](TOOLS.md) |
| Several windows, that come and go with the state | `giftapfel.run_windows` |
| A window with a toolbar and no panes | `giftapfel.plain_window` |
| Sidebar, inspector, dividers, toolbar | `giftapfel.window`, with `giftapfel.Chrome` in the app’s state |
| A sidebar, a list and its page, each with its own part of the toolbar | `giftapfel.columns`, with `giftapfel.Columns` in the app’s state |
| A row on a toolbar, its title | `giftapfel.bar_row`, `giftapfel.bar_title` |
| Glass buttons, groups and boxes | `giftapfel.glass_button`, `glass_group`, `glass_box` |
| Colors, type and motion | `giftapfel.palette`, once in every draw. Each control takes it |
| Controls | `kit.button`, `switch`, `checkbox`, `radios`, `slider`, `segmented`, `popup`, `progress`, `spinner`, `search`, `text_field`, `text_area`, `number_field`, `date_field`, `color_well` and more: `./b giftapfel` shows them all |
| Menus | `kit.drawn_menu`, with a `kit.MenuState` in the app’s state |
| Alerts, popovers | `kit.dialog` with a `kit.Modal`, `kit.popper` |
| Text cut to its room, with an ellipsis | `kit.shorten` |
| A page that blurs away under a toolbar or a search field | `kit.scroll.over_pane`, or `soft` in a `kit.scroll.Spec` |
| Glass and materials anywhere | `v.glass`, `v.material`, `v.material_within` |
| SF Symbols | `kit.Symbol`, where `.Custom` takes any name |
| A conversation: messages, answers that come word by word, selection across them | `transcript.State`, with `sync` for its rows and `draw` |
| Markdown, and an answer that comes word by word | `kit.markdown.State.new`, `State.answer_of`, `State.write` |

The root of an app is one stack: the window, then its menus and alerts, which lie over it.

A button on the toolbar opens a menu with `.Toggle(giftapfel.glass_anchor(v, key))`, any other control with `.Toggle(kit.anchor(v, key))`, and a right click with `.OpenAt`.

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
- Use whole and half points, and font sizes of AppKit: 11, 13, 15, 17, 22, 26.

## Looking at it

An app that starts with `replay.app.run` can be used and captured without a window:

```sh
./b hello --headless --dark --shot hello-dark   # build/shots/hello-dark.png
./b drive start hello                           # then ./b drive tree, do and shot
```

[TOOLS.md](TOOLS.md) has the rest.
