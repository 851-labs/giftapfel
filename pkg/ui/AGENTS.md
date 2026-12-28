# Working on pkg/ui

[README.md](README.md) is for apps. This page is for changes to the engine itself.

## A frame

`Scene.step` in `step.blood` is the one place where the four phases run:

1. **Build.** `draw` writes a `Decl` through a `View` (`view.blood`, `slab/slab.blood`).
2. **Layout.** `slab/layout.blood` writes `Laid`: a sweep up and one down for the widths, then for the heights.
3. **Paint.** `slab/motion.blood` moves things, and `routing/projection.blood` writes `Shown`, what is drawn and what input hits.
4. **Present.** `gpu/encode.blood` writes GPU instances, `a11y.blood` what VoiceOver gets, and `window/shell.blood` hands both to the Mac.

A frame that only moves something runs from phase 3. Warm frames allocate nothing, and tests hold them to it with `@budget(max_heap_allocs: 0)`.

## Where things are

| Path | What it is |
|---|---|
| `slab/` | the tree of a frame, layout, motion between frames, long lists (`fenwick.blood`), rows that open and close (`fold.blood`) |
| `routing/`, `authority/` | which node gets an input, what is scrolled, and whether a control on the screen may still act |
| `field/`, `text/` | the text field, input methods, editing, text with styles, wrapping |
| `motion/`, `pkg/motion` of Blood | tracks and springs |
| `gpu/`, `canvas.blood` | the structs shared with Metal, and what fills them |
| `host/`, `window/` | the calls into C, windows, and the loop of an app with several of them |
| `native.blood`, `menu*.blood`, `drop.blood`, `look.blood` | glass, materials and controls, menus and alerts, drags, and the Mac’s colors and settings |
| `mac/shell_mac.m` | windows, events and input methods, with the `.inc` files it includes |
| `mac/metal_mac.m`, `mac/shaders.metal.inc` | the renderer |
| `mac/a11y_mac.m`, `mac/probe_mac.m` | VoiceOver, and what tests ask of a window |
| `inspect/` | a shell and fonts for tests, and checks for names that VoiceOver misses |
| `tokens/` | themes, keys, bidi classes |

## After a change

- `./b check`, then `./b test` with the test files next to what you changed.
- In `mac/`: `./b test pkg/ui/mac_program_tests.blood pkg/ui/mac_smoke_tests.blood`. `./b check` doesn’t compile the C programs in `mac_tests/`.
- In a struct or function shared with C: `./b headers` writes `ui_types.h`, `ui_types.metal.inc` and `ui_host_abi_gen.h` anew.
- In the shaders, or a struct they read: `pkg/ui/mac/build-metallib.sh` builds the library that is embedded.
- `./b show --callers NAME` lists who uses something. What neither an example nor the engine needs goes.

## Easy to get wrong

- A spring that gets a new target goes on from its place and speed. Text that moves is a run at rest, `TextRun.shifted` by what is left. A run whose rect moved each frame would step by whole pixels.
- A frame has two layers, the base and `overlay: true`. In each, a quad is under a triangle, a picture, a stroke, an icon and a glyph, in this order. A band goes up when something later would lie under something earlier.
- Metal draws no glass and no blur. macOS does, see `native.blood`.
- A key goes to `v.on_key` of the focus, then to `v.on_input`, unless that passes it on, then to the text field, then to `v.key`, and at last to Tab, Return and Escape.
- `v.on_click`, `on_drag`, `on_key`, `spring_size`, `shared` and `describe*` belong to the node that closed last, or to the open container before its first child.
- `on_input`, `on_drag` and the fields ask `draw` again when an event comes, to find the closure. Such a draw skips containers that can’t hold the target, so `draw` must not count on running whole.
- `Insets.zero()` clears a padding, `Insets.unset()` leaves the default one. `min_w` and `min_h` win over `max_w` and `max_h`.
- Reading `v.width()` or `v.height()` builds the frame anew on every resize, `v.vp()` doesn’t.
