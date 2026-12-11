# LilyGO T5 E-Paper S3 Pro H752-01: аппаратное досье

Проверено по первичным исходникам 11 декабря 2026 года. Цель — Pro H752-01 с LoRa 868 МГц и GPS. Это проверка документации и кода, без платы: сборка, установка и аппаратная работа здесь не подтверждены. Частота 868 МГц конкретного экземпляра задана заказом; маркировка установленного радиомодуля ещё не подтверждена.

Ссылки на код закреплены на Git SHA. Все GPIO ниже — номера ESP32-S3, а номера PCA9535 — отдельное пространство выводов. I²C-адреса указаны в 7-битном виде. MeshInk не читался, его код не использовался и не копировался; Meshtastic использован только как независимая сверка аппаратных фактов.

## Источники и границы проверки

| Источник | Зафиксированный снимок / назначение |
| --- | --- |
| LilyGO | [README.md:25-49](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L25-L49); SHA `87436b5c9d0d4fc09f44ef43a4fb5d41a757494a` |
| Схема H752-01 | [T5 E-paper S3 Pro V1.0 24-12-24.pdf](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/hardware/T5%20E-paper%20S3%20Pro%20V1.0%2024-12-24.pdf), страницы 1–4; текстовая карта производителя [docs/pinmap.md:1-166](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L1-L166) |
| MeshCore | В дереве `variants` SHA `0ec908371c9e3e6c9244edff323990cfcf794a88` вариант T5 S3 Pro не найден: [дерево](https://github.com/meshcore-dev/MeshCore/tree/0ec908371c9e3e6c9244edff323990cfcf794a88/variants). Это результат поиска в этом снимке, не заявление об отсутствии сторонних портов. |
| Meshtastic | [variants/esp32s3/t5s3_epaper/platformio.ini:1-90](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/platformio.ini#L1-L90); V1=H752, V2=H752-01. |
| FastEPD / epdiy | SHA `d0abaf078d79cfc560d1a6e550fcc17dc939a5cf` / `42c16127dc5d4bca15e830624f22666ad914575f`; сравнение ниже. |

## Процессор, память, USB и загрузка

| Параметр | Значение / ограничение | Источник |
| --- | --- | --- |
| MCU | ESP32-S3-WROOM-1; 240 МГц в board JSON | [README.md:35-38](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L35-L38); [boards/T5-ePaper-S3.json:1-29](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/boards/T5-ePaper-S3.json#L1-L29) |
| Flash | 16 МБ, QIO, 80 МГц. Не переносить DIO-настройки других плат автоматически. | [boards/T5-ePaper-S3.json:1-29](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/boards/T5-ePaper-S3.json#L1-L29) |
| PSRAM | 8 МБ OPI; `memory_type=qio_opi`: QIO относится к flash, OPI к PSRAM. | [README.md:38-38](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L38-L38); [boards/T5-ePaper-S3.json:1-8](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/boards/T5-ePaper-S3.json#L1-L8) |
| Частота PSRAM | LilyGO задаёт `PSRAM_SPEED=120MHz`; Meshtastic сообщает нестабильность 80 МГц и использует 40 МГц. Надёжная частота нашего экземпляра не подтверждена. | [platformio.ini:61-66](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/platformio.ini#L61-L66); [variants/esp32s3/t5s3_epaper/platformio.ini:42-50](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/platformio.ini#L42-L50) |
| USB | Нативный USB: D− GPIO19, D+ GPIO20; `ARDUINO_USB_MODE=1`, CDC on boot. VID:PID в JSON 303a:1001; фактическое перечисление ещё не подтверждено. | [docs/pinmap.md:15-16](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L15-L16); [boards/T5-ePaper-S3.json:9-25](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/boards/T5-ePaper-S3.json#L9-L25); [platformio.ini:61-66](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/platformio.ini#L61-L66) |
| BOOT / RESET | BOOT GPIO0, активный низкий: удержание при сбросе вводит download mode; RESET — EN, не GPIO. | [docs/pinmap.md:17-20](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L17-L20) |
| Остальные strap-выводы | GPIO3 используется touch INT, GPIO45 — STV, GPIO46 — NSS. Их безопасные уровни при reset и влияние внешних устройств на strap требуют проверки; точные strap-режимы этим набором источников не подтверждены. | [docs/pinmap.md:13-40](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L13-L40); [docs/pinmap.md:13-40](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L13-L40); [docs/pinmap.md:13-40](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L13-L40) |

## Радио, SD, I²C, GPS и органы управления

| Сигнал | Подключение | Источник |
| --- | --- | --- |
| SX1262 NSS / CS | 46 | [docs/pinmap.md:84-84](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L84-L84) |
| SX1262 SCK / MOSI / MISO | 14 / 13 / 21; общие с SD | [docs/pinmap.md:76-78](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L76-L78) |
| SX1262 RESET / BUSY / DIO1 | 1 / 47 / 10 (IRQ) | [docs/pinmap.md:85-87](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L85-L87) |
| LoRa + GPS enable | PCA9535 IO0_0, высокий уровень включает общую шину 3,3 В | [docs/pinmap.md:53-53](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L53-L53) |
| microSD CS | 12; SPI 14/13/21, отдельный CS | [docs/pinmap.md:109-114](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L109-L114) |
| I²C SDA / SCL | 39 / 40, общая шина всех перечисленных I²C-микросхем | [docs/pinmap.md:9-10](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L9-L10) |
| PCA9535 INT | 38 | [docs/pinmap.md:11-11](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L11-L11) |
| GT911 INT / RESET | 3 / 9 | [docs/pinmap.md:120-125](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L120-L125) |
| RTC INT | 2 | [docs/pinmap.md:129-134](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L129-L134) |
| GPS TX ESP → RX GPS | 43 (U0TXD), через R11 | [docs/pinmap.md:94-94](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L94-L94) |
| GPS RX ESP ← TX GPS | 44 (U0RXD), через R12 | [docs/pinmap.md:95-95](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L95-L95) |
| GPS baud | L76K 9600; MIA-M10Q 38400, требуется определение модуля; L76K именно на нашей плате не подтверждён | [docs/pinmap.md:96-105](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L96-L105) |
| Frontlight | GPIO11 → EN PT4103B23F; PWM до примерно 1 кГц, 0% выкл., 100% полный ток | [docs/pinmap.md:41-45](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L41-L45) |
| BOOT | GPIO0, низкий уровень | [docs/pinmap.md:17-17](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L17-L17) |
| Боковая функциональная кнопка S3 | PCA9535 IO1_2 (линейный номер 10), не GPIO48 | [docs/pinmap.md:63-63](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L63-L63) |

| Радионастройка | Подтверждение | Источник |
| --- | --- | --- |
| RF switch | DIO2 SX1262 управляет RF switch; отдельный GPIO MCU не указан. Макрос Meshtastic `LORA_DIO2=47` означает BUSY, не физический DIO2 SX1262. | [variants/esp32s3/t5s3_epaper/variant.h:113-124](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/variant.h#L113-L124) |
| TCXO | 2,4 В через DIO3 SX1262 — настройка примера LilyGO и Meshtastic; не отдельный GPIO MCU. | [examples/lora_send/main/main.ino:173-187](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/examples/lora_send/main/main.ino#L173-L187); [variants/esp32s3/t5s3_epaper/variant.h:123-124](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/variant.h#L123-L124) |

Общую SPI следует обслуживать одним владельцем шины/мьютексом с отдельными CS и транзакциями. Это инженерное следствие общей распиновки, а не аппаратно проверенный режим. Нельзя выключать GPS через IO0_0, сохраняя LoRa включённым: питание общее.

## I²C-микросхемы

| Микросхема | Адрес | Назначение | Источник |
| --- | --- | --- | --- |
| PCA9535PW | 0x20 | Расширитель портов | [docs/pinmap.md:152-152](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L152-L152) |
| PCF8563TS | 0x51 | RTC; PCF85063 в старом README — исправленная ошибка | [docs/pinmap.md:153-164](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L153-L164) |
| BQ27220YZFR | 0x55 | Счётчик заряда | [docs/pinmap.md:154-154](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L154-L154) |
| GT911 | 0x5D | Сенсор; альтернативный адрес 0x14 для этой платы не подтверждён | [docs/pinmap.md:155-155](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L155-L155) |
| TPS651851RSLR (семейство TPS65185) | 0x68 | Высоковольтное питание EPD | [docs/pinmap.md:156-156](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L156-L156) |
| BQ25896 | 0x6B | Зарядка аккумулятора | [docs/pinmap.md:157-159](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L157-L159) |

## Все выводы PCA9535

| Порт / линейный номер | Сеть | Направление / смысл | Источник |
| --- | --- | --- | --- |
| IO0_0 / 0 | LORA_EN | Выход, общее питание LoRa/GPS | [docs/pinmap.md:53-53](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L53-L53) |
| IO0_1 / 1 | NC | Не подключён | [docs/pinmap.md:54-54](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L54-L54) |
| IO0_2 / 2 | NC | Не подключён | [docs/pinmap.md:55-55](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L55-L55) |
| IO0_3 / 3 | NC | Не подключён | [docs/pinmap.md:56-56](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L56-L56) |
| IO0_4 / 4 | NC | Не подключён | [docs/pinmap.md:57-57](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L57-L57) |
| IO0_5 / 5 | NC | Не подключён | [docs/pinmap.md:58-58](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L58-L58) |
| IO0_6 / 6 | NC | Не подключён | [docs/pinmap.md:59-59](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L59-L59) |
| IO0_7 / 7 | NC | Не подключён | [docs/pinmap.md:60-60](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L60-L60) |
| IO1_0 / 8 | EP_OE | Выход, разрешение выхода панели | [docs/pinmap.md:61-61](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L61-L61) |
| IO1_1 / 9 | EP_MODE | Выход, режим панели | [docs/pinmap.md:62-62](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L62-L62) |
| IO1_2 / 10 | BUTTON | Вход, кнопка S3 | [docs/pinmap.md:63-63](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L63-L63) |
| IO1_3 / 11 | TPS_PWRUP | Выход, запуск питания | [docs/pinmap.md:64-64](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L64-L64) |
| IO1_4 / 12 | VCOM_CTRL | Выход, управление EP_VCOM | [docs/pinmap.md:65-65](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L65-L65) |
| IO1_5 / 13 | TPS_WAKEUP | Выход, пробуждение TPS | [docs/pinmap.md:66-66](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L66-L66) |
| IO1_6 / 14 | TPS_PWR_GOOD | Вход, питание готово | [docs/pinmap.md:67-67](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L67-L67) |
| IO1_7 / 15 | TPS_INT | Вход, прерывание TPS | [docs/pinmap.md:68-68](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L68-L68) |

Нужен общий слой владения PCA9535: запись питания панели должна сохранять IO0_0 и конфигурацию кнопки. Проверить read-modify-write и кеши библиотеки, сериализовать I²C с сенсором, RTC и PMIC. Нельзя считать весь порт 1 выходами.

## Параллельная панель

| Сигнал | GPIO / значение | Источник |
| --- | --- | --- |
| Панель | ED047TC1, 960×540, 16 градаций серого, 4,7 дюйма | [README.md:41-41](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L41-L41) |
| CKH | 4 | [docs/pinmap.md:28-28](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L28-L28) |
| D0 / D1 / D2 | 5 / 6 / 7 | [docs/pinmap.md:29-31](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L29-L31) |
| D3 / D4 / D5 / D6 | 15 / 16 / 17 / 18 | [docs/pinmap.md:33-36](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L33-L36) |
| D7 | 8 | [docs/pinmap.md:32-32](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L32-L32) |
| STV | 45 | [docs/pinmap.md:37-37](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L37-L37) |
| CKV | 48 | [docs/pinmap.md:38-38](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L38-L38) |
| STH | 41 | [docs/pinmap.md:39-39](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L39-L39) |
| LE | 42 | [docs/pinmap.md:40-40](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L40-L40) |
| OE / MODE / VCOM | Через PCA9535/TPS, не прямые GPIO | [docs/pinmap.md:43-43](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L43-L43) |

В карте производителя GPIO35/36/37 названы неиспользуемыми на уровне сетей платы. Это не разрешение использовать их: доступность на конкретном модуле с OPI PSRAM не подтверждена ([docs/pinmap.md:22-22](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/docs/pinmap.md#L22-L22)). Остальные GPIO, отсутствующие в таблицах, не объявляются свободными.

## Ревизии: не смешивать профили

| Версия | Различия | Источник |
| --- | --- | --- |
| H752 | Старая, без TPS65185 и GPS; LoRa есть. Meshtastic V1: I²C 6/5; SPI MOSI/MISO/SCK 17/8/18; SD CS16; touch INT15/RST41; свет GPIO40; кнопка GPIO48; LoRa RST43/IRQ3/BUSY44. | [README.md:25-31](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L25-L31); [variants/esp32s3/t5s3_epaper/pins_arduino.h:9-24](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/pins_arduino.h#L9-L24); [variants/esp32s3/t5s3_epaper/variant.h:10-33](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/variant.h#L10-L33); [variants/esp32s3/t5s3_epaper/variant.h:72-124](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/variant.h#L72-L124) |
| H752-01 Pro | TPS65185 + PCA9535, GPS, LoRa; распиновка этого документа; Meshtastic V2. | [README.md:25-47](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L25-L47); [variants/esp32s3/t5s3_epaper/platformio.ini:81-90](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/platformio.ini#L81-L90) |
| H752-01 Pro Lite | Та же схема, но LoRa и GPS не установлены; нельзя обещать радио/GPS после одной прошивки. | [README.md:25-31](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/README.md#L25-L31) |

## Библиотеки панели и решение для MeshMesh

| Свойство | FastEPD | epdiy |
| --- | --- | --- |
| Лицензия | SPDX `Apache-2.0`: [LICENSE:1-15](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/LICENSE#L1-L15) | SPDX `LGPL-3.0-only` по формулировке README «version 3»; metadata использует старое обозначение `LGPL-3.0`: [README.md:189-192](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/README.md#L189-L192); [library.json:17-17](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/library.json#L17-L17) |
| Последний GitHub release на дату проверки | [2.2.0, 24.05.2026](https://github.com/bitbank2/FastEPD/releases/tag/2.2.0) | [2.1.3, 01.08.2026](https://github.com/vroland/epdiy/releases/tag/2.1.3) |
| Точный путь для H752-01 | Пример LilyGO: `initPanel(BB_PANEL_EPDIY_V7, 26666666)`, затем `setPanelSize(960,540)`: [examples/FastEPD/getting_started/getting_started.ino:61-62](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/examples/FastEPD/getting_started/getting_started.ino#L61-L62); upstream V7 совпадает по шине и TPS/PCA: [src/FastEPD.inl:228-229](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.inl#L228-L229); [src/FastEPD.inl:829-899](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.inl#L829-L899) | Upstream `lilygo_board_s3`: [src/board/lilygo_board_s3.c:31-60](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/src/board/lilygo_board_s3.c#L31-L60); [src/board/lilygo_board_s3.c:257-271](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/src/board/lilygo_board_s3.c#L257-L271). LilyGO vendored использует `epd_board_v7` + `ED047TC1`: [examples/display_test/main/main.cpp:56-64](https://github.com/Xinyuan-LilyGO/T5S3-4.7-e-paper-PRO/blob/87436b5c9d0d4fc09f44ef43a4fb5d41a757494a/examples/display_test/main/main.cpp#L56-L64) |
| Ловушка имени | `BB_PANEL_LILYGO_T5PRO` — старая H752, другие GPIO и shift-register power; для H752-01 не выбирать: [src/FastEPD.inl:246-247](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.inl#L246-L247); [src/FastEPD.inl:684-741](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.inl#L684-L741) | `epd_board_lilygo_t5_47` и `..._touch` не равны `lilygo_board_s3`; название T5 само по себе недостаточно. [src/board/epd_board_lilygo_t5_47.c:211-228](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/src/board/epd_board_lilygo_t5_47.c#L211-L228) |
| Буферы / PSRAM | 1/2/4 bpp ([режимы](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.h#L180-L184)); current выделяется как 4 bpp (259200 байт), temp W×H/4 (129600 байт) в SPIRAM; previous внутри current для 1/2 bpp. Дополнительно DMA. [src/FastEPD.inl:1902-1946](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.inl#L1902-L1946) | High-level: front/back/difference в PSRAM, 4 bpp (259200 байт на упакованный кадр 960×540); цвета API 0x00 чёрный … 0xF0 белый. [src/epd_highlevel.h:48-100](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/src/epd_highlevel.h#L48-L100) |
| Частичное обновление | `partialUpdate(keepOn,startRow,endRow)`, `fullUpdate(clearMode,keepOn,BB_RECT*)`, `setPasses(...)`: [src/FastEPD.h:369-386](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/src/FastEPD.h#L369-L386). Meshtastic включает `FAST_EPD_PARTIAL_UPDATE_BUG` и использует rect update; причина и применимость к upstream 2.2.0 не подтверждены: [variants/esp32s3/t5s3_epaper/platformio.ini:25-40](https://github.com/meshtastic/firmware/blob/e6ca461a444a35fba388dec013d295153d467440/variants/esp32s3/t5s3_epaper/platformio.ini#L25-L40) | `epd_hl_update_area(state,mode,temp,rect)` / `epd_hl_update_screen`; перед вызовом poweron, после poweroff; GC16/GL16. [src/epd_highlevel.h:106-137](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/src/epd_highlevel.h#L106-L137) |

Рекомендация: FastEPD с зафиксированным коммитом и профилем `BB_PANEL_EPDIY_V7`, размером 960×540. Это подтверждено примерами производителя и соответствием шины/питания upstream; готовая аппаратная совместимость пока не подтверждена. Начать с монохромного кадра и ограниченных полос обновления, затем проверить градации и ghosting. Не считать частичный режим всех форматов одинаковым: previous в исходнике предусмотрен для 1/2 bpp, режим 4 bpp требует отдельной проверки. VCOM по умолчанию −1600 мВ — параметр примера/библиотеки, не измеренная калибровка нашей панели.

Apache-2.0 позволяет сохранить собственный код MeshMesh под MIT, но библиотеку нельзя перелицензировать в MIT: приложить её LICENSE, сохранить атрибуцию и имеющийся NOTICE, отметить изменения файлов ([LICENSE:89-121](https://github.com/bitbank2/FastEPD/blob/d0abaf078d79cfc560d1a6e550fcc17dc939a5cf/LICENSE#L89-L121)). Не переносить целиком vendor-каталог с чужими шрифтами без проверки их отдельных лицензий.

epdiy технически пригоден как альтернатива и справочник, но LGPL-3.0 требует отдельного соблюдения условий при статической линковке: исходники изменений библиотеки, уведомления, тексты GPL/LGPL и возможность пересобрать/перелинковать приложение с изменённой библиотекой; при применимости — installation information. Это не автоматическое требование перевести весь независимый MeshMesh в GPL, но обычного MIT LICENSE проекта недостаточно ([LICENSE:67-117](https://github.com/vroland/epdiy/blob/42c16127dc5d4bca15e830624f22666ad914575f/LICENSE#L67-L117)). Для первого MIT-выпуска FastEPD проще. GPL-код Meshtastic и MeshInk в драйвер не переносить.

## Что проверить на физической плате

| Вопрос | Статус / проверка |
| --- | --- |
| Ревизия и радио | Не подтверждено: фото маркировки H752-01 и радиомодуля, диапазон 868 МГц; сохранить заводской образ до записи. |
| PSRAM / flash / USB | Не подтверждено: размер, стабильная частота PSRAM, перечисление USB, boot/reset и работа CDC без подключённого терминала. Сверить предупреждение Meshtastic о 40 МГц. |
| I²C / PCA | Не подтверждено: скан адресов, уровни кнопок, совместное управление PCA без выключения радио и без потери входа S3. |
| GPS | Не подтверждено: L76K или MIA-M10Q, автодетект baud, fix на улице, влияние общего питания и пробуждения. |
| Панель | Не подтверждено: выбранный профиль FastEPD, ориентация, VCOM, частичные полосы/прямоугольники, ghosting, полное очищение, 1/2/4 bpp, температура и безопасное выключение TPS. |
| Touch / frontlight / кнопки | Не подтверждено: координаты и ориентация GT911, IRQ/сброс/адрес при загрузке, яркость и PWM, физические кнопки и источники wake. |
| Батарея / RTC | Не подтверждено: заряд/разряд и калибровка BQ27220, реальная ёмкость, RTC с резервным питанием, ток сна. |
| Совместная работа | Не подтверждено: SD и LoRa на общей SPI, реальный двусторонний обмен и ACK одновременно с обновлением панели, USB и BLE companion; отсутствие reset, голодания радио и дублей. |

