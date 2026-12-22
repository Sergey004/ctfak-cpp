# Mod Pack + pakdiff (CTFAK)

Two CLI subcommands, no game file involved:

```
ctfak-cpp modpack <mod-folder>
ctfak-cpp pakdiff [--json] <base.pak> <mod.pak>
```

## modpack — build a mod overlay pak

```
redmoon/
  manifest.json
  red.png
  beep.wav
```

`manifest.json`:

```json
{
  "game": "fnaf4",
  "label": "redmoon",
  "version": "1.0",
  "assets": [
    {"kind": "texture", "name": "red",  "file": "red.png",  "format": "auto"},
    {"kind": "sound",   "name": "beep", "file": "beep.wav", "format": "wav"},
    {"kind": "text",    "name": "fnaf4_cs_00", "file": "cs_00.txt", "format": "utf8"}
  ]
}
```

Writes `<game>_<label>.pak` plus a `<game>_<label>.json` sidecar next
to the manifest. The pak is a normal v1 `FNAF` container (the same
`buildPak` the Recomp Pack tool uses), so the console's `PakLoader`
applies it as an overlay by asset name. Textures are PNGs: decoded
(inflated via the linked zlib, all scanline filters, 8/16-bit,
grey/RGB/palette/grey+alpha/RGBA), padded to a 32-pixel grid with
edge replication, then DXT1 when fully opaque or DXT5 otherwise
(`"format": "dxt1" | "dxt5" | "argb"` forces the format; `"argb"` is
raw A8R8G8B8). Sounds are PCM WAV (kept whole, RIFF header intact)
or MP3 (passthrough blob, decoded by the game runtime). Texts are
UTF-8 files, one string per file, stored verbatim (no NUL terminator;
the entry carries `dataSize`). `"format": "utf16le"` converts the
file to UTF-16LE (encoding 1); omitted or `"utf8"` keeps it as UTF-8
(encoding 0). The game transliterates non-ASCII into its ASCII-only
font atlas. Asset names
are the pak lookup names — reuse a base-pak name to replace an
asset, or invent one to add a new one.

The sidecar records the whole-pak SHA-256 (and per-source-asset
digests). SHA-256 here is only a *content fingerprint* for diffing
and auditing: nothing is signed and no trust decision is made.

## pakdiff — compare original vs modified pak

Matches textures and sounds by kind + name (case-sensitive) and
hashes each blob with SHA-256, computed in CTFAK only:

* `unchanged` — same name, same digest (a `[fmt 0 -> 2]`-style note
  is shown when only entry metadata differs);
* `changed` — same name, different digest, old -> new hex printed;
* `added` — only in the modified pak;
* `removed` — only in the original pak.

Whole-file digests for both paks are printed first, so a rebuilt pak
that differs only in layout still diffs as all-unchanged. `--json`
emits the same report as a JSON document (`entries` + `summary`).

Both subcommands are covered by the `ctfak-tests` suite (SHA-256
NIST vectors, PNG round-trip, mod-pack build, pakdiff change/add/
remove detection).
