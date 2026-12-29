# Working on Giftapfel

- The project is public. Keep secrets, private data and local paths out of commits.
- Push small, working steps straight to `origin/main`. No branches, no pull requests. Never force-push.
- Metal draws everything in a window: controls, Liquid Glass, materials, menus and alerts too. Never put an AppKit view or layer into a window. Only its frame, its three buttons, the menu bar and file panels are macOS's.
- What Apple has should look and move as Apple's does. `pkg/ui/mac_tests/native.m` compares our glass and materials with AppKit's.
- Symbols are SF Symbols.
- Tests and captures never take the keyboard, the mouse or the front window: `GIFTAPFEL_BACKGROUND=1` opens windows behind the others.
- Example apps show made-up data only.
