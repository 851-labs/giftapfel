# Giftapfel

A UI library for native Mac apps, written in [Blood](https://github.com/anomalyco/blood).

Metal draws the content, so long lists and moving things stay fast. macOS draws what only macOS can: the blur of sidebars, inspectors and toolbars, Liquid Glass, menus, alerts and controls.

*Giftapfel* is German for “poison apple”. *Gift* is English for “present”.

**This is very new.** The engine works, and the library on top of it is being built now. Anything can change.

## Try it

You need Apple silicon, macOS 26 or newer and Xcode’s command line tools.

```sh
./b check     # installs the pinned compiler into .toolchain, then checks everything
./b pixelbook # opens the gallery of all parts
./b help      # lists the examples and the rest
```

An example’s app is called after this repository, such as “Giftapfel Finder”, so you can tell it from the Mac’s own.

## What is here

| Folder | What it is |
|---|---|
| `pkg/ui` | The engine: layout, text, input, motion, accessibility and the Metal renderer. It is a changed copy of Blood’s own `ui`, by way of [Miso](https://github.com/851-labs/miso) |
| `pkg/giftapfel` | The window of an app: its sidebar, inspector and toolbar, and pieces of glass |
| `pkg/abi` | How C and Blood share types |
| `pkg/kit` | What Metal draws for an app: text, text fields, lists, scrolling, transcripts, Markdown and code, in the Mac’s colors, type and motion |
| `pkg/replay` | What every app starts with: options, captures without a window, replays and the frame HUD |
| `pkg/text` | Markdown and source highlighting, without drawing |
| `pkg/appkit` | AppKit’s own colors and fonts, to hold the kit’s against in tests |
| `examples/hello` | The smallest app with a sidebar, an inspector and a toolbar, to start your own from |
| `examples/finder` | A copy of the Finder’s window on made-up files, with its four views. It never touches the disk |
| `examples/messages` | A copy of the Mac’s Messages window on made-up chats. It sends nothing |
| `examples/pixelbook` | The window, AppKit’s controls, glass and what the kit draws, on one page. [docs/TOOLS.md](docs/TOOLS.md) says how to capture it |
| `examples/mail` | A copy of Mail’s window on made-up letters: mailboxes, a list and threads. It never sends or reads mail |
| `examples/siri` | A copy of the Mac’s Siri app on made-up conversations, with answers in Markdown and code. It asks nobody and never listens |
| `examples/music` | A copy of Apple Music’s window on made-up artists, with covers drawn in code. It plays no sound |

## One private feature of macOS

Controls on a toolbar look exactly as in a real `NSToolbar`. No public API does that outside of one, so our glass answers a private question of AppKit, `_semanticContext`, with “toolbar”. It is all in [one file](pkg/ui/mac/toolbar_look_mac.inc), and without it the controls fall back to a close public look. Apple may reject apps with private API from the App Store, so for one of those add `"-DGIFTAPFEL_PUBLIC_API_ONLY"` to `c_flags` in [pkg/ui/package.blood](pkg/ui/package.blood): the feature is then not in the app at all.

## License

[MIT](LICENSE). Blood’s engine has [its own MIT license](pkg/ui/LICENSE).
