# T5 в QEMU Espressif: проверка осуществимости

Проверка 12 декабря 2026 года на macOS arm64. **Прошивку T5 можно довести до основного цикла и штатных команд
через UART0 в QEMU ESP32-S3.** OPI PSRAM работает. Без экспериментальных заглушек аппаратная инициализация
останавливается внутри `paper::begin()` / FastEPD. Это эмуляция процессора и части SoC, а не аппаратная проверка T5.
Экран, касания, LoRa, Wi-Fi и BLE в этой проверке не работают.

## Версии и установка

- QEMU emulator version `9.2.2 (esp_develop_9.2.2_20260417)`, официальный архив Espressif для macOS arm64.
- SHA-256 архива: `bb8c15810565d3df1665dc34962430885e11bc95575b228fb44698146be1e9d6`;
  совпал с [таблицей инструментов ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/tools/idf-tools.html).
- PlatformIO `espressif32@6.11.0`, Arduino-ESP32 2.0.17, esptool.py 4.5.1 из пакета PlatformIO.
- Базовый коммит проекта: `760a0c3b2da1f3b57a469d9bf2a2731652430165`, прошивка 0.33.0.
  Измеренный экспериментальный образ собран с описанными здесь изменениями и ревизией `760a0c3…-dirty`;
  SemVer не меняли, это отдельная экспериментальная цель, не выпуск для платы.

Из корня репозитория (системные пакеты не менялись):

```sh
mkdir -p upstream/qemu logs artifacts
curl -L --fail -o upstream/qemu/qemu.tar.xz \
  https://github.com/espressif/qemu/releases/download/esp-develop-9.2.2-20260417/qemu-xtensa-softmmu-esp_develop_9.2.2_20260417-aarch64-apple-darwin.tar.xz
shasum -a 256 upstream/qemu/qemu.tar.xz
tar -xf upstream/qemu/qemu.tar.xz -C upstream/qemu
upstream/qemu/qemu/bin/qemu-system-xtensa --version
```

Архив и установленный QEMU остаются в игнорируемом `upstream/`. `idf_tools.py` и сборка самого QEMU не понадобились.
[Описание ESP32-S3 в QEMU Espressif](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/esp32s3/README.md)
документирует `-m` и `ssi_psram.is_octal`; при замене версии проверять эти свойства заново.

## Сборка, образ flash и запуск

Штатная цель: `.venv/bin/pio run -e t5`. Для консоли и заглушек: `.venv/bin/pio run -e t5_qemu`.
В `t5_qemu` остаются DIO flash и `dio_opi` из JSON платы; USB CDC заменён UART0, добавлены `MM_BOOT_TRACE`,
`MM_EMULATOR` и `MM_QEMU`. Обычная цель `t5` эти флаги не получает.

Точная сборка объединённого образа для экспериментальной цели:

```sh
.venv/bin/python "$HOME/.platformio/packages/tool-esptoolpy/esptool.py" \
  --chip esp32s3 merge_bin -o artifacts/t5-qemu.bin \
  --flash_mode dio --flash_freq 80m --flash_size 16MB --fill-flash-size 16MB \
  0x0 .pio/build/t5_qemu/bootloader.bin \
  0x8000 .pio/build/t5_qemu/partitions.bin \
  0xe000 "$HOME/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  0x10000 .pio/build/t5_qemu/firmware.bin
chmod 600 artifacts/t5-qemu.bin
upstream/qemu/qemu/bin/qemu-system-xtensa \
  -nographic -machine esp32s3 -m 8M \
  -global driver=ssi_psram,property=is_octal,value=true \
  -drive file=artifacts/t5-qemu.bin,if=mtd,format=raw
```

Смещения совпадают с `tools/package.py`: загрузчик ESP32-S3 в `0x0`, таблица `0x8000`, OTA-данные `0xe000`,
приложение `0x10000`. Размер получился ровно 16 777 216 байт. Для штатного образа заменить `t5_qemu` на `t5`.
Не использовать дамп настоящего устройства: образ выше начинается с пустых NVS/LittleFS и не содержит данных владельца.
После первого запуска виртуальная flash содержит созданный ключ узла; хранить её локально с правами 0600.

Ввести `status` и Enter после `READY`. При таком запуске QEMU совмещает монитор и UART на stdio;
`Ctrl-A X` завершает процесс. В автоматической проверке использовалась та же команда с `-monitor none`, stdin через pipe,
stdout/stderr в локальный журнал; процесс завершался `SIGTERM` с обязательным `wait()`. Watchdog не отключали.
USB CDC в этом эксперименте не проверен: доказан именно UART0, а не USB-подключение к приложению.

