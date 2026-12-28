# Giftapfel

A UI library for native Mac apps, written in [Blood](https://github.com/anomalyco/blood).

Metal draws the content, so long lists and moving things stay fast. macOS draws what only macOS can: the blur of sidebars, inspectors and toolbars, Liquid Glass, menus, alerts and small controls.

*Giftapfel* is German for “poison apple”. *Gift* is English for “present”.

**This is very new.** The engine works, and the library on top of it is being built now. Anything can change.

## Try it

You need Apple silicon, macOS 26 or newer and Xcode’s command line tools.

```sh
./b check     # installs the pinned compiler into .toolchain, then checks everything
./b help      # lists the apps
```

## What is here

| Folder | What it is |
|---|---|
| `pkg/ui` | The engine: layout, text, input, motion, accessibility and the Metal renderer. It is a changed copy of Blood’s own `ui`, by way of [Miso](https://github.com/851-labs/miso) |
| `pkg/abi` | How C and Blood share types |

## License

[MIT](LICENSE). Blood’s engine has [its own MIT license](pkg/ui/LICENSE), and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has the rest.
