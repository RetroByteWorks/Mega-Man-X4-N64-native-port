# Public build dependencies

The repository contains source, tests and build tooling only. A local build
requires:

- GNU Make and a C compiler for host regression tests.
- Python 3 for asset conversion and validation tools.
- libdragon with the mips64-elf compiler, binutils and `mkdfs` for an N64 ROM
  build.
- Authorized local game/stage inputs supplied by the developer. These inputs
  are not published here; no ROM, ELF, DFS, extracted PS1 data or proprietary
  asset archive is required to review the source and host tests.

The Makefile keeps the accepted development defaults: aggregate USB logging,
triple buffering, frame profiling/logging, half-strength glass blending and
searchlight movement enabled; detailed profiling, benchmark mode, budget
diagnostics and rectangle merging disabled.
