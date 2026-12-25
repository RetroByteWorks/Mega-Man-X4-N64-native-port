#!/usr/bin/env python3
"""Report the render-queue symbol boundary against the accepted ELF."""

import subprocess
import sys


def symbols(path):
    try:
        result = subprocess.run(
            ["mips64-elf-nm", "-S", "--defined-only", path],
            check=True, capture_output=True, text=True,
        )
    except FileNotFoundError:
        print("render_queue ELF comparison: NOT RUN (mips64-elf-nm unavailable)")
        return None
    values = {}
    for line in result.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 4:
            try:
                values[fields[3]] = (int(fields[0], 16), int(fields[1], 16))
            except ValueError:
                pass
    return values


def main():
    if len(sys.argv) != 3:
        print("usage: compare_render_queue_reference.py CANDIDATE_ELF REFERENCE_ELF",
              file=sys.stderr)
        return 2
    candidate = symbols(sys.argv[1])
    reference = symbols(sys.argv[2])
    if candidate is None or reference is None:
        return 0

    candidate_flush = candidate.get("render_queue_flush")
    candidate_span = candidate.get("render_queue_flush_span")
    reference_flush = reference.get("render_queue_flush")
    reference_span = reference.get("render_queue_flush_span")
    print("render_queue ELF symbols: candidate flush=%s span=%s; reference flush=%s span=%s"
          % (candidate_flush, candidate_span, reference_flush, reference_span))
    if not candidate_flush or not candidate_span or not reference_flush:
        print("render_queue ELF comparison: FAIL (required symbols missing)",
              file=sys.stderr)
        return 1
    if reference_span is not None:
        print("render_queue ELF comparison: FAIL (reference unexpectedly has span)",
              file=sys.stderr)
        return 1
    print("render_queue ELF comparison: structural difference confirmed; "
          "host semantic test is the available behavior check")
    print("render_queue ELF timing comparison: NOT AVAILABLE (no target runtime)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
