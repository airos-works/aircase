# Testing airCase

## Core tests

    make check-host                 # Linux, ASan + UBSan
    make check                      # on air/OS
    AIRCASE_SWEEP=1 build-host/aircase_tests SweepLimits   # decoder limits

The barcode tests render codes and degrade them like a webcam would
(blur, noise, rotation, perspective, uneven light), then decode them.

## Lookups from Linux

    make lookup-host CURL_INCLUDE=-Ibuild-host/.curl/include \
        CURL_LIB=/usr/lib/x86_64-linux-gnu/libcurl.so.4
    build-host/aircase_lookup 724382975229          # a CD by barcode
    build-host/aircase_lookup 9780141036144         # a book by ISBN
    build-host/aircase_lookup --search "Rumours" "Fleetwood Mac" tape
    build-host/aircase_lookup --image photo.pgm     # read a barcode

`AIRCASE_API_BASE=http://host:port` sends every request to one server, for
a fake catalogue: `/musicbrainz/ws/2`, `/coverart`, `/openlibrary`,
`/olcovers`, `/wikidata/w/api.php`, `/wikipedia/<lang>/api/rest_v1`.

## The app without touching your catalogue

    AIRCASE_LIBRARY_DIR=/boot/home/aircase-test /boot/system/apps/airCase

## Without a camera

`AIRCASE_TEST_CAMERA` takes picture files separated by `:`. The scanner
then shows them one after another, as if they were held up:

- moved in shakily and blurred;
- held still for three seconds, with sensor noise;
- taken away.

Pictures of barcodes test the whole scanning path. `tools/make-test-codes.py
OUTDIR` draws two (a CD and a paperback) to copy to the device:

    AIRCASE_TEST_CAMERA=/boot/home/codes/dsotm.png:/boot/home/codes/1984.png \
        AIRCASE_LIBRARY_DIR=/boot/home/aircase-test /boot/system/apps/airCase

## Scripting

    S=application/x-vnd.airos-airCase
    hey $S acBC with code=724382975229
    hey $S acAS with title="Abbey Road" and creator="The Beatles" and type=vinyl
    hey $S acOP with index="int32(0)"
    hey $S acTB with tab="int32(1)"
    hey $S acSO with key="int32(6)" and descending="bool(false)"
                           # least recently listened / read
    hey $S uded with id=<item id> and field=played and value=now
                           # mark it listened to (value=undo takes it back)
    hey $S acST            # the state as JSON
    hey $S acRF with progress="float(0.7)" and path=/boot/home/frame.png
                           # the open item's animation at 70%, as a PNG
                           # (add closing=true for the closing animation)
    hey $S acCL

Give numbers and flags their types (`int32(…)`, `bool(…)`): `hey` sends a
bare number as another type, which the app reads as missing.

`AIRCASE_ANIMATION_SLOWDOWN=30` runs the opening and closing animations thirty
times slower. `acRF` renders a frame without showing it, so the animation can
be checked without taking over the screen; its PNG has an alpha channel that
the screen ignores (flatten it before scaling it down to look at).