## Наблюдения

1. Штатный `t5` успешно собран. Образ проходит ROM и загрузчик (`mode:DIO`, `entry 0x403c98b8`).
   Его прикладная консоль направлена в USB CDC, поэтому отсутствие строк после загрузчика в UART само по себе
   не доказывает остановку приложения.
2. Промежуточный вариант с UART0 и метками запуска, **без аппаратных заглушек**, дошёл до `setup()`:

   ```text
   MeshMesh 0.33.0 / LilyGO T5 E-Paper S3 Pro / reset=1
   BOOT config
   BOOT clock
   BOOT hardware
   T5: PCA9535 did not answer; the radio stays unpowered
   T5: canvas ready, psram=8386199, entering paper init
   ```

   Строка после `paper::begin();flush();` не появилась за 12 секунд; первый аналогичный прогон наблюдался 20 секунд.
   Значит, OPI PSRAM и выделение canvas уже пройдены, препятствие находится внутри `paper::begin()`.
   Точный внутренний вызов FastEPD не установлен. Снимок GDB показал оба CPU в idle hook — это совместимо с задачей,
   ожидающей завершения операции/семафора, но не является стеком заблокированной задачи.
   В исходниках QEMU этой версии нет реализаций I2C-контроллеров T5, general-purpose SPI2/3 и LCD_CAM;
   FastEPD вызывает `esp_lcd_new_i80_bus()` и `esp_lcd_new_panel_io_i80()`. Приписывать зависание только отсутствию
   TPS65185 или только LCD_CAM по имеющимся данным нельзя.
3. В `MM_QEMU` аппаратный слой создаёт настоящий canvas и монтирует LittleFS, пропуская I2C, SPI, SD, GPS,
   подсветку, FastEPD и GT911. Опрос аппаратных клавиш/батареи тоже пропущен. `paper::ready()` и touch остаются false.
   Трансивер возвращает `RADIOLIB_ERR_CHIP_NOT_FOUND`, не создавая видимости исправного радио.
   Существующий `MM_EMULATOR` позволяет при этом создать MeshCore backend; пропущены запуск портала,
   автоматический BLE и обслуживание Internet. Это загрузочный режим; команды, вручную включающие радио/радар/Wi-Fi/BLE,
   не проверены и могут обращаться к отсутствующим устройствам.

   ```text
   LittleFS: blank partition, creating storage
   QEMU T5: psram=8386199 fs=1; panel/touch/I2C/SPI/GPS skipped
   BOOT chess
   BOOT radio
   BOOT pet
   BOOT dice
   BOOT maps
   BOOT navigation
   BOOT portal
   BOOT ui
   BOOT selftest
   SELFTEST crypto/UTF-8/tamper PASS
   READY: USB commands are available; type help
   ```

   `BOOT portal` — метка этапа; сам `portalBegin()` в этом режиме пропущен.
   `READY: USB…` — существующий общий текст, фактический транспорт здесь UART0.
   Ошибка LittleFS перед созданием хранилища ожидаема на пустой виртуальной flash;
   `No core dump partition found` — отсутствие раздела дампов, не свидетельство аварии.
4. Первый `status`: `storage=true`, `radio=false`, `radio_error=-2`, `touch=false`, `wifi=false`, `ble=false`,
   `paper_frames=0`, свободная внутренняя куча 188 116 байт, свободная PSRAM 7 669 063 байта.
   SHA-256 приложения из `status`: `8AD32ADE31F66462D3964C24E5ACB784E9E11ECB31807FEE8F6B6A7DFE244C1F`.
   Идентификатор узла и ключи в отчёт не включены.
5. Повторный запуск того же flash сохранил LittleFS и увеличил счётчик загрузок до 2.
   Три `status` на `uptime=4/29/59` дали один `boot=2`, `reset_reason=1`, `storage=true`,
   неизменные `heap=188316` и `psram=7669063`; повторных `READY` и перезапусков не было.
   Обычная цель `t5` после добавления условного кода также успешно пересобрана.
   Все запущенные в этой проверке процессы QEMU завершены.

`-m 8M` вместе с octal-свойством достаточно: переход на quad PSRAM или сборка без PSRAM не понадобились.
`ESP.getPsramSize()` сообщает доступный объём кучи, чуть меньше физического размера 8 МиБ.
Без PSRAM текущие RGB565 canvas (153 600 байт), композиция 960×540 и три плоскости панели по 518 400 байт
не помещаются в обычную внутреннюю RAM; это потребовало бы отдельного урезанного графического режима.
Времена, энергосбережение и производительность QEMU нельзя переносить на плату: например, `slow_ms` уже в коротком
прогоне был несоразмерен `uptime`. Токи и физические тайминги здесь не измеряются.

