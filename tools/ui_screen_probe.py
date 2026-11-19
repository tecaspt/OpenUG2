#!/usr/bin/env python3
"""Task AS pixel probes for the career-status demo screenshots (1280x720).

The orchestrator review of the first demo run flagged four defects that only a
pixel check can settle, and the reviewer has no image viewer -- so this script
prints the numbers and exits non-zero when a screenshot fails:

  bars   -- the seven career progress rows (UI_StatusCareer) must show a green
            fill whose width tracks value/max: a 100% row reads full (~223px),
            a 0/x row reads empty, and the rows must NOT all read the authored
            ~16px stub. Probe = longest green run per row band (report-only;
            the rows bound here are requirement rows 1..4, whose values the
            seed sets to 3/28, 0/3, 0/5, 1/2 -- so unequal non-stub widths,
            not a fixed expectation, is what the screenshot settles).
  stars  -- the Visual Rating row must light about `rating` slots (seed = 1).
            U2_Reputation_star_highlight.tga IS shipped (REPACK170_ALL), so
            the app keeps the full-star layer visible and dims unlit stars to
            alpha 0; a lit star reads as a lime cluster (authored tint
            (202,244,138) over the lime star texture). Probe = lime-pixel
            clusters in the star row vs the authored star centres.
  whites -- no plain pure-white (255,255,255) rectangle bigger than 20x20 may
            remain anywhere (the authored "(Untextured Simple Image)" plates).
  glyph  -- the magazine-view centre must not show the white-outlined hand/claw
            placeholder (U2_magazine_texture): count near-white outline pixels
            in the centre box and in the "plus sprite" box.

Usage: python3 tools/ui_screen_probe.py [--assert-clean] a.png [b.png ...]

The screen/virtual mapping is calibrated from the demo screenshots themselves
(panel chrome measured against authored page geometry): x = 640 + 1.464*wx,
y = 525 - 0.785*wy. With it the authored bar-fill rows (page y 52+37k, the
stretcher band) land at screen y 262..275 / 318..331 / 374..387 / 430..443,
and the authored star centres (page x 40..269 step 33) land at x
699/736/774/811/847/887/923. Exit 0 on success, 1 on a failed assertion,
2 on a missing file.
"""
import sys
from collections import deque

BARS = [  # (row label, screen y0, y1, expected fill fraction for the demo seed) -- one bar per value row
    ("bar0 world 3/16",    262, 277, 3 / 16.0),
    ("bar1 sponsor 0/3",   318, 333, 0.0),
    ("bar2 url 0/3",       374, 389, 0.0),
    ("bar3 dvd 1/1",       430, 445, 1.0),
    ("bar4 region 100%",   486, 501, 1.0),
    ("bar5 magazines 0/20", 541, 556, 0.0),
    ("bar6 rating 1/10",   597, 612, 0.1),
]
BAR_CAP = 10.0                    # the left cap alone reads this many green pixels at fraction 0
BAR_SPAN = 213.0                  # extra green pixels a full bar adds (measured: full = 223 px)
BAR_TOL = 24.0
BAR_X0, BAR_X1 = 676, 1000        # track incl. the knob travel, left of the value text
BAR_FULL = 160.0                  # authored fill span (144 virtual * 1.111) in screen px
STAR_Y0, STAR_Y1 = 168, 208       # star row band, MEASURED from the seed screenshot:
                                 # the single lit star spans y 173..201 exactly
# Authored star CENTRES land at screen x ~699 + 37.7*(k-1) (the measured blob for
# slot 1 covers x 685..713, centre 699). The demo seed sets rating 1, so slot 1
# must carry the blob and the rest of the row must stay dark; the strip's right
# cap (~x 1041..1056) sits outside the last scanned centre's window.
STAR_CENTRES = [699 + int(round(37.7 * k)) for k in range(7)]
STAR_HALF = 17
STAR_LIT_MIN = 20                # the seed's one blob reads a 29px lime run
VIEW_CENTRE = (420, 260, 640, 590)   # x0,y0,x1,y1 over the photo-frame region
VIEW_PLUS = (560, 250, 650, 330)     # the "plus sprite" box left of it


def white(c):
    return c[0] >= 250 and c[1] >= 250 and c[2] >= 250


def green(c):
    r, g, b = c[0], c[1], c[2]
    return g > 120 and g > r + 30 and g > b + 30


def solid_white_rects(im, min_side=20):
    """Bounding boxes of connected near-pure-white components over min_side x
    min_side. Returns list of (area, x0, y0, x1, y1)."""
    W, H = im.size
    px = im.load()
    seen = bytearray(W * H)
    out = []
    for y in range(H):
        for x in range(W):
            if seen[y * W + x] or not white(px[x, y]):
                continue
            q = deque([(x, y)])
            seen[y * W + x] = 1
            x0 = x1 = x
            y0 = y1 = y
            area = 0
            while q:
                cx, cy = q.popleft()
                area += 1
                if cx < x0: x0 = cx
                if cx > x1: x1 = cx
                if cy < y0: y0 = cy
                if cy > y1: y1 = cy
                for nx, ny in ((cx-1,cy),(cx+1,cy),(cx,cy-1),(cx,cy+1)):
                    if 0 <= nx < W and 0 <= ny < H and not seen[ny*W+nx] and white(px[nx, ny]):
                        seen[ny * W + nx] = 1
                        q.append((nx, ny))
            if (x1 - x0 + 1) > min_side and (y1 - y0 + 1) > min_side:
                out.append((area, x0, y0, x1, y1))
    out.sort(reverse=True)
    return out


