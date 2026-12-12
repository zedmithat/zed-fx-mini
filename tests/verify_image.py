"""Check the linked STM32F746 image with GNU Arm binutils on PATH."""
from pathlib import Path
import re
import struct
import subprocess
import sys

elf = Path(sys.argv[1])
binary = elf.with_suffix(".bin").read_bytes()
sections = subprocess.check_output(["arm-none-eabi-objdump", "-h", elf], text=True)
symbols = subprocess.check_output(["arm-none-eabi-nm", "-n", elf], text=True)
addresses = {name: int(addr, 16) for addr, name in
             re.findall(r"^([0-9a-fA-F]+)\s+\w\s+(\S+)$", symbols, re.M)}

external_size = 1024
split_audio = "rx_buf" in addresses
audio_base = 0xC0200000 if split_audio else 0xC0100000
probe_region = audio_base if split_audio else 0xC0080000
if "fx_pool" in addresses:
    assert addresses["__framebuffer_back"] == 0xC0080000
    pool_bytes = (192001*8+31)&~31 if split_audio else 192001*8
    probe_region += pool_bytes if split_audio else 480 * 272 * 4
    assert addresses["fx_pool"] == audio_base
    pool = re.search(r"^\s*\d+\s+\.sdram\s+(\w+)\s+(\w+).*\n([^\n]+)",sections,re.M)
    assert pool and int(pool[1],16)==pool_bytes and int(pool[2],16)==addresses["fx_pool"]
    assert "LOAD" not in pool[3] and "CONTENTS" not in pool[3]
    if split_audio:
        assert addresses["__sdram_bss_end"] <= 0xC0800000
    else:
        assert addresses["__sdram_bss_end"] <= addresses["fx_pool"]
elif "delay_line" in addresses:
    external_size += (192001 * 2 * 4 + 31) & ~31
    assert 0xC0080000 <= addresses["delay_line"]
    assert addresses["delay_line"] + 192001 * 8 <= addresses["__sdram_bss_end"]
if "live_ring" in addresses:
    rings = sorted(addresses[name] for name in ("live_ring", "frozen_ring") if name in addresses)
    assert rings[0] >= 0xC0080000
    assert all(right-left >= 96000*4 for left,right in zip(rings,rings[1:]))
    assert rings[-1]+96000*4 <= addresses["__sdram_bss_end"]
    external_size+=96000*4*len(rings)
if "reverb_memory" in addresses:
    tank_size = 10600 * 4
    assert probe_region <= addresses["sdram_probe"] < addresses["__sdram_bss_end"]
    assert addresses["reverb_memory"] >= 0xC0100000
    assert addresses["reverb_memory"] + tank_size <= addresses["__sdram_bss_end"]
    external_size += (tank_size + 31) & ~31
if "dub_ring" in addresses:
    for name,size in (("dub_ring",65536*8),("dark_tank",4*8192*4),("dark_diffuser",4*512*4)):
        assert 0xC0100000 <= addresses[name] <= addresses["__sdram_bss_end"]-size
        external_size+=size
    if "dub_anchor" in addresses:
        assert 0xC0100000 <= addresses["dub_anchor"] <= addresses["__sdram_bss_end"]-48000*8
        external_size+=48000*8
for name, size, start in [(".audio_dma", 1024, 0x20010000),
                          (".framebuffer", 480 * 272 * 4, 0xC0000000),
                          (".sdram_bss", external_size, probe_region)]:
    match = re.search(r"^\s*\d+\s+" + re.escape(name) +
                      r"\s+(\w+)\s+(\w+).*\n([^\n]+)", sections, re.M)
    assert match and int(match[1], 16) == size and int(match[2], 16) == start, name
    assert "LOAD" not in match[3] and "CONTENTS" not in match[3], name

rings = ("rx_buf", "tx_buf") if split_audio else ("input", "output")
assert sorted(addresses[name] for name in rings) == [0x20010000, 0x20010200]
assert addresses["_ebss"] + 8192 <= addresses["_estack"] == 0x20010000
assert struct.unpack_from("<I", binary)[0] == addresses["_estack"]
for slot, name in [(1, "Reset_Handler"), (15, "SysTick_Handler"),
                   (16 + 60, "DMA2_Stream4_IRQHandler"), (16 + 70, "DMA2_Stream7_IRQHandler"),
                   (16 + 91, "SAI2_IRQHandler")]:
    assert struct.unpack_from("<I", binary, 4 * slot)[0] == addresses[name] | 1, name
    assert addresses[name] != addresses["Default_Handler"], name

origin = addresses["g_pfnVectors"]
assert origin in (0x08000000, 0x20010400)
assert len(binary) == addresses["_sidata"] + addresses["_edata"] - addresses["_sdata"] - origin
if origin == 0x20010400:
    assert origin + len(binary) <= 0x2004C000
    assert origin <= addresses["Reset_Handler"] < origin + len(binary)
assert not ({"malloc", "calloc", "realloc", "free", "_sbrk", "_malloc_r"} & addresses.keys())
print("PASS: DMA rings, SDRAM sections, stack, vectors, flash image extent and heap symbols")
