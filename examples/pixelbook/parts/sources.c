// The files of the sections, for the code under each example. The compiler reads the files themselves.
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// One after the other, each with a 0 after it.
static const unsigned char all[] = {
#embed "../sections/native/frames.blood"
, 0,
#embed "../sections/native/headers.blood"
, 0,
#embed "../sections/native/pushes.blood"
, 0,
#embed "../sections/native/segments.blood"
, 0,
#embed "../sections/native/switches.blood"
, 0,
#embed "../sections/native/levels.blood"
, 0,
#embed "../sections/native/popups.blood"
, 0,
#embed "../sections/native/searches.blood"
, 0,
#embed "../sections/native/pickers.blood"
, 0,
#embed "../sections/native/asks.blood"
, 0,
#embed "../sections/native/liquid.blood"
, 0,
#embed "../sections/native/matter.blood"
, 0,
#embed "../sections/kit/typography.blood"
, 0,
#embed "../sections/kit/fields.blood"
, 0,
#embed "../sections/kit/lists.blood"
, 0,
#embed "../sections/kit/scrolling.blood"
, 0,
#embed "../sections/kit/markdown.blood"
, 0,
#embed "../sections/kit/code.blood"
, 0,
#embed "../sections/kit/colors.blood"
, 0,
#embed "../sections/kit/symbols.blood"
, 0,
#embed "../sections/kit/motion.blood"
, 0,
};

/// Copies all of them to `out` if they fit, and says how long they are.
uint64_t pixelbook_sources(unsigned char *out, size_t cap) {
    if (sizeof all <= cap) memcpy(out, all, sizeof all);
    return sizeof all;
}