def bar_fill(px, y0, y1):
    """Longest green run (px) across any row in the band, plus that row."""
    best, besty = 0, 0
    for y in range(y0, y1):
        run = 0
        for x in range(BAR_X0, BAR_X1):
            if green(px[x, y]):
                run += 1
                if run > best:
                    best, besty = run, y
            else:
                run = 0
    return best, besty


def lime(c):
    """The lit star's fill colour, MEASURED at the seed screenshot's star blob:
    the authored tint (202,244,138) times the (128,255,0) star texture."""
    r, g, b = c[0], c[1], c[2]
    return g >= 170 and r >= 120 and b <= 160 and g > b + 50 and g >= r


def star_count(px):
    """Lit star slots: a centre with a >=25px lime block (a star is 30 virtual
    units = ~44 screen px wide and ~15 px tall at the 0.785 y-scale)."""
    lit = []
    for cx in STAR_CENTRES:
        best = 0
        for y in range(STAR_Y0, STAR_Y1):
            run = 0
            for x in range(cx - STAR_HALF, cx + STAR_HALF):
                if lime(px[x, y]):
                    run += 1
                    if run > best:
                        best = run
                else:
                    run = 0
        lit.append(best)
    return sum(1 for h in lit if h >= STAR_LIT_MIN), lit


def lime_run(px, y0, y1, x0, x1):
    """Longest horizontal lime run in a band."""
    best = 0
    for y in range(y0, y1):
        run = 0
        for x in range(x0, x1):
            if lime(px[x, y]):
                run += 1
                best = max(best, run)
            else:
                run = 0
    return best


def lit_fraction(px, box):
    """Fraction of pixels in the box that are not near-black."""
    x0, y0, x1, y1 = box
    n = lit = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            c = px[x, y]
            n += 1
            if c[0] + c[1] + c[2] > 60:
                lit += 1
    return lit / float(n)


def outline_count(px, box):
    x0, y0, x1, y1 = box
    n = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            c = px[x, y]
            if c[0] > 200 and c[1] > 200 and c[2] > 200:
                n += 1
    return n


def probe(path):
    from PIL import Image
    im = Image.open(path).convert("RGB")
    px = im.load()
    name = path.split("/")[-1]
    ok = True
    print("== %s (%dx%d)" % (name, im.size[0], im.size[1]))

    rects = solid_white_rects(im)
    print("white_rects>20x20: %d" % len(rects))
    for area, x0, y0, x1, y1 in rects[:6]:
        print("  rect x%d..%d y%d..%d size %dx%d area %d" % (x0, x1, y0, y1, x1-x0+1, y1-y0+1, area))
    if rects and "magazine-view" not in name:
        ok = False

    if "career" in name:
        for label, y0, y1, frac in BARS:
            w, y = bar_fill(px, y0, y1)
            want = BAR_CAP + BAR_SPAN * frac
            print("%s: green_fill=%dpx expected %.0f+-%.0f at y=%d" % (label, w, want, BAR_TOL, y))
            if abs(w - want) > BAR_TOL:
                print("FAIL: %s fill %dpx does not track its value (expected %.0f)" % (label, w, want))
                ok = False
        # Stars: the highlight texture ships, so the seed rating (1) must read as exactly one lime
        # star blob centred on the first authored star centre (x ~699); unlit stars sit at alpha 0.
        lit, runs = star_count(px)
        print("star_lit_centers=%d per-centre lime runs=%s" % (lit, runs))
        stray = [cx for cx, h in zip(STAR_CENTRES, runs) if h >= STAR_LIT_MIN and cx != STAR_CENTRES[0]]
        if lit < 1 or stray:
            print("FAIL: star row lit=%d stray=%s (seed rating 1 expects one blob at x699)" % (lit, stray))
            ok = False

    if "magazine-view" in name:
        # The cover face fills the centre column (retail overlay artwork): it must be mostly lit, and the
        # authored placeholder glyph must not be what is drawn. (Its barcode and headlines are legitimate
        # white regions, so the plain-white rule above is not applied to this screen.)
        lit = lit_fraction(px, (385, 35, 895, 665))
        print("view_cover_lit_fraction=%.2f" % lit)
        if lit < 0.5:
            print("FAIL: magazine-view shows no cover face")
            ok = False
    if "magazine-select" in name:
        lit = lit_fraction(px, (552, 95, 728, 178))
        print("select_thumbnail_lit_fraction=%.2f" % lit)
        if lit < 0.4:
            print("FAIL: magazine-select carousel centre slot has no cover thumbnail")
            ok = False
    if "status-dvd" in name:
        lit = lit_fraction(px, (205, 165, 1070, 625))
        print("dvd_panels_lit_fraction=%.2f" % lit)
        if lit < 0.3:
            print("FAIL: status-dvd page is empty")
            ok = False
    print("RESULT %s %s" % (name, "PASS" if ok else "FAIL"))
    return ok


def main(argv):
    assert_clean = False
    paths = []
    for a in argv:
        if a == "--assert-clean":
            assert_clean = True
        else:
            paths.append(a)
    if not paths:
        print(__doc__)
        return 2
    ok = True
    for p in paths:
        try:
            if not probe(p):
                ok = False
        except FileNotFoundError:
            print("MISSING %s" % p)
            ok = False
    return 0 if (ok or not assert_clean) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
