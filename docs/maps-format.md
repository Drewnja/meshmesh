# Offline map format, version 1

Coordinates use the standard spherical Web Mercator tile grid. Tiles are
256×256 pixels; supported zooms 10–17. Data are RGB565, little endian.
Attribution must accompany every map: © OpenStreetMap contributors / ODbL.
The base data remain subject to ODbL; the application does not claim ownership.

Package (`.mmmap`): six bytes `MMAP1\n`, uint32 LE manifest byte length,
UTF-8 JSON manifest (max 2048 bytes), then consecutive tile records.
Manifest: version, name, latitude, longitude, bounds [south,west,north,east],
zooms, default_zoom, tiles, attribution, created (Unix UTC).
Tile record: uint8 zoom, uint32 LE x,y,payload length,CRC32, followed by payload.
CRC is IEEE CRC32 of the encoded payload, compatible with zlib.crc32.

Payload consists of uint16 LE run length and uint16 LE RGB565 colour pairs.
Every run must be nonzero. Expansion must total exactly 65536 pixels;
maximum payload length is 262144 bytes. All records are checked before upload.

Device files: `/meshmesh/maps/Z/X_Y.mmt`. Header is 24 bytes: magic MMT1
at 0, zoom at 4, bytes 5–7 zero, x,y,length,CRC32 at 8,12,16,20.
Complete tiles replace previous files only after full RLE and CRC validation;
interrupted uploads stay `.part` and do not replace the previous complete tile.
Replacement uses an `.old` file to recover a rename interrupted by power loss.
The active manifest is `area.json`; the saved-area catalog is `areas/*.json`.
Maps from multiple areas coexist. Shared tile coordinates use the newest tile.

Uploads use bounded chunks: 512 binary bytes encoded as base64 in USB commands,
up to 2048 decoded bytes via authenticated `/api/maps/chunk` JSON `{data: base64}`.
Using binary HTTP `arg("plain")` on Arduino 2.x would truncate at NUL, so the
API deliberately uses base64 and tests payloads containing NUL bytes.
The tile GET API returns the exact binary `.mmt` file.

M9 caches up to 12 RGB565 tiles in PSRAM. While a zoom level loads, cached adjacent levels can temporarily fill gaps without counting towards SD coverage. T5 caches up to 20 luminance tiles
(1.25 MiB), enough for the worst-case 5×4 or 4×5 grid. Its SD files remain
RGB565. The renderer protects visible tiles before fetching a newly exposed edge.
On M9 and T5, `map info` reports `view_tiles` and `sd_tiles` for the native viewport.
**Save view** adds a catalog entry with `paper_view: true`, center, bounds and
one zoom level when every visible tile has been read from or committed to SD.
It does not fetch other zoom levels or duplicate files. The catalog holds 24
entries. The same coordinates can later receive updated tiles.

Storage reads and RLE decoding
run in bounded batches between radio ticks. The UI only copies visible rows
from complete, validated tiles. Gray regions indicate unavailable tiles;
the device's own access point provides no internet.

Optional USB transfer compression: `map zbegin {z,x,y,size,crc,packed_size}`
announces a zlib stream containing the same RLE payload. `map chunk` receives
compressed bytes; `map finish` verifies exact decompressed size, complete zlib
stream, RLE pixel count and original CRC before writing. Decompression output
is bounded by the declared size (max 262144), and the miniz state is heap
allocated because it does not fit the Arduino loop stack. Stored files and
web packages remain unchanged. Upload data are buffered per tile in PSRAM;
only a complete validated tile is written to SD.

Web tiles (M9 and T5, Wi-Fi client with internet): a missing tile is requested from the
tile server (default `https://tile.openstreetmap.org/{z}/{x}/{y}.png`, USB
`internet tiles URL|default`), shown as soon as it arrives and written to SD as the
same MMT1 file an upload produces, in 4 KB steps with the `.part`/`.old` order.
Download and PNG decoding run on a core-0 worker task; the loop keeps SD, display
and LoRa (one SPI bus). PNG: non-interlaced, 256 or 512 px square (512 decimated
2:1), all colour types; transparency blends onto the missing-tile grey. Failed tiles
are not retried for 60 s; HTTP 403/418/429 pauses downloads for 2 minutes. The
User-Agent identifies MeshMesh as the OSM tile policy requires; only viewed tiles are
fetched, no bulk prefetch. Zoom 3-18 for viewing; uploads keep 10-17.
Without GPS or a saved view (NVS `mm-map`), the map centres on an approximate IP
location (get.geojs.io, then ipapi.co; this sends the public IP to that service).

