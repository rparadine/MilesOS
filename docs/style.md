# Coding style

This is how we write code in MilesOS. Layout (indentation, braces and so on) is
handled by `.clang-format`, so this page is about everything it can't decide for
you.

## File headers

Every C, assembly and shell file we write opens with a short comment, so you can
tell what you're looking at before reading any code:

- `File:` the file's name
- `Description:` what it does, in a line or two
- `Future features:` a short list of things we might add later

Code in `third_party/` isn't ours, so leave its headers as they are.

## C

- We write C17 with GNU extensions (`-std=gnu17`). Keep anything specific to one
  compiler in a single header, so switching compilers stays possible.
- Names are in `snake_case`, and macros and constants are in `UPPER_CASE`. Public
  functions start with the name of their subsystem, like `pmm_alloc_page`.
- Write out `struct page` rather than hiding it behind a typedef.
- If no other file needs a function or variable, make it `static`.
- For hardware registers and data stored on disk, size matters, so use the
  fixed-width types from `<stdint.h>`.
- A function that can fail returns 0 or a negative error code, and whoever calls
  it checks the result.
- Hexadecimal numbers get a small `x` and capital digits: `0xAE`.
- Use `//` for one-line comments and `/* */` for longer ones.
- Use comments to explain *why*. If you need one to explain *what* the code does,
  try making the code clearer first.
- If you're following a hardware manual, say which document and section, so the
  next person can look it up.

## Assembly

- Assembly goes in `.asm` files, in NASM syntax. Save inline assembly for tiny
  wrappers around one or two instructions.
- If C can call a function, put its C prototype in a comment above it.

## Kernel rules

- No floating point, ever.
- `ASSERT` is for catching our own mistakes, not for things that can really
  happen, like a disk failing. If the check is quick, use `ASSERT_ALWAYS`.
- Only touch user memory through the copy functions.
- Don't trust anything that comes from a user program, a disk, the network or the
  firmware. Check it before you use it.
- When data is shared, note next to its declaration which lock protects it.

## Build

- Building MilesOS should need nothing more than make, POSIX `sh`, C, GCC,
  binutils and NASM. I'd like MilesOS to run all of these itself, so think
  twice before adding anything to that list.

## Commits

- `main` should always build and boot. If you want to try something risky, do it
  on a branch.
- Keep each commit to one change, and use the message to say why you made it.
