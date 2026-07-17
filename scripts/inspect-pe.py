#!/usr/bin/env python3
"""Create a passive inventory of extracted Windows application files.

The script never executes an inspected file. It uses hashes plus the host's
`file`, `objdump`, and (when present) `exiftool` commands.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


def run_text(argv: list[str]) -> str:
    try:
        result = subprocess.run(
            argv, check=False, stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, errors="replace",
        )
    except FileNotFoundError:
        return ""
    return result.stdout.strip()


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def pe_details(path: Path, file_type: str) -> tuple[str, str, str, str, str]:
    if "PE32" not in file_type:
        return "", "", "", "", ""
    architecture = "x86-64" if "PE32+" in file_type else "x86"
    objdump = run_text(["objdump", "-p", os.fspath(path)])
    signed = "yes (security directory present)" if "Security Directory" in objdump else "no evidence"
    product = version = company = ""
    metadata = run_text([
        "exiftool", "-j", "-ProductName", "-FileVersion", "-CompanyName", os.fspath(path)
    ])
    if metadata:
        try:
            item = json.loads(metadata)[0]
            product = str(item.get("ProductName", ""))
            version = str(item.get("FileVersion", ""))
            company = str(item.get("CompanyName", ""))
        except (ValueError, IndexError, TypeError):
            pass
    return architecture, signed, product, version, company


def markdown_cell(value: object) -> str:
    return str(value).replace("|", "\\|").replace("\n", " ")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="directory or file to inspect")
    parser.add_argument("--csv", type=Path, required=True, dest="csv_path")
    parser.add_argument("--markdown", type=Path, required=True, dest="md_path")
    args = parser.parse_args()
    root = args.root.resolve()
    if not root.exists():
        parser.error(f"input does not exist: {root}")
    paths = [root] if root.is_file() else sorted(path for path in root.rglob("*") if path.is_file())

    rows: list[dict[str, object]] = []
    for path in paths:
        relative = path.name if root.is_file() else path.relative_to(root).as_posix()
        file_type = run_text(["file", "-b", "--", os.fspath(path)])
        architecture, signed, product, version, company = pe_details(path, file_type)
        rows.append({
            "path": relative, "size": path.stat().st_size, "sha256": sha256(path),
            "extension": path.suffix.lower(), "file_type": file_type,
            "pe_architecture": architecture, "authenticode": signed,
            "product": product, "version": version, "company": company,
        })

    fields = list(rows[0]) if rows else [
        "path", "size", "sha256", "extension", "file_type", "pe_architecture",
        "authenticode", "product", "version", "company",
    ]
    args.csv_path.parent.mkdir(parents=True, exist_ok=True)
    args.md_path.parent.mkdir(parents=True, exist_ok=True)
    with args.csv_path.open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)

    pe_count = sum(bool(row["pe_architecture"]) for row in rows)
    with args.md_path.open("x", encoding="utf-8") as stream:
        stream.write("# Inventario estatico do instalador extraido\n\n")
        stream.write(f"- Raiz analisada: `{root}`\n- Arquivos regulares: {len(rows)}\n- Arquivos PE: {pe_count}\n\n")
        stream.write("A coluna Authenticode indica somente a presenca do diretorio PE de seguranca; nao e validacao criptografica.\n\n")
        stream.write("| Caminho | Bytes | SHA-256 | Tipo | Arquitetura | Authenticode | Produto/versao |\n")
        stream.write("|---|---:|---|---|---|---|---|\n")
        for row in rows:
            product_version = " ".join(filter(None, [str(row["product"]), str(row["version"])]))
            stream.write(
                "| {path} | {size} | `{sha256}` | {file_type} | {arch} | {signed} | {product} |\n".format(
                    path=markdown_cell(row["path"]), size=row["size"], sha256=row["sha256"],
                    file_type=markdown_cell(row["file_type"]), arch=row["pe_architecture"],
                    signed=markdown_cell(row["authenticode"]), product=markdown_cell(product_version),
                )
            )
    print(f"inventoried {len(rows)} files ({pe_count} PE files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
