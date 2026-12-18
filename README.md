# airCase

A catalogue of your media for air/OS: vinyl records, CDs, cassette tapes,
MiniDiscs and books, standing on wooden shelves.

![airCase icon](resources/airCase-preview.png)

- **Scan with the camera.** Click **Scan** and hold an item's barcode up to
  the camera. A clarity gauge and a "hold still" bar show when the picture
  is clear. Sharp, still frames are averaged into one clean picture, the
  barcode (EAN-13, UPC-A, EAN-8, UPC-E or an ISBN) is read, and the item is
  looked up and added. Then hold up the next one: scanning keeps going.
  If the wrong pressing was picked, choose **Other edition**. If it should
  not be there, choose **Take it out**.
- **No barcode?** Use **+** (Find an item) to search by title and artist
  or author, or enter the item by hand. **Add to case** puts it on the
  shelf straight away, with a striped bar while its tracks, cover and
  artist are looked up in the background, so you can go on to the next
  one. (If airCase quits first, the lookup carries on at the next start.)
  You can also open a picture of a barcode, or drop one on the window.
- **The shelves.** Filter by kind (vinyl, CDs, tapes, MiniDiscs, books).
  Sort by date added, release date, kind, title, artist/author, or when
  you last listened to it or read it (most recent first, or least recent
  with the ones you never have at the top), in either direction, with
  brass plates for each group. A search field
  finds titles, names, labels, tags and notes.
- **Open an item.** Click it: it lifts off the shelf, the cover swings
  open like a book (a record slides out of its sleeve, a CD out of its
  case), and two pages show:
  - the cover, the title, when you last listened to it (or read it, for
    a book) with a **Mark as listened** / **Mark as read** button, and a
    photo and biography of the artist or author (from Wikipedia);
  - the track list with durations, grouped by side and disc, or a book's
    contents and description;
  - the details: release dates, label or publisher, catalogue number,
    barcode or ISBN, country, genres or subjects, and the days you
    listened to it or read it;
  - **My notes**: a rating, a favourite, kind, condition, where it is
    kept, when and where it was acquired, what you paid, tags and free
    notes.

## On a tablet or phone

Under MobileShell (air/OS Mobile, or the X12 with its keyboard detached)
airCase fills the screen with the same leather and shelves, sized for
fingers. Drag to scroll; the shell's Back gesture closes an open item.
On a tablet an item opens to its two pages; on a phone (a narrow
screen) it opens to the cover's page, and **Tracks ›** (or a swipe)
turns to the tracks, details and notes. The scanner and the Find window
take the whole screen too.

## Where the data comes from

| What | Service |
|---|---|
| Music by barcode or title, track lists and durations | [MusicBrainz](https://musicbrainz.org) (1 request a second, as they ask) |
| Album covers | [Cover Art Archive](https://coverartarchive.org) |
| Books by ISBN or title, contents, covers, authors | [Open Library](https://openlibrary.org) |
| Artist and author biographies and photos | [Wikidata](https://www.wikidata.org) → [Wikipedia](https://www.wikipedia.org) |
| Pressings MusicBrainz does not list (optional) | [Discogs](https://www.discogs.com), with your personal access token |

No account or API key is needed. Discogs lists many more pressings of
records and tapes; to use it, generate a personal access token on
discogs.com (Settings › Developers) and enter it in **Discogs account…**
in airCase's menu. It is asked when MusicBrainz has no such edition (or
is busy), and MusicBrainz's copy of the album still gives the track
lengths and the artist's story. The catalogue is kept in
`~/config/settings/airCase/library.json`, with its pictures in `images/`
next to it. The descriptive text is the services' (CC BY-SA for Wikipedia,
CC0 for MusicBrainz and Open Library data).

## Building

Natively on air/OS (needs `haiku_devel` and `curl_devel`):

    make            # build-haiku/airCase
    make check      # the core tests

Cross-compiled on Linux with the air/OS SDK (`AIROS_SDK`, default
`/data1/airos/sdk`, and `AIROS_DEPS` for libcurl):

    tools/build-cross.sh x86_64
    tools/package.sh x86_64     # artifacts/aircase-<version>-x86_64.hpkg
    make check-host             # core tests on Linux with ASan and UBSan

See [docs/DESIGN.md](docs/DESIGN.md) for how it works, and
[docs/TESTING.md](docs/TESTING.md) for testing without a camera and
scripting it with `hey`.

## License

MIT. See [LICENSE](LICENSE).
