"""Check the linked STM32F746 image with GNU Arm binutils on PATH."""
from pathlib import Path
import re
import struct
import subprocess
import sys

if not __debug__:
    raise SystemExit("Verification requires Python assertions. Do not use -O.")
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
    if "fx_pool_b" in addresses:
        assert addresses["fx_pool_b"] == audio_base + pool_bytes
        pool_bytes *= 2
        assert 0x20000000 <= addresses["short_pool"] < addresses["_ebss"]
        short = re.search(r"\.bss\.short_pool\s+0x\w+\s+(0x\w+)", elf.with_suffix(".map").read_text(errors="replace"))
        assert short and int(short[1],16)==2*16384
        assert addresses["short_pool"] + int(short[1],16) <= addresses["_ebss"]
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

if "cdj_link" in addresses:
    eth = re.search(r"^\s*\d+\s+\.eth_dma\s+(\w+)\s+(\w+).*\n([^\n]+)", sections, re.M)
    assert eth and 8 * 1536 <= int(eth[1], 16) <= 16384
    assert int(eth[2], 16) == 0x2004C000
    if addresses["g_pfnVectors"] != 0x20010400:
        assert "club_panel_link_poll" in addresses and "tempo_link_audio" in addresses
    assert "LOAD" not in eth[3] and "CONTENTS" not in eth[3]
    print("PASS: SRAM2 Ethernet DMA at 0x2004C000, %d bytes, NOLOAD" % int(eth[1], 16))

rings = ("rx_buf", "tx_buf") if split_audio else ("input", "output")
if split_audio:
    assert [addresses[name] for name in rings] == [0x20010000, 0x20010200]
    link_map = elf.with_suffix(".map").read_text(encoding="utf-8", errors="replace")
    for suffix, symbol in [("rx", "rx_buf"), ("tx", "tx_buf")]:
        entry = re.search(r"^\s*\.audio_dma\." + suffix + r"\s+(0x\w+)\s+(0x\w+)", link_map, re.M)
        assert entry and int(entry[1],16)==addresses[symbol] and int(entry[2],16)==512
        assert addresses[symbol] % 32 == 0
    for name in ("fx_pool","fx_pool_b"):
        if name in addresses:
            assert addresses[name]%32 == 0
            assert re.search(r"^\s*0x0*" + format(addresses[name],"x") + r"\s+" + name + r"\s*$",link_map,re.M)
    if "fx_pool_b" in addresses:
        back = re.search(r"^\s*\d+\s+\.framebuffer_back\s+(\w+)\s+(\w+).*\n([^\n]+)",sections,re.M)
        assert back and int(back[1],16)==480*272*4 and int(back[2],16)==0xC0080000
        assert "LOAD" not in back[3] and "CONTENTS" not in back[3]
    if "pair_peaks" in addresses:
        assert addresses["latency_capture"] == 0x20040000
        assert addresses["_sidata"] + addresses["_edata"] - addresses["_sdata"] <= 0x20040000
        capture = re.search(r"^\s*\d+\s+\.profile_capture\s+(\w+)\s+(\w+).*\n([^\n]+)",sections,re.M)
        assert capture and int(capture[1],16)==49152 and int(capture[2],16)==0x20040000
        assert "LOAD" not in capture[3] and "CONTENTS" not in capture[3]
else:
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
else:
    assert origin + len(binary) <= 0x08100000
assert origin <= addresses["Reset_Handler"] < origin + len(binary)
assert not ({"malloc", "calloc", "realloc", "free", "_sbrk", "_malloc_r"} & addresses.keys())
print("PASS: DMA rings, SDRAM sections, stack, vectors, flash image extent and heap symbols")
