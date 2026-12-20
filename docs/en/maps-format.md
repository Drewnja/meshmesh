# Offline map format, version 1

> A copy of [docs/maps-format.md](../maps-format.md), which is written in English; when they differ, the original is current.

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

M9 caches up to 12 expanded tiles in PSRAM. It can temporarily display cached tiles from an adjacent zoom level without counting them towards SD coverage. Storage reads and RLE decoding
run in bounded batches between radio ticks. The UI only copies visible rows
from complete, validated tiles. Gray regions indicate unavailable tiles;
M9's own access point provides no internet.

Optional USB transfer compression: `map zbegin {z,x,y,size,crc,packed_size}`
announces a zlib stream containing the same RLE payload. `map chunk` receives
compressed bytes; `map finish` verifies exact decompressed size, complete zlib
stream, RLE pixel count and original CRC before writing. Decompression output
is bounded by the declared size (max 262144), and the miniz state is heap
allocated because it does not fit the Arduino loop stack. Stored files and
web packages remain unchanged. Upload data are buffered per tile in PSRAM;
only a complete validated tile is written to SD.

Web tiles (M9, Wi-Fi client with internet): a missing tile is requested from the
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

## Radio Atlas on M9 and T5

Build an area with relief on the device page or in Android. Save it to the board SD
directly, via a package file or by copying a phone area. Rebuild old shaded maps to
add elevations. The receiver needs firmware that accepts layer 19. Leave a margin
around both endpoints.

Tap A–B on the map. A defaults to a trusted GPS or phone fix. Tap A to override it
and hold the new location. Hold B or tap a geolocated contact. The − and + buttons
set antenna heights above ground in metres (1–100, initially 2 and 10, saved on
the board). Map shows numbered points around A. Link restores the profile.
The three highest minimum LOS clearances come from 16 candidates at 150 and 300 m,
every 45° clockwise from north. A negative clearance means even that route is
obstructed. The model cannot determine whether a point is accessible.

The profile uses 257 great-circle samples over 100 m to 50 km. Terrain includes
x(D−x)/(2kR) with k = 4/3 and R = 6371 km. The solid line joins the antennas.
Dashed curves mark 60% of the first Fresnel zone at the current frequency.
Terrain touching or crossing the ray means blocked (× at the worst point).
Intrusion into the 60% envelope alone means partially obstructed. Otherwise the
prediction is line of sight. FSPL is free-space loss without antenna gains.
Buildings, vegetation, narrow ridges and interference can change the outcome.
RSSI gives neither distance nor direction.

The separate **measured** strip projects Rx locations within 100 m of the segment
from the latest 256 Wardrive records. It includes all nodes and excludes pings and
echoes. Dots can overlap. These records neither prove a link to B nor affect the prediction.

### Elevation layer

MMAP1/MMT1 code 19 identifies elevation layer v1 with z12 X/Y indices.
The manifest atlas field counts these records, tiles includes them and zooms lists
only visual layers. SD path is /meshmesh/maps/19/X_Y.mmt. A 128×128 grid stores
rounded 2×2 Terrarium block means in metres, about 76 m × cos(latitude) apart,
row-major from the northwest. Each little-endian pair holds a uint16 run in
quarter-cell units (multiples of four totalling 65536) and an int16 elevation.
Maximum 64 KiB per tile with CRC32 over encoded bytes. M9 and T5 read up to 1024
bytes per turn, caches up to 16 grids in PSRAM and interpolates bilinearly.
Newer uploads replace shared tiles. Missing or corrupt data disqualifies a path.
Automatic street tile caching does not fetch elevations.