Relief (page and app builder, option «Рельеф и горизонтали»): elevations come from Terrain Tiles
(Mapzen terrarium PNG on AWS Open Data, `elevation-tiles-prod`, CORS open; elevation =
R·256 + G + B/256 − 32768 m; sources SRTM, GMTED, ETOPO1 and others,
https://registry.opendata.aws/terrain-tiles) at zoom 12 at most, sampled bilinearly. Hillshade
from the north-west is applied in a few discrete steps after the area fills (water stays flat), so
runs stay long: about 60 KB per tile in the Alps against about 30 KB for a flat city. Contour
lines: interval from the 75th percentile of the area's slope (lines about 6 px apart), at least 20 m
at zoom 12 and 10 m above, every fifth line darker and two pixels wide. Peaks (`natural=peak`) get a
triangle and height, paths and tracks a dashed line. The manifest gets `"relief": true` and the
Mapzen credit in `attribution`; the firmware ignores the extra field. Without the elevation service
the tile is drawn without relief and the page says how many.

Overpass: overpass-api.de, then the public mirrors maps.mail.ru and overpass.private.coffee when the
main server answers 429/504 or does not answer.

Phone storage (Android app 0.16.0, `api/MapStore.kt`): areas live in the app's own folders —
internal memory (`files/maps`) or the phone's removable SD card (`Android/data/…/files/maps`),
both removed with the app. One folder per area: `area.json` (the package manifest plus id,
storage, tiles, bytes, saved, complete) and `Z/X_Y.mmt`, the same MMT1 files as on a device SD.
A tile is validated (coordinates, RLE run count, size) and written to `.part`, then renamed; an
area is shown only after `finish`; a failed save is deleted, one cut off by closing the app stays
listed as not fully saved until deleted. The page reads tiles from
`/phone-maps/tile?z=&x=&y=[&area=]` (served by the WebView) before the device SD; a newer area
covers older ones. A phone area can be copied to the device SD tile by tile over the current link.
The 200 MB cache of tiles read from a device SD (`TileStore`) is separate and may be trimmed.

Viewing (page and app): zoom 3–18; a missing zoom shows the nearest loaded parent tile enlarged
(up to 6 levels). Nodes are drawn without any base map too.

## Радиоатлас M9 и T5

В веб-интерфейсе или Android подготовьте область с рельефом и сохраните на SD платы.
Можно перенести её через файл или скопировать из памяти телефона. Прежние области
с нарисованными горизонталями нужно подготовить заново. Для нового пакета нужна
прошивка, принимающая слой 19. В радиус области включите оба конца трассы с запасом.

На карте нажмите A–B. Если есть доверенная позиция GPS или телефона, она станет A.
Кнопка A позволяет выбрать другую точку удержанием. Удерживайте B или нажмите на
узел с координатами. Кнопками − и + задайте высоты антенн над землёй в метрах
(1–100, исходно 2 и 10, сохраняются на плате). «Карта» показывает точки вокруг A,
«Связь» возвращает профиль. Нумерация идёт по убыванию минимального просвета LOS
из 16 вариантов на расстояниях 150 и 300 м через 45° от севера. Отрицательный
просвет означает препятствие даже у лучшей точки. Проходимость местности неизвестна.

Профиль строится по 257 отсчётам на дуге большого круга длиной 100 м – 50 км.
К высоте добавляется x(D−x)/(2kR), где k = 4/3 и R = 6371 км. Сплошная линия
соединяет антенны, штриховые ограничивают 60 % первой зоны Френеля на текущей
частоте. Если рельеф касается луча или выше него, трасса перекрыта (× в худшей
точке). Если нарушена только граница 60 %, трасса частично перекрыта. Иначе есть
прямая видимость. FSPL — потери в свободном пространстве без усиления антенн.
Это прогноз. Дома, растительность, узкие гребни и помехи могут изменить результат.
RSSI не определяет ни расстояние, ни направление.

Точки **замеров** под графиком — места приёма любых пакетов Rx в полосе ±100 м,
спроецированные на трассу. Используется буфер последних 256 записей Wardrive
(пинги и эхо исключены из показа). Совпавшие точки могут сливаться.
Это не подтверждает связь с B и не влияет на оценку.

### Двоичный слой высот

В MMAP1/MMT1 код 19 обозначает слой высот версии 1, координаты X/Y относятся к z12.
Поле manifest.atlas содержит количество таких записей, tiles включает их, zooms — только карту.
На SD путь /meshmesh/maps/19/X_Y.mmt. Каждая ячейка 128×128 сетки — округлённое среднее
блока 2×2 Terrarium в метрах (шаг около 76 м × cos широты). Порядок построчный с
северо-запада. Пара LE содержит uint16 длины серии в единицах четверти ячейки
(кратно 4, всего 65536) и int16 высоты. До 64 КиБ на тайл, CRC32 по закодированным
данным. Чтение по 1024 байта, кэш до 16 сеток в PSRAM, интерполяция билинейная.
Общие тайлы заменяются при обновлении. Недостающий или повреждённый тайл исключает
трассу из расчёта. Автоматический кэш уличных карт высоты не загружает.
