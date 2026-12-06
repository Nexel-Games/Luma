from typing import Any


class Material:
    path: str
    name: str
    settings: dict[str, Any]

    def add_node(
        self,
        expression_type: str,
        x: float = 0.0,
        y: float = 0.0,
        properties: dict[str, Any] | None = None,
    ) -> int: ...

    def connect(
        self,
        from_node: int,
        from_pin: int,
        to_node: int,
        to_pin: int,
    ) -> None: ...

    def set_settings(self, settings: dict[str, Any]) -> Material: ...
    def save(self) -> None: ...


def supported_settings() -> dict[str, dict[str, Any]]: ...
SUPPORTED_SETTINGS: dict[str, dict[str, Any]]
def create(path: str = "/Game/Materials/M_New", **kwargs: Any) -> Material: ...
def load(path: str) -> Material: ...
def generate(
    path: str,
    graph: dict[str, Any] | None = None,
    name: str | None = None,
    settings: dict[str, Any] | None = None,
) -> Material: ...
