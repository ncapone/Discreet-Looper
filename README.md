# SYNTRX II spring reverb + tape loop patch (firmware 1.05)

Unofficial modification of the stock SYNTRX II 1.05 firmware. It is not from Erica Synths. It adds two
effect modes, each switched per patch from a new config-menu page:

- **Spring reverb** (reverb side of the FX switch): page **REVT**, values HALL (stock) / SPRG (spring)
- **Dual-Revox tape loop** (delay side): page **DLYT**, values STCK (stock) / RVOX (tape loop)

Both modes have been tested on hardware and in an ARM emulator.

## Contents

| Folder | What it holds |
|---|---|
| `firmware/` | Ready-built update files: both modes, spring only, tape loop only |
| `patcher/` | `SYNTRX_II_patcher.html`, the browser patcher. Open it locally, drop in the stock `syntrx2_105.syx`, pick the modes, and save the result. It works offline. |
| `source/firmware_patch/` | The code added to the firmware (`patch.c`, `revox_dsp.h`), its linker script, and `build.py`, which builds the patched image and SysEx |
| `source/patcher_core/` | `core.js`, the patcher's SysEx codec and builder (the same code that is in the page), plus a Node test |
| `source/dsp_prototypes/` | Host versions of the two effects with test programs that render the demo audio. The spring prototype is stereo (two springs); the firmware uses one spring, mono, like the stock reverb. |
| `tests/` | Unicorn-based ARM emulator tests of the patched firmware, and the headless-browser test of the patcher page |
| `audio/` | Demos and plots: spring impulse response and plucked notes; 40 s tape-loop demo (4.5 s loop, FEEDBACK 0.9) |

Firmware file checksums (CRC-32 of the .syx):

| File | CRC-32 |
|---|---|
| `syntrx2_105_spring_revox.syx` | 988661469 |
| `syntrx2_105_spring.syx` | 1951409325 |
| `syntrx2_105_revox.syx` | 1913025739 |

## Installing

1. Power the SYNTRX II off and connect it to your MIDI interface.
2. Hold **REC/CLEAR** and **GATE/SEQ** while powering on. The matrix shows the update screen.
3. Send one of the `firmware/` files with a SysEx tool (MIDI-OX, SysEx Librarian). It takes a couple of minutes.
4. Restart. The version still reads 0.05.

**Going back:** send the original `syntrx2_105.syx` the same way. The update writes only from flash offset
0xC000 and never touches the bootloader, so the REC/CLEAR + GATE/SEQ start-up stays available.

## Using the modes

Config pages open with SHIFT + < PATCH. The left encoder moves between pages; the right one changes the value.
The new settings are stored with each patch. Existing patches start on the stock effects.

### Spring reverb (page REVT, right after REVF)
- HALL keeps the stock reverb (TAPE or BBD per FXBD). SPRG switches to the spring.
- TIME: spring length. FEEDBACK: decay, about 0.2 to 6 s. It never self-oscillates.
- Mono on both FX outputs, like the stock reverb. FXBD and REVF have no effect on it.
- Model: dispersive stretched-allpass chain inside a modulated feedback loop (after Välimäki, Parker & Abel,
  "Parametric spring reverberation effect", 2010), plus a high-chirp allpass branch and a 4 kHz lowpass.

### Dual-Revox tape loop (page DLYT, right after DELL)
- STCK keeps the stock delays. RVOX switches to the tape loop.
- TIME: loop length, 1.5 s to about 20 s (quadratic taper). Moving it varispeeds the tape: pitch bends,
  at most about an octave, while the length glides. A full sweep takes about 30 s.
- FEEDBACK: regeneration. About −6 dB a pass at half; at the top a loop holds for minutes and slowly fades.
- Each pass adds saturation, a ~30 Hz low cut, treble loss, hiss, and wow (0.55 / 0.43 Hz) and flutter (6–7 Hz).
- Left output: the loop. Right: a second read 11 ms later with its own flutter.
- Silent for about 40 ms when first switched on, while the tape memory is cleared.

## How it works

### Firmware facts (1.05)
- NXP i.MX RT1050/1060-class Cortex-M7 with double-precision FPU, 600 MHz; code runs from external flash.
- Image loads at 0x6000C000 and is 100,508 bytes, unencrypted. Its CRC-32 is 4107546192.
- Audio: 48 kHz, processed in the main loop in 16-frame blocks of 0x40 bytes. The FX function is
  `fx(int16 *in, uint32 *out, uint32 nbytes)`: it reads the second slot of the interleaved stereo input,
  writes one 32-bit word (two int16) per frame, and returns a clip flag.
