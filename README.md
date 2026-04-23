# Ascension to the Throne: Valkyrie — Music Stutter Fix

A one-byte binary patch that removes the music stutter / repeated
fragment looping in **Ascension to the Throne: Valkyrie** (2008, 1C)
on modern Windows.

## Symptom

Background music on most in-game continents plays a short fragment,
then skips back and loops it, then plays a little further, then
skips again — every few seconds. Main menu music is unaffected.

The bug is in the game itself, not in Windows, not in DirectSound,
not in your drivers. It has been present since the original release
and silently never fixed. It is triggered by a specific edge case in
the game's audio feeder arithmetic that happens reliably on fast CPUs.

## What this patch does

Exactly one byte is changed in the game's EXE:

```
file offset 0x2F1406:   0x76  ->  0x72
```

In x86 terms this turns a `JBE` (jump-if-below-or-equal) into a `JB`
(jump-if-strictly-below). That removes the degenerate equality case
that produces an invalid buffer offset. No DLL replacement, no
wrapper, no audio engine swap, no dependencies. The game runs
exactly as before, just without the stutter.

## How to use

1. Put `atthrone_music_fix.exe` in the same folder as the game's main
   executable (usually `ATThrone.exe`).
2. Double-click it, or open a terminal there and run:

   ```
   atthrone_music_fix.exe
   ```

3. Done. Launch the game and listen.

No installers, no Python, no DLLs, no services. ~42 KB, standalone.

### Other invocations

```
atthrone_music_fix.exe apply            # default (same as no args)
atthrone_music_fix.exe revert           # undo the patch
atthrone_music_fix.exe "C:\path\to\your.exe" apply
```

## Safety

- The patch changes exactly **one byte** (the `JBE` opcode `0x76`
  becomes `JB` `0x72`). The second byte of the instruction (the jump
  distance, `0x04`) is unchanged. Nothing else in the EXE is touched.
- Before writing, the tool verifies a 14-byte signature around the
  patch site. If the EXE doesn't match the expected version, the
  patcher refuses to do anything.
- A backup of the original two-byte instruction is saved next to the
  EXE as `.bak_musicfix` (so `revert` works even on an already-patched
  file).
- Fully reversible with `revert`.

## Compatibility

Confirmed working on the build with original file size 4,973,800 bytes
and the following signature at file offset 0x2F1406:

```
76 04 2B F8 EB 08 2B F8 81 C7 40 C4 0A 00
```

If the patcher says "signature mismatch", your copy is a different
build / re-pack. In that case open an issue with your EXE's size
and MD5, or disassemble around VA `0x6F1406` and confirm the same
pattern still exists (possibly at a different offset).

## Technical note for the curious

Simplified disassembly of the buggy routine:

```asm
0x006F13FC: mov  eax, [esi+0x10]    ; play_pos
0x006F13FF: push edi
0x006F1400: mov  edi, [esp+0x1c]    ; write_pos
0x006F1404: cmp  edi, eax
0x006F1406: jbe  0x006F140C         ; <<< 76 04 — the bug
0x006F1408: sub  edi, eax           ;     normal branch
0x006F140A: jmp  0x006F1414
0x006F140C: sub  edi, eax           ;     wraparound branch
0x006F140E: add  edi, 0xAC440       ;     += bufferBytes (705600)
0x006F1414: ...                     ; edi is used as Lock() dwOffset
```

When `write_pos == play_pos` (perfectly normal, happens constantly),
`JBE` takes the wraparound branch and produces `edi = 0 + 705600 =
705600`, which is then passed as `dwOffset` to
`IDirectSoundBuffer::Lock`. System DirectSound silently accepts it
and replays stale data from the wrap — the audible fragment loop.

Changing `JBE` (`0x76`) to `JB` (`0x72`) means the equality case
falls through to the normal branch, yielding `edi = 0`, which is
the correct offset.

That's the entire fix. Twenty years of stutter, one byte of silence.

## License

Public domain. Do whatever you want with it.
