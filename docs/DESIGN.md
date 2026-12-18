# How airCase works

## Layers

| Directory | What | Depends on |
|---|---|---|
| `src/core` | The model (`MediaItem`), the library file, barcode reading, picture analysis (sharpness, motion, the steady meter, frame stacking), the catalogue lookups, procedural textures | C++17 only, tested on Linux |
| `src/net` | `CurlHttp`, the libcurl transport behind `core/Http.h` | libcurl |
| `src/capture` | The camera: a `BMediaRecorder` on the webcam's Media Kit node, from Snap; `TestCamera` for machines without one | Media Kit |
| `src/ui` | The application: shelves, the opened item, the scanner, the find window | Be API |

## Scanning

`ScanWindow` runs three threads:

1. **The camera** (the recorder's own thread) copies each frame into a
   three-slot `FrameExchange`. It asks for 1920×1080, then 1280×720,
   then smaller sizes; barcodes need pixels.
2. **The analyser** takes the newest frame:
   - updates the mirrored preview;
   - feeds a 320-pixel grey copy to `SteadyMeter`, which measures sharpness
     (Laplacian variance, against the camera's own best so far) and
     motion. It fills while the view is sharp and still, which drives the
     clarity gauge and the hold-still bar;
   - stacks steady frames (`FrameStacker`) to average away sensor noise;
   - hands still frames to the decoder.

   When the bar fills, the stacked picture is read thoroughly
   (`DecodeStill`) and saved as the item's photo. An item no service has
   a cover for shows that photo.
3. **The decoder** reads EAN/UPC codes from whole frames. It tries scan
   lines at several angles, with local thresholds per line, sharpening
   passes for soft webcams, check digits, and agreement between lines or
   frames before a code is trusted.

A code is looked up by the `Librarian`, a `BLooper` that owns the HTTP
client and the `Catalog`:

- ISBNs (978/979) go to Open Library first.
- Other codes go to MusicBrainz, trying the EAN-13 and UPC-A forms.
- The best candidate is completed:
  - a release gives the track list, labels, genres, the cover, a
    description of the album, and up to three artists with Wikipedia
    summaries and photos;
  - a book gives its work, description, subjects, contents and authors.
- The pictures are downloaded into `images/<id>-*.jpg`.

The same code within 8 seconds is the same item still in view, so it is
ignored.

## The shelves

`ShelfView` lays items out in rows by group (`Library::GroupLabel`): kind,
decade, month added, or first letter. Each row is drawn once into a
cached bitmap (wood back, plank, items, brass plate), so scrolling only
blits. Each kind has its own case and size:

- a vinyl sleeve is a large square;
- a CD is a jewel case with a hinge;
- a tape is a cassette case with the J-card;
- a MiniDisc is a small caddy;
- a book's width follows its cover.

The textures are generated at start (`core/Textures`: value-noise wood,
leather, paper, linen), so there are no image assets.

## Opening an item

`DetailView` covers the shelf area and animates in an offscreen bitmap:

1. **Flight** (the first 42%): the item lifts off the shelf, grows into
   the right-hand page's place, and its shadow deepens. The shelf
   snapshot fades into dark linen.
2. **Opening**: the cover turns about the spine through 180°. It is drawn
   as vertical strips, each scaled for its depth (camera distance 5.5
   page widths), and shaded as it turns away from the light. Past 90° the
   back of the cover is the left page. A record, CD or MiniDisc slides
   half out to the right as it opens.

Both pages are `PageView`s. They draw into the animation's bitmaps first,
then live once the animation ends. Closing plays the same animation
backwards, back to the item's current place on the shelf.

## Scripting

The app answers these messages (and `hey`):

| Code | Fields | Does |
|---|---|---|
| `acBC` | `code` | look up a barcode and add the best match |
| `acAS` | `title`, `creator`, `type` | search and add the best match |
| `acSF` | `path` | scan a picture file in the scanner |
| `acSC` | | open the scanner |
| `acOP` | `index` | open the n-th item on the shelf |
| `acCL` | | close the open item |
| `acFT` | `type` | filter: -1 all, 0 vinyl … 4 books |
| `acSO` | `key`, `descending` | sort |
| `acTB` | `tab` | page tab: 0 tracks, 1 details, 2 notes |
| `acSR` | `y` | scroll the pages |
| `acST` | | reply with the state as JSON |
