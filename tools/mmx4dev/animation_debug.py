"""Transport-neutral state model for a development animation debugger.

This module intentionally contains no title IDs, controller APIs, RDP calls, or
USB assumptions.  The runtime adapter supplies frame/object inventories and
uses the resulting state as a read-only overlay on top of the production
command-table decoder.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any


@dataclass(frozen=True)
class DebugCommand:
    """A transport-neutral control command."""

    operation: str
    target: str = ""
    value: int | str | bool | None = None


@dataclass
class AnimationDebugState:
    """Deterministic debugger state applied after a decoded frame."""

    frame_count: int
    current_frame: int = 0
    paused: bool = False
    active: bool = False
    activation_latched: bool = False
    selected_object: str = ""
    hidden_objects: set[str] = field(default_factory=set)
    overrides: dict[str, Any] = field(default_factory=dict)
    original_values: dict[str, Any] = field(default_factory=dict)

    def __post_init__(self) -> None:
        if self.frame_count <= 0:
            raise ValueError("frame_count must be positive")
        self.current_frame = max(0, min(self.current_frame, self.frame_count - 1))

    def set_frame(self, frame: int) -> int:
        self.current_frame = max(0, min(int(frame), self.frame_count - 1))
        return self.current_frame

    def step(self, amount: int) -> int:
        return self.set_frame(self.current_frame + amount)

    def toggle_pause(self) -> bool:
        self.paused = not self.paused
        return self.paused

    def update_activation(self, pressed: int, held: int, chord_mask: int) -> bool:
        """Apply a complete-chord rising edge using normalized button masks."""
        current = pressed | held
        candidate = (current & chord_mask) == chord_mask
        activated = candidate and not self.activation_latched
        self.activation_latched = candidate
        if activated:
            self.active = not self.active
            self.paused = self.active
        return activated

    def set_visibility(self, object_id: str, visible: bool) -> None:
        if visible:
            self.hidden_objects.discard(object_id)
        else:
            self.hidden_objects.add(object_id)

    def toggle_visibility(self, object_id: str) -> bool:
        visible = object_id in self.hidden_objects
        self.set_visibility(object_id, visible)
        return visible

    def is_visible(self, object_id: str) -> bool:
        return object_id not in self.hidden_objects

    def set_override(self, key: str, value: Any, original: Any = None) -> None:
        if key not in self.original_values:
            self.original_values[key] = original
        self.overrides[key] = value

    def reset_override(self, key: str) -> None:
        self.overrides.pop(key, None)
        self.original_values.pop(key, None)

    def reset_all(self) -> None:
        self.hidden_objects.clear()
        self.overrides.clear()
        self.original_values.clear()

    def apply(self, command: DebugCommand) -> None:
        if command.operation == "pause_toggle":
            self.toggle_pause()
        elif command.operation == "frame_set":
            self.set_frame(int(command.value))
        elif command.operation == "frame_step":
            self.step(int(command.value))
        elif command.operation == "visibility_toggle":
            self.toggle_visibility(command.target)
        elif command.operation == "visibility_set":
            self.set_visibility(command.target, bool(command.value))
        elif command.operation == "override_set":
            self.set_override(command.target, command.value)
        elif command.operation == "override_reset":
            self.reset_override(command.target)
        elif command.operation == "reset_all":
            self.reset_all()
        else:
            raise ValueError(f"unsupported debug command: {command.operation}")

    def snapshot(self) -> dict[str, Any]:
        return {
            "frame": self.current_frame,
            "frame_count": self.frame_count,
            "paused": self.paused,
            "active": self.active,
            "selected_object": self.selected_object,
            "hidden_objects": sorted(self.hidden_objects),
            "overrides": dict(sorted(self.overrides.items())),
        }
