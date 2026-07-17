#!/usr/bin/env bash

set -Eeuo pipefail

readonly SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd)"
prefix="$PROJECT_ROOT/wine/prefix"
if (($# == 3)) && [[ "$1" == --prefix ]]; then
    prefix="$2"
    shift 2
fi
readonly PREFIX="$prefix"

if (($# != 1)); then
    printf 'Usage: %s [--prefix PREFIX] OUTPUT_FILE\n' "$0" >&2
    exit 2
fi

case "$PREFIX" in
    "$PROJECT_ROOT/wine/prefix"|"$PROJECT_ROOT/wine/prefix-runtime64") ;;
    *) printf 'Unsupported snapshot prefix: %s\n' "$PREFIX" >&2; exit 2 ;;
esac

output="$1"
case "$output" in
    "$PROJECT_ROOT"/wine/snapshots/*.txt) ;;
    *)
        printf 'Snapshot output must be inside wine/snapshots: %s\n' "$output" >&2
        exit 2
        ;;
esac

if [[ -e "$output" || -L "$output" ]]; then
    printf 'Refusing to overwrite snapshot: %s\n' "$output" >&2
    exit 1
fi

mkdir -p "$PREFIX" "$(dirname -- "$output")"

{
    printf '# Wine prefix snapshot\n'
    printf '# generated_utc=%s\n' "$(date --utc +'%Y-%m-%dT%H:%M:%S.%NZ')"
    printf '# prefix=%s\n' "$PREFIX"
    printf '# columns: type<TAB>relative_path<TAB>size<TAB>mtime_utc<TAB>sha256_or_dash\n'

    while IFS= read -r -d '' path; do
        relative="${path#"$PREFIX"/}"
        if [[ -f "$path" && ! -L "$path" ]]; then
            size="$(stat -c '%s' "$path")"
            mtime="$(date --utc --date="@$(stat -c '%Y' "$path")" +'%Y-%m-%dT%H:%M:%SZ')"
            hash="$(sha256sum "$path")"
            hash="${hash%% *}"
            printf 'f\t%s\t%s\t%s\t%s\n' "$relative" "$size" "$mtime" "$hash"
        elif [[ -L "$path" ]]; then
            target="$(readlink -- "$path")"
            printf 'l\t%s -> %s\t-\t-\t-\n' "$relative" "$target"
        elif [[ -d "$path" ]]; then
            mtime="$(date --utc --date="@$(stat -c '%Y' "$path")" +'%Y-%m-%dT%H:%M:%SZ')"
            printf 'd\t%s\t-\t%s\t-\n' "$relative" "$mtime"
        fi
    done < <(find "$PREFIX" -mindepth 1 -print0 | sort -z)
} >"$output"

printf 'Created snapshot: %s\n' "$output"
