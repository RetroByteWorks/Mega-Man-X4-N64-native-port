"""Format-neutral animation timing and object-lifetime helpers."""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Lifetime:
    object_id: str
    start_frame: int
    end_frame: int

    @property
    def frame_count(self) -> int:
        return self.end_frame - self.start_frame + 1


def object_lifetimes(frame_objects: list[set[str] | list[str] | tuple[str, ...]]) -> list[Lifetime]:
    """Extract contiguous visible intervals for arbitrary object identifiers."""
    active: dict[str, int] = {}
    result: list[Lifetime] = []
    for frame, objects in enumerate(frame_objects):
        current = set(objects)
        for object_id in list(active):
            if object_id not in current:
                result.append(Lifetime(object_id, active.pop(object_id), frame - 1))
        for object_id in current:
            active.setdefault(object_id, frame)
    last = len(frame_objects) - 1
    result.extend(Lifetime(object_id, start, last)
                  for object_id, start in active.items())
    return sorted(result, key=lambda value: (value.start_frame, value.object_id))


def frame_duration_us(hz: float, frames: int) -> float:
    """Return an idealized duration for reporting, never for runtime scheduling."""
    if hz <= 0:
        raise ValueError("refresh rate must be positive")
    if frames < 0:
        raise ValueError("frame count cannot be negative")
    return frames * 1_000_000.0 / hz

