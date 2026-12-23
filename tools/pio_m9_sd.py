"""Check the SPI data-response token in the pinned Arduino-ESP32 2.0.17 SD driver."""
from pathlib import Path

Import("env")


def checked_sd(env, node):
    # sdWriteBytes returns the low FIVE bits, including the final one bit.
    # Retry a CRC reject. Never report timeout, write error or noise as success.
    source = Path(node.srcnode().get_abspath())
    text = source.read_text()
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
    patch("bool sdSelectCard(", """static void m9Slow(ardu_sdcard_t* card) {
        if (card->frequency > 4000000) card->frequency = 4000000;
    }
    unsigned m9CardHz() {
        for (auto* card : s_cards) if (card) return card->frequency;
        return 0;
    }
    bool sdSelectCard(""")
    for marker in ('log_e("Select Failed");', 'log_w("no token received");', 'log_w("crc error");'):
        patch(marker, "m9Slow(card); " + marker)
    patch("if (token != 0xFE) {", "if (token != 0xFE) { m9Slow(card);")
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
    return res;""", """    if (count > 1) {
        AcquireSPI lock(card);
        if (sdWriteSectors(pdrv, (const char*)buffer, sector, count)) return RES_OK;
        m9Slow(card);
    }
    AcquireSPI lock(card);
    for (UINT i=0; i<count; ++i) {
        if (!sdWriteSector(pdrv, (const char*)buffer + 512*i, sector+i)) {
            m9Slow(card);
            return RES_ERROR;
        }
    }
    return res;""")
    # Keep the installed framework untouched, including when several boards build together.
    output = Path(env.subst("$BUILD_DIR")) / "m9_sd_checked.cpp"
    if not output.exists() or output.read_text() != fixed:
        output.write_text(fixed)
    return env.Object(str(output), CPPPATH=[str(source.parent)] + list(env["CPPPATH"]))


if env.subst("$PIOENV") in ("m9", "m9_panel_lab"):
    env.AddBuildMiddleware(checked_sd, "*sd_diskio.cpp")
