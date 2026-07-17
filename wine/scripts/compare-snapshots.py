#!/usr/bin/env python3
"""Compare two snapshots created by snapshot-prefix.sh."""

from __future__ import annotations

import argparse
from pathlib import Path


def load(path: Path) -> dict[str, tuple[str, ...]]:
    entries: dict[str, tuple[str, ...]] = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith("#"):
            continue
        fields = tuple(line.split("\t"))
        entries[fields[1]] = fields
    return entries


def section(stream, title: str, paths: list[str], state: dict[str, tuple[str, ...]]) -> None:
    stream.write(f"## {title}\n\n")
    if not paths:
        stream.write("Nenhum.\n\n")
        return
    for path in paths:
        fields = state.get(path)
        suffix = "" if fields is None else f" ({fields[0]}, {fields[2]} bytes)"
        stream.write(f"- `{path}`{suffix}\n")
    stream.write("\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"refusing to overwrite: {args.output}")
    before, after = load(args.before), load(args.after)
    created = sorted(after.keys() - before.keys())
    removed = sorted(before.keys() - after.keys())
    modified = sorted(path for path in before.keys() & after.keys() if before[path] != after[path])
    executables = [p for p in created if p.lower().endswith((".exe", ".com"))]
    dlls = [p for p in created if p.lower().endswith(".dll")]
    configs = [p for p in created if p.lower().endswith((".json", ".xml", ".ini", ".conf", ".dat"))]
    shortcuts = [p for p in created if p.lower().endswith(".lnk")]
    registry = [p for p in modified + created if p.lower().endswith(".reg")]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("x", encoding="utf-8") as stream:
        stream.write("# Diferenca do prefixo Wine apos a instalacao\n\n")
        stream.write(f"Antes: `{args.before}`  \nDepois: `{args.after}`\n\n")
        section(stream, "Executaveis criados", executables, after)
        section(stream, "DLLs criadas", dlls, after)
        section(stream, "Configuracoes criadas", configs, after)
        section(stream, "Atalhos criados", shortcuts, after)
        section(stream, "Arquivos de registro criados ou modificados", registry, after)
        section(stream, "Todos os arquivos criados", created, after)
        section(stream, "Todos os arquivos modificados", modified, after)
        section(stream, "Arquivos removidos", removed, before)
        stream.write("## Interpretacao manual pendente\n\n")
        stream.write("Startup, servicos, drivers, temporarios e desinstalador devem ser classificados apos a instalacao e a exportacao seletiva do registro.\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
