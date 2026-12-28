# abi

One layout for Blood, C and Metal. `@derive(abi.C, abi.Metal)` on a `@repr(C)` struct spells it in both, with asserts on its size, alignment and offsets. `@derive(abi.C)` on an `extern service` spells the prototypes of its functions. `./b headers` writes the engine's headers with it, and a test says when they are old.
