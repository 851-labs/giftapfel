# ui

The engine of Giftapfel: layout, text, input, motion, VoiceOver and the Metal renderer. You describe a window in `draw`, and change your state in `on` when something happens. It is a changed copy of the `ui` of [Blood](https://github.com/anomalyco/blood), for macOS only and cut to what this library needs.

Most apps start from [docs/APPS.md](../../docs/APPS.md), whose window has a sidebar and a toolbar. This page is about what lies below that.

## A window

```blood
namespace counter

@derive(Copy, Eq) enum Msg { Add, Reset }
@derive(Copy) struct State { count: u64 = 0 }

fn draw(s: State, mut v: ui.View<Msg>) {
    let c = v.look().colors
    let words = v.style(ui.Style { color: .Some(c.label) })
    v.col("root", ui.Box { h: .Fill, gap: 12.0, pad: ui.Insets.all(24.0) }) { mut v =>
        v.text("count", "Clicked ${s.count} times", words)
        v.row("buttons", ui.Box { gap: 8.0 }) { mut v =>
            v.native_button("add", "Add one", .Default, ui.ControlLook {}) { .Add }
            v.native_button("reset", "Reset", .Gray, ui.ControlLook {}) { .Reset }
        }
        v.key(ui.KeyIn.Char { ch: '0' }, ui.Mods { cmd: true }, .Reset)
    }
}

fn on(mut s: State, move msg: Msg, move cmds: ui.Cmds<Msg>) -> ui.Cmds<Msg> {
    match msg {
        .Add => s.count += 1
        .Reset => s.count = 0
    }
    cmds
}

pub fn main() -> u8 {
    provide { ui.WindowHost } { giftapfel.run("Counter", giftapfel.WindowSize { w: 320.0, h: 160.0 }, State {}, draw, on) }
}
```

`giftapfel.run` calls `draw` when the window needs a new frame and `on` with each message. It returns `0` when the window closes, or `2` if it couldn’t open.

## Layout

A container takes a key, a `ui.Box` and its children. The key names a node among its siblings. Use the same one in every frame, so that the node keeps its focus and motion.

| Call | Lays out its children |
|---|---|
| `v.col(key, box)`, `v.row(key, box)` | top to bottom, or left to right |
| `v.stack(key, box)` | on top of each other |
| `v.scroll(key, box)` | in a column that scrolls |
| `v.grid(key, box, tracks)` | in columns of `ui.GridTrack.Fixed`, `.Fr` or `.Auto` |
| `v.list(key, box, at)` | the visible rows of a long list, with `ui.VList` |
| `v.row_ix(i, box)`, `v.col_ix(i, box)` | like `row` and `col`, with a number as the key |

`v.open_row` and the like open a container that `v.end` closes, for code that can’t use a block.

`ui.Box` has `w` and `h` (`.Fill`, `.Hug` or `.Fixed(points)`), `gap`, `align`, `justify`, `pad`, `min_*`, `max_*` and `style`. Without them a box fills the width and hugs its content in height.

## Content

| Call | Draws |
|---|---|
| `v.text(key, text, style)`, `v.label(text)` | text |
| `v.text_flow(…)` | text with styles, links and a selection |
| `v.field(…)`, `v.text_field(…)` | a text field. The first keeps its own caret and undo, the second a `ui.TextField` in your state |
| `v.text_input(…)` | what an editor of your own needs from the keyboard and an input method |
| `v.system_symbol(…)`, `v.icon(…)` | an SF Symbol, or the icon of a file |
| `v.picture(…)`, `v.image(…)` | a picture from a file, or from pixels in memory |
| `v.canvas(key, size, paint)`, `v.tris(…)` | lines, arcs, curves and triangles |
| `v.rect(key, box)`, `v.space()` | an empty box, or what is left of the room |
| `v.native_glass(…)`, `v.native_material(…)`, `v.native_*` | macOS’s own glass, blur and controls, see [docs/APPS.md](../../docs/APPS.md) |

`./b show ui.View.canvas` prints a declaration with its comment.

## Style

`v.style(ui.Style { … })` returns a `ui.StyleId` for this frame. A variant of a style is `ui.Style { radius: 10.0, ..base }`. `hover_bg` and `pressed_bg` change the fill under the pointer. `overlay: true` draws a box above the rest of the window. It then also holds clicks and focus back from what is under it, unless `blocks_input` is false.

## Input

- `v.on_click(msg)` makes the node before it clickable, by pointer, keyboard and VoiceOver. It goes first inside a container, or right after it closes.
- `v.key(key, mods, msg)` is a shortcut of the window, and `v.on_key` one of the node before it.
- `v.on_drag`, `v.on_input`, `v.on_menu`, `v.on_drop` and `v.on_file_drop` hear drags, everything else of the pointer, secondary clicks and what is dropped.
- `v.describe`, `v.describe_name` and `v.describe_role` say to VoiceOver what a node is.

## Commands

`on` gets `ui.Cmds`, for what has to happen after the change.

| Call | Does |
|---|---|
| `cmds.send(msg)`, `cmds.after(delay, msg)` | sends another message, now or later |
| `cmds.focus(id)` | moves the focus to a node, such as `ui.key("root").child("buttons")` |
| `cmds.scroll(…)`, `cmds.animate(…)` | scrolls, or moves a `ui.Prop` of a node |
| `cmds.menu_bar(menu)`, `cmds.context_menu(menu)`, `cmds.pull_down(…)` | macOS’s menus |
| `cmds.alert(alert)`, `cmds.open_files(…)`, `cmds.save_file(…)` | macOS’s alerts and file panels |
| `cmds.copy_text(text)`, `cmds.read_clipboard(…)`, `cmds.drag_out(…)` | the clipboard and drags to other apps |
| `cmds.fullscreen()`, `cmds.quit()` | full screen, or the end |

## Motion

`animate: true` on a style, or `transition: .Curve(spring)`, moves a node to its new place, size and color. `fade_enter` and `fade_exit` fade it in and out, `fold` opens and closes its room in a list, and `v.shared(tag)` lets one node fly to where another was. `v.spring(name, target, token)` returns a number that springs to `target`. All of them keep their speed when the target changes, and follow Reduce Motion.

## Tests without a window

```blood
test "Command-0 starts over" {
    let s = State { count: 3 }
    let w = ui.Scene.open<Msg>(64, 320.0, 160.0)
    let sh = ui.FakeShell {}
    let _ = w.step_with(s, mut sh, ui.OutlineText {}, draw)
    w.input_with(mut s, .Key { key: .Char { ch: '0' }, mods: ui.Mods { cmd: true } }, draw, on)
    assert s.count == 0
}
```

`ui.FakeShell` stands in for the GPU and `ui.OutlineText` for the fonts. `w.input_with` takes what a pointer does too, such as `.Down { x, y }`, and `kit.testing` finds and presses controls.

## Limits

- A `ui.StyleId` lasts one frame. Keep a `ui.Style`, not its id.
- `v.width()`, `v.height()` and `v.list` build the whole frame anew whenever the window changes its size. `v.vp()` reads the size without that.
- `ui.VList.from` and `scroll_to` count in 1/64 of a point, see `ui.engine.units`. `push`, `prepend` and `resize` take points.
- A canvas draws at most 256 strokes and 128 triangles. `Ctx.dropped()` counts the rest.
- A field of one line turns tabs and line breaks into spaces.

[AGENTS.md](AGENTS.md) says how the engine works inside.