- FX algorithm table at 0x6001EF1C, indexed by `switch + 1 + 2 * FXBD`: 1 tape delay, 2 tape reverb,
  3 BBD delay, 4 BBD reverb.
- TIME and FEEDBACK controller values are int16, offset by 0x8000, at 0x20000070 and 0x200000D4.
- Current patch record: 0x2000103C, 0x90 bytes, stored in an I2C EEPROM. Layout: magic (4), sequencer (0x46),
  settings 0x4A–0x4D, matrix (0x40), spare bytes 0x8E and 0x8F.
- Heap: SDRAM 0x80000000–0x80800000 via `_sbrk` at 0x60018CF0.

### SysEx format
- Header: `F0 7D 03 01 7F 01`, then load offset and image length, then a checksum, then `F7`.
- Data messages are 128 bytes: `F0 7D 03 01 7E 00`, address (4), `31 00 00 00`, 98 data bytes packed as an
  MSB-first 7-bit bitstream (112 bytes), checksum, `F7`.
- Footer: `F0 7D 03 01 7F 02 00…00 F7`.
- Each field is a separately packed bitstream. Checksums are the two's complement (7-bit) of the byte sum:
  for data messages, of everything after `7E`; for the header, of the offset and length fields.

### What the patch changes
New code (3.8 KB) and data are appended at 0x600248A0. In the stock image it changes only:

| Address | Change |
|---|---|
| 0x6001EF20 / EF28 | FX table entries 1 and 3 (delays) → tape-loop dispatchers |
| 0x6001EF24 / EF2C | FX table entries 2 and 4 (reverbs) → spring dispatchers |
| 0x6001674C, 0x60016848 | Config-menu table pointer → relocated table with the new pages |
| 0x600165A8 | Menu draw loop end (`add.w r8, r5, #size`) |
| 0x600167F2, 0x600167F6 | Last menu page index |
| 0x6000C500 | Startup .bss end extended by 16 bytes for the patch globals at 0x200176F8 |

Each dispatcher checks the patch byte (0x8F spring, 0x8E tape loop) on every block. When the byte is 0 it calls
the stock function. The effect's memory is claimed once from the firmware's heap: about 18 KB for the spring
and 1.9 MB of 16-bit tape for the loop (falling back to 10 or 5 s if memory is short). If no memory can be had,
the stock effect plays instead. CPU: about 1,050 instructions per sample for the spring, which replaces the
stock reverb's own cost. The tape loop needs far less.

## Rebuilding

Requirements: `arm-none-eabi-gcc` and binutils, Python 3, and Node (for the patcher core).

```sh
# 1. compile the patch blob
cd source/firmware_patch
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O2 -ffreestanding \
  -nostdlib -fno-builtin -fno-common -ffunction-sections -Wall -Wextra -T link.ld patch.c \
  -o patch.elf -Wl,--gc-sections
arm-none-eabi-objcopy -O binary patch.elf patch.bin

# 2. decode the stock image from your syntrx2_105.syx
node -e "const SX=require('../patcher_core/core.js'),fs=require('fs');
fs.writeFileSync('fw_trim.bin',SX.decode(new Uint8Array(fs.readFileSync('syntrx2_105.syx'))))"

# 3. build (both modes)
python3 build.py syntrx2_105.syx fw_trim.bin patch.bin out.syx out.bin patch.elf
```

`build.py` always builds both modes; `core.js` builds any combination. If you change the code, update
`BLOB_B64`, `BLOB_CRC`, the symbol addresses and `OUT_CRC` in `core.js`, then rerun the emulator tests before
trusting the new output.

### Tests
- `tests/emu*.py` use Unicorn (`pip install unicorn numpy`). They run the patched firmware's FX dispatchers,
  the spring and tape-loop audio, and the config-menu encoder and display code.
  - `emu3.py` covers the both-modes build.
  - `emu_combo.py spring|revox` covers the single-mode builds.
- `tests/page_test.py` (Playwright) drives the patcher page and checks its downloads byte for byte.
- The scripts use the absolute paths of the workspace they were written in; adjust them before running.

## Licence and credit
The added code and the tools here are yours to use. The stock firmware remains Erica Synths' work. The source
and the patcher hold none of it, which is why the patcher needs your own copy of the update file. The
ready-built files in `firmware/` do contain it, so keep those for your own unit and share the patcher instead.