## Что моделировать дальше

| Устройство | Для исполнения штатного драйвера | Более дешёвый путь для проверки приложения |
| --- | --- | --- |
| PCA9535 `0x20` | I2C-контроллер SoC, регистры input/output/polarity/config, IRQ и связь с питанием | Заглушка уровней питания и кнопок |
| TPS65185 `0x68` | I2C-регистры питания/VCOM/статуса power-good и переходы состояний | Сразу успешное включение виртуальной панели |
| GT911 `0x5D`, резерв `0x14` | I2C 16-битные адреса регистров, reset/INT, конфигурация, координаты, снятие ready | События касания в panel coordinates через mailbox/UART |
| BQ27220 `0x55` | I2C-команды напряжения, тока и заряда | Фиксированные показания/сценарии батареи |
| BQ25896 `0x6B` | I2C-статус USB/зарядки; затем запись регистров по мере надобности | Пара виртуальных состояний питания |
| PCF8563 `0x51` | I2C RTC, BCD-регистры времени, lost-power/start | Время через штатную команду приложения |
| SX1262 по SPI | SPI2/3 SoC + CS/RESET/BUSY/DIO1, команды, FIFO, IRQ, статусы и тайминги | Отдельный транспорт MeshCore в обход RadioLib |
| ED047TC1 / FastEPD | LCD_CAM i80 + GDMA, прерывания завершения, сигналы панели и питание | Готовый framebuffer после композиции, без физических проходов e-paper |

GPS можно подавать как синтетический NMEA на UART1. SD по SPI требует своего контроллера и модели карты;
наличие SDMMC в QEMU не заменяет используемый платой SPI SD. Встроенный виртуальный RGB-дисплей QEMU не является
LCD_CAM и сам по себе FastEPD не обслужит. Wi-Fi/BLE не проверяются обычным Ethernet `open_eth`.

## Оценка следующих этапов

Оценки — инженерная оценка для одного разработчика, знакомого с ESP-IDF/QEMU; они не подтверждены реализацией.

- **Паравиртуальный экран и касания:** 1–2 рабочих дня на первый framebuffer и клики, 3–5 дней на пригодный
  интерактивный режим с жестами, клавиатурой, `shown/sequence`, документацией и проверкой. Можно сохранить `Ui.cpp`
  и `T5Screen.cpp`, заменить только доставку кадра `paper::show()` и источник `t5touch::read()`.
  В QEMU уже есть MMIO RGB framebuffer (16/32 bpp), но эта версия ограничена 800×600, а панель T5 — 960×540:
  либо расширить модель, либо показывать уменьшенную копию. Ввод указателя придётся добавить отдельно либо
  передавать через локальный mailbox/UART. Это не проверит FastEPD, VCOM, остаточное изображение и физические касания.
- **SX1262 по UDP:** примерно 2–3 недели до ограниченной модели, достаточной для advert/DM/ACK между двумя узлами,
  и 4–6 недель до полезной многонодовой среды. Здесь нужен также general-purpose SPI-контроллер ESP32-S3:
  в исследованной машине реализован SPI flash/PSRAM, а не используемый RadioLib SPI2/3.
  Минимум: поддерживаемое подмножество команд SX1262, BUSY, DIO1/IRQ, RX/TX FIFO, PacketStatus,
  частота/BW/SF/CR, timeout/CAD и расписание доставки UDP. Затем — потери, дубликаты, эфирное время,
  коллизии и воспроизводимый seed. Один UDP broadcast без этих состояний не проверяет драйвер SX1262.
  Если достаточно проверить MeshCore/чат/ACK в виртуальной сети, отдельный паравиртуальный пакетный транспорт
  займёт ориентировочно 3–5 дней, но он обойдёт RadioLib и не станет моделью SX1262.

В пределах однодневного spike подтверждена загрузочная осуществимость; полноценный эмулятор платы выходит за его рамки.
Локальные журналы: `logs/t5-qemu-stock.log`, `t5-qemu-uart.log`, `t5-qemu-trace.log`, `t5-qemu-backtrace.log`,
`t5-qemu-stub.log`, `t5-qemu-smoke.log`; журналы сборки — `t5-qemu-build.log`,
`t5-qemu-experimental-build.log`, `t5-qemu-stock-recheck-build.log`. Они и бинарные образы в Git не входят.
