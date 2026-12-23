"""M9 copy of the pinned Arduino-ESP32 2.0.17 SD driver: checked writes, fast reads, sector cache.

PlatformIO runs it for the M9 targets. For host tests: python3 tools/pio_m9_sd.py sd_diskio.cpp OUTPUT
"""
from pathlib import Path

try:
    Import("env")
except NameError:
    env = None


def patched(text, reads):
    # sdWriteBytes returns the low FIVE bits, including the final one bit.
    # Retry a CRC reject. Never report timeout, write error or noise as success.
    old = """if (token == 0x0A) {
                continue;
            } else if (token == 0x0C)"""
    if text.count(old) != 1 or "transfer(0xFF) & 0x1F" not in text:
        raise RuntimeError("Recheck sdWriteSector response handling after SD library update")
    fixed = text.replace(old, old.replace("0x0A", "0x0B").replace("== 0x0C", "!= 0x05"))
    def patch(before, after):
        nonlocal fixed
        if fixed.count(before) != 1:
            raise RuntimeError("Recheck M9 SD driver patch: " + before)
        fixed = fixed.replace(before, after)

    # The next transaction must use the slower clock even when an SDK retry
    # masks the first bad transfer. Never raise a 1 MHz fallback card's clock.
    # m9FastHz is a separate read clock (src/M9SdRead.inc): any fault of the library path ends it too.
    patch("bool sdSelectCard(", """static uint32_t m9FastHz = 0, m9Errors = 0;
static void m9Slow(ardu_sdcard_t* card) {
    if (card->frequency > 4000000) card->frequency = 4000000;
    m9FastHz = 0;
    ++m9Errors;
}
bool sdSelectCard(""")
    for marker in ('log_e("Select Failed");', 'log_w("no token received");', 'log_w("crc error");'):
        patch(marker, "m9Slow(card); " + marker)
    # 0000xxxx is the card's report of a bad sector, not a transfer fault: the clock stays.
    patch("if (token != 0xFE) {", "if (token != 0xFE) { if (!token || (token & 0xF0)) m9Slow(card);")
    patch("return (!card->supports_crc || crc == CRC16(buffer, length));",
          "if (card->supports_crc && crc != CRC16(buffer, length)) { m9Slow(card); return false; } return true;")
    patch("card->status &= ~STA_NOINIT;", "if (!card->supports_crc) m9Slow(card); card->status &= ~STA_NOINIT;")
    patch("return (card->spi->transfer(0xFF) & 0x1F);",
          "char response = card->spi->transfer(0xFF) & 0x1F; if (response != 5) m9Slow(card); return response;")
    patch("if (!sdWait(pdrv, 500)) {\n        return false;",
          "if (!sdWait(pdrv, 500)) {\n        m9Slow(card); return false;")
    # End the multi-block transaction before replaying at the lower clock.
    # No dependence on the driver's unverified SEND_NUM_WR_BLOCKS count.
    a = fixed.index("if (token == 0x0A)", fixed.index("bool sdWriteSectors("))
    b = fixed.index("\n            }\n        } else", a)
    fixed = fixed[:a] + "break;" + fixed[b:]
    patch("""    AcquireSPI lock(card);

    if (count > 1) {
        res = sdWriteSectors(pdrv, (const char*)buffer, sector, count) ? RES_OK : RES_ERROR;
    } else {
        res = sdWriteSector(pdrv, (const char*)buffer, sector) ? RES_OK : RES_ERROR;
    }
    return res;""", """    // m9Write repeats at a lower clock. A card that fails even so may dislike High Speed.
    for (int pass = 0;; pass++) {
        if (m9Write(pdrv, buffer, sector, count)) return RES_OK;
        if (pass || !m9Rollback(pdrv)) return RES_ERROR;
    }
    return res;""")
    # Reads: High Speed clock with fallback, and the metadata cache. Raw reads always ask the card.
    patch("/*\n * FATFS API\n * */", reads + "\n/*\n * FATFS API\n * */")
    patch("""    DRESULT res = RES_OK;

    AcquireSPI lock(card);

    if (count > 1) {
        res = sdReadSectors(pdrv, (char*)buffer, sector, count) ? RES_OK : RES_ERROR;
    } else {
        res = sdReadSector(pdrv, (char*)buffer, sector) ? RES_OK : RES_ERROR;
    }
    return res;""", """    M9Guard guard;
    return (count > 1 ? m9Fetch(pdrv, buffer, sector, count) : m9Cached(pdrv, buffer, sector)) ? RES_OK : RES_ERROR;""")
    patch("return ff_sd_read(pdrv, buffer, sector, 1) == ESP_OK;", """M9Guard guard;
    return !(s_cards[pdrv]->status & STA_NOINIT) && m9Fetch(pdrv, buffer, sector, 1);""")
    patch("""    if (card->status & STA_PROTECT) {
        return RES_WRPRT;
    }
""", """    if (card->status & STA_PROTECT) {
        return RES_WRPRT;
    }
    M9Guard guard;
    m9Forget(sector, count);
""")
    patch("    AcquireSPI card_locked(card, 400000);", "    m9Reset();\n    AcquireSPI card_locked(card, 400000);")
    # m9Restart() keeps the status "ready" for the other tasks while it holds the bus.
    patch("    if (!(card->status & STA_NOINIT)) {\n        return card->status;", "    if (!(card->status & STA_NOINIT) && !m9Restarting) {\n        return card->status;")
    # The library released the bus through the card structure after free(card).
    patch("""    AcquireSPI lock(card);
    sdTransaction(pdrv, GO_IDLE_STATE, 0, NULL);
""", """    {
        AcquireSPI lock(card);
        sdTransaction(pdrv, GO_IDLE_STATE, 0, NULL);
    }
""")
    return fixed


def checked_sd(env, node):
    root = Path(env.subst("$PROJECT_DIR"))
    source = Path(node.srcnode().get_abspath())
    fixed = patched(source.read_text(), (root / "src/M9SdRead.inc").read_text())
    # Keep the installed framework untouched, including when several boards build together.
    output = Path(env.subst("$BUILD_DIR")) / "m9_sd_checked.cpp"
    if not output.exists() or output.read_text() != fixed:
        output.write_text(fixed)
    return env.Object(str(output), CPPPATH=[str(source.parent), str(root / "include")] + list(env["CPPPATH"]))


if env is None:
    import sys
    reads = (Path(__file__).resolve().parent.parent / "src/M9SdRead.inc").read_text()
    Path(sys.argv[2]).write_text(patched(Path(sys.argv[1]).read_text(), reads))
elif env.subst("$PIOENV") in ("m9", "m9_panel_lab"):
    env.AddBuildMiddleware(checked_sd, "*sd_diskio.cpp")
