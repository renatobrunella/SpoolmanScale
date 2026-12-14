# Porting the sdfp changes from SpoolmanScale 0.8.3 to 0.9.3

Date: 2026-12-14. Result: `SpoolmanScale-0.9.3/` patched in place, and this folder.
Status: builds clean, upstream `scripts/check.sh` passes (warnings only), all 79
`test/*.py` pass. **Not yet flashed.**

## Method (same as for 0.8.3)

All in `/tmp/ss093/`:
1. Pristine 0.8.3 = `SpoolmanScale-0.8.3/` with the 0.8.3 `sdfp.patch` reversed.
2. Git repo `/tmp/ss093/git`: commit `upstream 0.8.3`, branch `sdfp` = the patch
   (diffed identical to the patched 0.8.3 folder), branch `up` = `upstream 0.9.3`
   (a copy of the then-pristine `SpoolmanScale-0.9.3/`).
3. `git rebase up` on `sdfp` (zdiff3). 0.9.3 changed 729 files; 25 files conflicted.
4. Patch = `diff -ruN` of `git archive up` vs `git archive sdfp`. Applied to a fresh
   copy of the 0.9.3 folder it reproduces the built tree byte for byte; then applied
   to `SpoolmanScale-0.9.3/` (confirmed identical to the `up` tree first).

Note: `patch -R` leaves empty files behind; they showed up as modify/delete
conflicts for the new files and were taken as they were.

## What upstream changed that mattered

| Area | Upstream 0.9.3 | What was done |
|---|---|---|
| Sound | Own `hardware/sound.{h,cpp}`: switch, volume, per-event switches, `SND_TAG_UNKNOWN` in `querySpoolman()` | Our `services/sound.*`, `sound_vol` setting, `STR_SOUND*` rows and the SET_ENUM stepping in `ui_common.cpp` **removed**. `lookup_scan.cpp`: unknown sound skipped when `spoolUrlOnTag()` (new, `spool_url.h`) |
| Tag formats | `TAG_FMT_CREALITY = 4`, `TAG_FMT_TIGERTAG = 5` | Ours renumbered to `TAG_FMT_URL = 6`, `TAG_FMT_URL_OPENSPOOL = 7`. One-time migration in `loadPrefs()` (NVS flag `sdfp_fmt_v2`). `TAG_FMT_WRITABLE` includes TigerTag |
| `tag_write.cpp` | Split into `tag_write.cpp`, `tag_inspect.cpp`, `tag_format_openspool.cpp`, `tag_format_ace.cpp`, `tag_format_tigertag.cpp`, `ntag_pages.cpp` + `tag_write_internal.h` (namespace `tagw`), `tagWriteFail()` | NDEF message writer/reader, URI record, three-byte TLV → `tag_format_openspool.cpp`; `tagDescribe`/`tagPreview`/`tagInfoJson`/`tagWriteFormatFor` → `tag_inspect.cpp`; dispatch + labels → `tag_write.cpp`. `ndefRecord()` takes a struct (5-parameter ratchet) |
| Format lists | New `tag_settings_screen.cpp` picker (`scale_menu.cpp` tag screen gone), `page_tags_opts.cpp`, `web_tag_link.cpp`, `tag_pending.cpp` | URL formats added to each; new rows `STR_TWF_URL_OS_SUB`, `STR_TWF_URL_SUB` |
| Tag write popup | `s_write_fmt`, `showTagWriteAskPopupFmt()`, CFS variants, unfinished-write question | `tagWriteFormatFor()` applied where `s_write_fmt` comes from the setting; URL-record question ported |
| After a link | `tagwrite_after_link_fmt`, MIFARE/Creality branches, maker TigerTag check | `spoolFlowTagWriteAfterLink()` fills the NTAG branch (also skips a maker's TigerTag) |
| "Always" mode | `tagOnReaderHoldsForeign()` asks before overwriting a foreign record | A URL-only tag is not foreign (`tag_create_ntag.cpp`) |
| NFC scan | Moved from `app_loop.cpp` to `app/tag_scan_ntag.cpp` | `spoolUrlAfterLookup()` hook moved there |
| Labels | `qr_left_off`, media ranges, tape printers | `printSpoolLabel(..., service)` redone on upstream's; label-service card on the printer page re-added |
| Link list | `spoolHasAnyTag()` still ignores `spool["tags"]` | Fix still needed, re-applied |
| Settings check | `tools/settings_sides.tsv` (check.sh rule 16) | Rows for `label_svc` (web) and `sdfp_fmt_v2` (internal) |

## Strings
Upstream `lang.h` / `lang.cpp` / `tools/lang_fr.jsonl` taken as they are, our 12
rows inserted after `STR_TW_FMT_ACE`, `STR_PRN_ERR_NO_SPOOL`, `STR_TWF_ACE_SUB`,
then `tools/lang_fr.py emit` (DE/EN verified identical). `coverage`: 0 missing;
`check`: 0 errors, no warnings on our rows.

## Fix found on the scale (2026-12-14)
Upstream bug: `tagDescribe()` returned "read failed" for an NTAG whose page 4 is an
empty NDEF TLV (`03 00 FE`, the factory state). The tag never got a description, so
`tagOnReaderHoldsForeign()` (`!ti->fmt[0]`) asked before writing it even in "Always".
Now an empty TLV falls through to the blank check (`tag_inspect.cpp`). Worth
reporting upstream.

## Build
`/tmp/fwbuild/venv` (Python 3.14, PlatformIO 6.2.0, truststore `.pth` - add it only
AFTER `pip install`, or pip recurses), `PLATFORMIO_CORE_DIR=/tmp/fwbuild/core`.
Same pioarduino 55.03.312-1, but 0.9.3 uses `custom_sdkconfig`: the first run
compiles the IDF libs (~11 min) and ends with "Explicit exit, status 1"; run again.
The build's `copy_release.py` deletes `dependencies.lock` and edits `manifest.json`
in the tree - `git checkout` them before diffing.
RAM 37.6 %, flash 4,057,667 / 6,291,456 (64.5 %).

## To test on the scale
- Tag format setting after the update shows the URL format you had (migration).
- Upstream sound on: a URL tag that links itself gives no "unknown" sound.
- Auto-link of a URL tag, no unknown-spool card; then the tag write question.
- URL + OpenSpool write; URL kept when OpenSpool is selected; "Always" does not ask.
- More info label buttons (spool / filament, and the fallback with the service off).
- Link list leaves out natively linked spools.
