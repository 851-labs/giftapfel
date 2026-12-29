# Giftapfel

A UI library for native Mac apps, written in [Blood](https://github.com/anomalyco/blood).

Metal draws everything in one layer: text, controls, menus, alerts, Liquid Glass and the blur of toolbars. There are no AppKit views in a window. Shaders recreate what Apple draws, and tests compare glass and materials with AppKit’s.

*Giftapfel* is German for “poison apple”. *Gift* is English for “present”.

**This is very new.** Anything can change.

## Try it

You need Apple silicon, macOS 26 or newer and Xcode’s command line tools.

```sh
./b check     # installs the pinned compiler into .toolchain, then checks everything
./b giftapfel # opens the gallery of all parts
./b help      # lists the examples and the rest
```

An example’s app is called after this repository, such as “Giftapfel Finder”, so you can tell it from the Mac’s own.

## What is here

| Folder | What it is |
|---|---|
| `pkg/ui` | The engine: layout, text, input, motion, accessibility and the Metal renderer, with the shaders for glass and materials. It is a changed copy of Blood’s own `ui`, by way of [Miso](https://github.com/851-labs/miso) |
| `pkg/giftapfel` | The window of an app: its sidebar, inspector and toolbar, and pieces of glass |
| `pkg/abi` | How C and Blood share types |
| `pkg/kit` | Controls, fields, menus, alerts, popovers, lists, scrolling and Markdown, in the Mac’s colors, type and motion |
| `pkg/transcript` | A conversation as in Miso’s Agents: rows of Markdown that stream, fly, fold, select and scroll |
| `pkg/replay` | What every app starts with: options, captures without a window, replays and the frame HUD |
| `pkg/text` | Markdown and source highlighting, without drawing |
| `pkg/appkit` | AppKit’s own colors and fonts, only to compare the kit’s with in tests |
| `examples/hello` | The smallest app with a sidebar, an inspector and a toolbar, to start your own from |
| `examples/finder` | A copy of the Finder’s window on made-up files, with its four views. It never touches the disk |
| `examples/messages` | A copy of the Mac’s Messages window on made-up chats. It sends nothing |
| `examples/giftapfel` | Every control, menu and piece of glass, on one page. [docs/TOOLS.md](docs/TOOLS.md) says how to capture it |
| `examples/mail` | A copy of Mail’s window on made-up letters: mailboxes, a list and threads. It never sends or reads mail |
| `examples/siri` | A copy of the Mac’s Siri app on made-up conversations, with answers in Markdown and code. It asks nobody and never listens |
| `examples/music` | A copy of Apple Music’s window on made-up artists, with covers drawn in code. It plays no sound |

## What stays macOS’s

The frame of a window, its three buttons, the menu bar and file panels. And one thing that Metal can’t do: it doesn’t see what is behind the window, so a sidebar is a solid tone and has no tint of the desktop.

## License

[MIT](LICENSE). Blood’s engine has [its own MIT license](pkg/ui/LICENSE). The optics of glass began as a port of [ZeroKit](https://github.com/OskarGroth/ZeroKit), which is MIT too: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
