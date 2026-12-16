SpoolmanScale 0.9.3 + sdfp
==========================

Upstream SpoolmanScale v0.9.3 (Niko11111/SpoolmanScale) with the additions for
3dfilamentprofiles.com (sdfp), carried over from the 0.8.3 build. Without the
settings below the scale behaves like upstream.

Files
  firmware.bin          upload in the scale's web UI: Firmware page (OTA)
  firmware.factory.bin  full image for a USB/web flasher (bootloader+partitions)
  sdfp.patch            all changes against upstream v0.9.3 (patch -p1 in the
                        repo root; touches src/ and tools/)
  PORTING-0.9.3.md      how the port was done, what changed, what to test

What changed against the 0.8.3 build
  - Rebased on upstream 0.9.3 (PN7160 reader, TigerTag and Creality CFS
    tags, new tag settings screen, sound, AMS, label media ... - see the
    upstream release notes).
  - SCAN SOUNDS: our own sound feature is GONE. Upstream 0.9.3 has its own:
    Settings -> Display -> Sound (master switch, volume slider, a switch per
    event, chime or beep tone set). It is off by default, so switch it on
    once after flashing. The old setting "Scan sound" (sound_vol) is no
    longer read.
    Kept from ours: a tag carrying a spool URL that is about to link itself
    does not play upstream's "unknown tag" sound. Upstream has no sound for
    a link, so the old link chime is not there any more.
  - TAG FORMAT NUMBERS: upstream now uses 4 for Creality and 5 for TigerTag,
    the numbers our Spool URL formats had. Ours are now 6 (Spool URL) and 7
    (Spool URL + OpenSpool). On the first boot the saved tag format is moved
    once: a 4 or 5 left by an earlier sdfp build becomes 6 or 7. (If you
    picked TigerTag under a plain upstream 0.9.x before flashing this, pick
    it again once.) Tags already written are not affected - only the setting.
  - The URL formats sit in upstream's new format picker (Settings -> Scale ->
    Tag writing -> Format) and in the browser's Tag options and Tags page,
    right after OpenSpool.
  - Upstream's "Always" write mode now asks first before overwriting a tag
    that holds someone else's record. A tag with only a spool URL does not
    count as foreign: the write keeps the URL and adds the record.

  - FIX (upstream bug in 0.9.3): a brand-new NTAG, which comes NDEF-
    formatted with an empty message (03 00 FE), was taken for an unreadable
    tag. It never read as "blank", so "Always" asked before writing it. It now
    reads as blank and is written without the question, like an erased tag.

1. LABELS
   Scale web UI -> Printer page -> "Label service": http://<nuc-ip>:8710
   More info then offers "Spool label" and "Filament label", rendered by the
   sdfp service (it needs SPOOLMAN_URL and resvg-py). Either falls back to the
   scale's own label (the layout from the label editor) if the service is
   unreachable or answers with the wrong size. The request sends the head's
   dpi (203.2 or 300). The print sheet and the browser label editor always
   print the scale's own layout. No service update needed.

2. SPOOL URL ON TAGS
   Writing: two extra tag formats:
     Spool URL              https://spooldb.com/s/<code> as an NDEF URI record -
                            exactly what the phone app writes; fits an NTAG213
     Spool URL + OpenSpool  the URL, then the usual OpenSpool record, in one
                            NDEF message (needs an NTAG215)
   The code is the spool's sdfp short code (Spoolman extra sdfp_short_code, set
   by `sdfp spoolman all`); a spool without one cannot be written this way.

   A tag that already carries a spool URL keeps it: with OpenSpool or FilaMan
   selected, every write from the scale writes "Spool URL + OpenSpool" to it
   instead. On an NTAG213, where both do not fit, nothing is written and the
   URL stays.

   Reading: a tag that carries a spool URL and is not linked yet links itself to
   that spool on the first scan - no picking from the list, and no unknown-spool
   card. It never takes a tag another spool holds. After linking itself, such a
   tag gets the same tag write a link from the list gets (Tag writing: Off /
   Ask / Always). A known spool whose tag carries only the URL is offered the
   OpenSpool record once (Ask) or gets it straight away (Always).

3. FIX: LINKED SPOOLS IN THE LINK LIST (upstream bug, still in 0.9.3)
   Against Spoolman 0.27 the scale links into Spoolman's own tag relation. The
   link list only looked at the extra tag fields, so spools linked that way
   were still offered as free. They now count as linked.

SIZE / PARTITIONS
   firmware.bin is 4,177,552 bytes (upstream 0.9.3 alone is about 4.16 MB), so
   it needs the 6 MB app slots, like upstream since 0.8.3. A scale running the
   0.8.3 sdfp build has them: upload firmware.bin on the Firmware page. If the
   page refuses (nothing is written then), flash firmware.factory.bin once
   over USB with the web flasher - settings stay.

Do NOT use "Update via GitHub" on the scale: it installs the upstream release
and drops these changes. Upstream releases need the patch re-applied and rebuilt.

License: upstream is GPL-3.0-or-later. Sharing this build is allowed under the
GPL, as long as the source goes with it (upstream source + sdfp.patch).
