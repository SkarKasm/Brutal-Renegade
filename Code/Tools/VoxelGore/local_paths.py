"""Reads local-paths.cfg (repo root, gitignored): this PC's folders."""
from pathlib import Path

CONFIG = Path(__file__).resolve().parents[3] / 'local-paths.cfg'


def local_path(key):
    if not CONFIG.is_file():
        raise SystemExit(f'{CONFIG.name} not found: copy local-paths.example.cfg to {CONFIG.name} and fill it in.')
    for line in CONFIG.read_text(encoding='utf-8-sig').splitlines():
        name, _, value = line.partition('=')
        if name.strip() == key and value.strip():
            return Path(value.strip())
    raise SystemExit(f'{key} is not set in {CONFIG.name}.')
