# Working on Giftapfel

- The project is public. Keep secrets, private data and local paths out of commits.
- Push small, working steps straight to `origin/main`. No branches, no pull requests. Never force-push.
- Sidebars, inspectors, toolbars and dividers are our own. From macOS we take materials, glass, menus, alerts and small controls. Never use `NSSplitView` or `NSToolbar` for their layout.
- Symbols are SF Symbols.
- Tests and captures never take the keyboard, the mouse or the front window: `GIFTAPFEL_BACKGROUND=1` opens windows behind the others.
- Example apps show made-up data only.
