#!/usr/bin/env python3
"""Lot 67: deterministic offline HTTP + HTTPS test server.

  lot67_web_server.py PKI_DIR HTTP_PORT HTTPS_PORT [BIND]

PKI_DIR holds server_chain.pem / server_key.pem from lot67_gen_pki.py (a
throw-away test CA). TLS is pinned to TLS 1.2, X25519 and the two
AES128-GCM-SHA256 ECDHE suites the Mohhdy client offers. Routes:
  /hello        text/plain, Content-Length
  /chunked      chunked body in three chunks
  /page.html    a small HTML page (rendered by /browser)
  /redirect     302 -> /page.html
  /loop         302 -> /loop (redirect limit test)
  /big          200 KiB close-delimited body (truncation test)
  /html/?q=Q    Lot 69: a DuckDuckGo-html-like result page (3 results, the
                first title echoes the decoded query, redirect links uddg=)
  /block/?q=Q   Lot 69: a bot check page (no result)
  /form.html    Lot 71: a GET search form (text, hidden, submit) and a
                POST form; /echo answers both (method, query, body)
  /latin1.html  Lot 71: an ISO-8859-1 page with accents and entities
  /long.html    Lot 71: a long page (1500 paragraphs, about 120 KiB)
  /searx/search?q=Q[&format=json]  Lot 71: SearXNG-like results
  /lot72/images.html  Lot 72: a page with PNG, GIF (animated), JPEG
                (baseline, progressive), a missing image with alt text and
                a favicon link; the image bytes are the unit test fixtures
                (tests/unit/userspace/imgdec*_samples.h), /lot72/img/NAME
  /favicon.ico  Lot 72: the .ico fixture (DIB entries)
  /lot73/anim.html    Lot 73: an animated GIF (red, green, blue frames,
                      50 cs, loop forever) and a two-frame GIF played twice,
                      /lot73/img/NAME (tests/unit/userspace/imgdec_anim_samples.h)
  /lot73/pic.html     Lot 73: picture / srcset choice and a WebP image
  /lot73/etag.txt     Lot 73: ETag + no-cache, 304 on If-None-Match
  /lot73/fresh.txt    Lot 73: Cache-Control max-age=300
  /lot72/cp1251.html  Lot 72: a windows-1251 page (charset in the header)
                with a GET form whose field holds Cyrillic text: the
                browser must send it back in windows-1251 (/echo)
  /lot72/greek.html   Lot 72: an ISO-8859-7 page (charset in a meta tag)
  /lot87/page.html    Lot 87: a page with two linked stylesheets (one
                      for print, not fetched) and a <style> @import; the
                      sheets hide the banner and the side note
  /lot87/main.css, /lot87/base.css, /lot87/print.css  the sheets ("CSS name")
  /lot87/wall.html    Lot 87: an enablejs script wall with a noscript link
  /lot87/basic.html   Lot 87: the plain fallback page
  /lot87/blocked      Lot 87: 403 with a block notice
  /lot88/scope.html   Lot 88: @scope (limit, implicit root, :scope), all
  /lot88/props.html   Lot 88: background-color, list-style, font-size,
                      text-indent, letter-spacing in the reader sheet
  /lot89/scope.html   Lot 89: @scope start and end lists, &:first-child,
                      :scope:last-child
  /lot89/stray1.html  Lot 89: the same in one write (read together by the
                      guest, which must drop the connection)
  /lot89/props.html   Lot 89: calc(), min(), clamp() and var() anywhere in
                      a reader length
  /lot89/vars.html    Lot 89: custom properties set per element (a class,
                      a style attribute, an @scope block) and inherited
  /kastray/N          Lot 89: a keep-alive answer and an unsolicited 404 in
                      the same write (the client must drop the connection)
  /lot89/stray.html   Lot 89: a page followed by an unsolicited second
                      response on the same keep-alive connection (the
                      server bug that exposed the NE2000 ring stall)
  /lot90/bg.html      Lot 90: background shorthand with a gradient,
                      list-style with an image, calc()/rem/clamp() font sizes
  /lot90/props.html   Lot 90: @property and declaration-time values
  /lot90/scope.html   Lot 90: a seven-selector @scope list, root proximity
  /lot91/bg.html      Lot 91: radial gradients with explicit radii,
                      gradians, background-clip and background-origin
  /lot91/props.html   Lot 91: @property syntaxes with alternatives and
                      lists, calc() type checking
  /lot92/bg.html      Lot 92: linear-gradient angles in radians, a
                      registered angle computed by mod()
  /lot92/props.html   Lot 92: registered math values computed (calc,
                      round(), a computed initial value), sin() (Lot 93:
                      computed)
  /lot93/math.html    Lot 93: registered values computed with atan2(),
                      acos(), hypot(), pow(), pi, sqrt(), log(), exp();
                      tan(90deg) kept
  /lot94/grad.html    Lot 94: linear angles that are not quarter turns
                      (radians as whole degrees), a corner, conic-gradient,
                      a registered angle of 45deg, a refused conic stop
  /lot95/props.html   Lot 95: @property with eight alternatives, the Lot 95
                      types, a 31-byte name; plain dimensions, viewport
                      units, a list, a mix, a transform list computed
  /lot96/grad.html    Lot 96: repeating gradients, radians written to 1/100
                      degree (a radian conic "from"), a conic stop with
                      decimals, a period of 0 (Lot 97: passed on), a
                      registered <image> with a period of 0
  /lot97/anim.html    Lot 97: @keyframes and a transition of registered
                      properties at the reader clock (web-css time N), a
                      registered length in em inherited as a length, an
                      !important value kept, @starting-style without a
                      custom property, a dropped @keyframes name
  /lot98/anim.html    Lot 98: animation and transition longhands, @keyframes
                      inside @scope, animation-composition: add, a
                      transition between hsl() colours, ex and ch from the
                      engine font
  /lot99/anim.html    Lot 99: hsl() painted with turn and grad hues, the
                      generated 0% and 100% keyframes composed with add,
                      animation-timeline: none (idle), an hsl() value of a
                      registered colour read through var()
  /lot100/color.html  Lot 100: hwb(), color-mix() with a translucent result,
                      a CSS Color 4 name, a name in the background
                      shorthand, a keyframes colour and an @starting-style
                      colour transition
  /lot101/space.html  Lot 101: lab(), oklch() and color() painted,
                      currentcolor in color-mix(), a keyframes colour on
                      the named scroll timeline of the root, a view
                      timeline left idle
  /lot102/range.html  Lot 102: none components (a missing red carried
                      in color-mix()), scroll() and scroll(root) with
                      animation-range, a named timeline hidden by
                      timeline-scope, view() (active since Lot 104)
  /lot103/gamut.html  Lot 103: out-of-sRGB colours gamut-mapped (CSS
                      Color 4), color-mix() in oklch, lch and hsl with a
                      hue method and missing components, a keyframes
                      colour from a gamut-mapped display-p3 green
  /lot104/view.html   Lot 104: view timelines fed by the layout geometry
                      (view(), a named view timeline with insets, entry,
                      exit, contain and cover ranges, px offsets,
                      view(diagonal) invalid)
  /lot105/scroll.html Lot 105: a box scroller as a scroll and a view
                      timeline source (scroll(nearest), a named scroll
                      timeline, view() inside the box, a hidden box),
                      scroll(root) at the GUI scroll position, a
                      field whose value survives the restyle
  /lot106/body.html   Lot 106: a named view timeline of the body (its own
                      geometry record), html's view timeline inactive,
                      keyframes colours in Oklab (a color() frame) and
                      in sRGB (legacy frames)
  /lot107/box.html    Lot 107: a box scroller 10em high at a 10 px font
                      size and one with max-height: 5em (scroll(nearest)
                      inside), view() with the auto insets from the root's
                      scroll-padding, the body's own animated colour, a
                      legacy pair past the end (cubic-bezier overshoot)
  /lot108/x.html      Lot 108: a box scroller along x (overflow-x: auto,
                      width) read by scroll(nearest inline), one with
                      max-width and min-height read by a named x
                      timeline, relative colours (rgb() and hsl() from
                      an origin, in keyframes too)
  /lot109/box.html    Lot 109: box scrollers sized in ex, lh and a
                      percentage inside clamp() (against a box scroller
                      parent), relative lab(), lch(), hwb() and color(),
                      an out-of-gamut origin kept unclamped
  /lot110/body.html   Lot 110: the body as a box scroller of its own
                      (html overflow hidden, body 50% of html's 400px),
                      read by scroll(nearest), a named timeline and
                      view(); opacity, animated and transitioned
  /lot111/box.html    Lot 111: the body box scroller 50% of an html
                      height given as max(20lh, min(10%, 40px)) with
                      html's line-height 20px (Lot 112: the body's
                      normal); opacity from calc(),
                      var() and revert-layer seen in the report; a
                      relative colour whose origin has a missing red
                      mixed with another colour
Every request is logged on stdout ("REQ <scheme> <path>")."""
import html, http.server, os, re, socketserver, ssl, sys, threading, time, urllib.parse

_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _c_arrays(path):
    """byte arrays of a generated C header: name -> bytes"""
    out = {}
    try:
        text = open(path).read()
    except OSError:
        return out
    for m in re.finditer(r"static const unsigned char (\w+)\[\d+\] = \{(.*?)\};", text, re.S):
        out[m.group(1)] = bytes(int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", m.group(2)))
    return out


_IMG = {}
for _h in ("imgdec_samples.h", "imgdec_gif_samples.h", "imgdec_anim_samples.h", "imgdec_webp_samples.h"):
    _IMG.update(_c_arrays(os.path.join(_ROOT, "tests", "unit", "userspace", _h)))
LOT72_FILES = {
    "mire.png": ("img_mire_png", "image/png"),
    "mire444.jpg": ("img_mire444_jpg", "image/jpeg"),
    "mire-prog.jpg": ("img_mire_prog_jpg", "image/jpeg"),
    "anim.gif": ("gif_anim", "image/gif"),
    "big.gif": ("gif_big", "image/gif"),
    "fav.ico": ("gif_ico_bmp", "image/x-icon"),
}
LOT72_PAGE = ("<!doctype html><html><head><meta charset=\"utf-8\"><title>Images Lot 72</title>"
              "<link rel=\"icon\" href=\"/lot72/img/fav.ico\"></head><body>"
              "<h1>Images dans le navigateur</h1>"
              "<p>PNG <img src=\"img/mire.png\" width=\"144\" height=\"96\" alt=\"mire png\"> "
              "GIF <img src=\"/lot72/img/anim.gif\" alt=\"gif\"></p>"
              "<p>JPEG <img src=\"img/mire444.jpg\" width=\"96\"> progressif "
              "<img data-src=\"img/mire-prog.jpg\" src=\"data:image/gif;base64,R0lGODlh\" width=\"96\"></p>"
              "<p><img src=\"img/big.gif\" alt=\"grande image\"></p>"
              "<p>absente : <img src=\"img/absente.png\" alt=\"image absente\"></p>"
              "<p>FIN-IMAGES</p></body></html>")

# Lot 73: an animated GIF page (32x24, red / green / blue frames of
# 50 cs, looping forever; scripts/gen_gif_anim_fixtures.py)
LOT73_FILES = {
    "anim3.gif": ("gif_anim_page", "image/gif"),
    "twice.gif": ("gif_anim_twice", "image/gif"),
    "pal4.webp": ("webp_pal4", "image/webp"),
}
# Lot 73 (round 2): picture / srcset choice (never.gif must never be
# asked for) and a WebP lossless image
LOT73_PIC = ("<!doctype html><html><head><title>Picture Lot 73</title></head><body>"
             "<p><picture><source srcset=\"img/never.gif\" type=\"image/avif\">"
             "<source srcset=\"img/anim3.gif\" type=\"image/gif\"><img src=\"img/never.gif\" alt=\"pic\"></picture> "
             "<img srcset=\"img/twice.gif 1x, img/never.gif 2x\" src=\"img/never.gif\" alt=\"set\"> "
             "<img src=\"img/pal4.webp\" alt=\"webp\"></p><p>FIN-PIC</p></body></html>")
LOT73_PAGE = ("<!doctype html><html><head><meta charset=\"utf-8\"><title>Animation Lot 73</title></head><body>"
              "<h1>GIF anime</h1>"
              "<p><img src=\"img/anim3.gif\" alt=\"anim\"> <img src=\"img/twice.gif\" alt=\"twice\"></p>"
              "<p>FIN-ANIM</p></body></html>")

PAGE = (b"<!doctype html><html><head><title>Mohhdy offline test page</title></head>"
        b"<body><h1>Hello from the Lot 67 test server</h1>"
        b"<p id=\"proof\">fetched over the network by Mohhdy</p>"
        b"<ul><li>chunked</li><li>redirect</li><li>tls</li></ul></body></html>\n")


# Lot 90: reader pages (tests/scripts/test_qemu_lot90.py)
_LOT90_NEST_NEAR = "<div>" * 8
_LOT90_NEST_END = "</div>" * 8
LOT90_PAGES = {
    # background shorthand with a gradient, list-style with an image,
    # font lengths in px (calc with em, rem, a long clamp())
    "/lot90/bg.html": (
        "<!doctype html><html style=\"font-size: 20px\"><head><title>Lot 90 backgrounds</title><style>"
        "#bg90 { background: #102030 linear-gradient(to right, #ff0000, #0000ff) center / cover no-repeat }\n"
        "#ls90 { list-style: square url(dot90.png) inside }\n"
        ".par90 { font-size: 16px }\n"
        "#em90 { font-size: calc(1.5em + 2px) }\n"
        "#rem90 { font-size: 2rem }\n"
        "#long90 { font-size: clamp(12.000px, calc(0.5000rem + 0.2500em + 1.5000px + 2.0000px), 40.000px) }\n"
        "</style></head><body><h1>Fonds</h1>"
        "<div id=\"bg90\"><p>bgkeep90</p></div>"
        "<ul id=\"ls90\"><li>lskeep90</li></ul>"
        "<div class=\"par90\"><p id=\"em90\">emkeep90</p></div>"
        "<p id=\"rem90\">remkeep90</p>"
        "<p id=\"long90\">longkeep90</p>"
        "<p>fin90b</p></body></html>"),
    # @property: a registered length that does not inherit, a refused
    # initial-value, a custom property computed where it is declared
    "/lot90/props.html": (
        "<!doctype html><html style=\"font-size: 20px\"><head><title>Lot 90 @property</title><style>"
        "@property --sz90 { syntax: '<length>'; inherits: false; initial-value: 15px }\n"
        "@property --bad90 { syntax: '<length>'; inherits: false; initial-value: 2em }\n"
        ":root { --base90: 10px; --dbl90: calc(var(--base90) * 2) }\n"
        ".in90 { --base90: 30px }\n"
        "#root90, #decl90 { font-size: var(--dbl90) }\n"
        ".hold90 { --sz90: 30px }\n"
        "#reg90 { font-size: var(--sz90) }\n"
        "#wrong90 { --sz90: red; font-size: var(--dbl90); text-indent: var(--sz90) }\n"
        "</style></head><body><h1>Proprietes</h1>"
        "<p id=\"root90\">proot90</p>"
        "<div class=\"in90\"><p id=\"decl90\">pdecl90</p></div>"
        "<div class=\"hold90\"><p id=\"reg90\">preg90</p></div>"
        "<p id=\"wrong90\">pwrong90</p>"
        "<p>fin90p</p></body></html>"),
    # @scope: a start list of seven selectors (six kept) and two roots,
    # nine and eleven generations up (the nearer wins)
    "/lot90/scope.html": (
        "<!doctype html><html><head><title>Lot 90 @scope</title><style>"
        "@scope (.s1, .s2, .s3, .s4, .s5, .s6, .s7) { p { display: none } }\n"
        "@scope (.near90) { p { color: #00aa00 } }\n"
        "@scope (.far90) { p { color: #aa0000 } }\n"
        "</style></head><body><h1>Portee</h1>"
        "<div class=\"s6\"><p>sixhide90</p></div>"
        "<div class=\"s7\"><p>sevenkeep90</p></div>"
        "<div class=\"far90\"><div><div class=\"near90\">" + _LOT90_NEST_NEAR +
        "<p id=\"prox90\">proxkeep90</p>" + _LOT90_NEST_END + "</div></div></div>"
        "<p>fin90s</p></body></html>"),
}


# Lot 91: reader pages (tests/scripts/test_qemu_lot91.py)
LOT91_PAGES = {
    # explicit radial radii, a gradian angle, the box keywords of the
    # background shorthand and the longhands; two refused values
    "/lot91/bg.html": (
        "<!doctype html><html><head><title>Lot 91 backgrounds</title><style>"
        "#rad91 { background: radial-gradient(circle 40px at center, #ff0000, #0000ff) no-repeat }\n"
        "#ell91 { background-image: radial-gradient(ELLIPSE 30px 20% at left top, #00ff00, #000000) }\n"
        "#grad91 { background-image: linear-gradient(100grad, #ff0000, #0000ff) }\n"
        "#box91 { background: #eeeeee content-box padding-box }\n"
        "#one91 { background: #dddddd border-box }\n"
        "#clip91 { background-color: #ddeeff; background-clip: content-box; background-origin: border-box }\n"
        "#badr91 { background-color: #123456; background-image: radial-gradient(circle 10%, #ff0000, #0000ff) }\n"
        "#badc91 { background-color: #654321; background-clip: text }\n"
        "</style></head><body><h1>Fonds 91</h1>"
        "<div id=\"rad91\"><p>radkeep91</p></div>"
        "<div id=\"ell91\"><p>ellkeep91</p></div>"
        "<div id=\"grad91\"><p>gradkeep91</p></div>"
        "<div id=\"box91\"><p>boxkeep91</p></div>"
        "<div id=\"one91\"><p>onekeep91</p></div>"
        "<div id=\"clip91\"><p>clipkeep91</p></div>"
        "<div id=\"badr91\"><p>badrkeep91</p></div>"
        "<div id=\"badc91\"><p>badckeep91</p></div>"
        "<p>fin91b</p></body></html>"),
    # @property: an alternative syntax (Lot 90 refused the rule), a
    # list, nine alternatives (refused; Lot 95 converted it from five), a calc() whose type is not a
    # <length> (Lot 90 took it) and one that is
    "/lot91/props.html": (
        "<!doctype html><html><head><title>Lot 91 @property</title><style>"
        "@property --w91 { syntax: 'auto | <length>'; inherits: false; initial-value: 11px }\n"
        "@property --l91 { syntax: '<length>#'; inherits: true; initial-value: 1px, 2px }\n"
        # Lot 95 (converted): nine alternatives (five are read since Lot 95)
        "@property --five91 { syntax: 'a | b | c | d | e | f | g | h | i'; inherits: false; initial-value: a }\n"
        "@property --len91 { syntax: '<length>'; inherits: false; initial-value: 13px }\n"
        "#alt91 { --w91: 24px; font-size: var(--w91) }\n"
        "#altbad91 { --w91: red; font-size: var(--w91) }\n"
        "#calcbad91 { --len91: calc(10px + 5%); font-size: var(--len91) }\n"
        "#calcok91 { --len91: calc(2px * 3 + 4px); font-size: var(--len91) }\n"
        "</style></head><body><h1>Proprietes 91</h1>"
        "<p id=\"alt91\">altkeep91</p>"
        "<p id=\"altbad91\">altbadkeep91</p>"
        "<p id=\"calcbad91\">calcbadkeep91</p>"
        "<p id=\"calcok91\">calcokkeep91</p>"
        "<p>fin91p</p></body></html>"),
}


# Lot 92: reader pages (tests/scripts/test_qemu_lot92.py)
LOT92_PAGES = {
    # radian angles (two quarter turns kept as whole degrees, 1rad
    # refused; Lot 94: written as 57deg; Lot 96: 57.3deg), a registered <angle> computed by mod() feeds the gradient,
    # the same value unregistered keeps its text and is refused
    "/lot92/bg.html": (
        "<!doctype html><html><head><title>Lot 92 backgrounds</title><style>"
        "#rad92 { background-image: linear-gradient(1.5708rad, #ff0000, #0000ff) }\n"
        "#radn92 { background: linear-gradient(-3.1416RAD, #00ff00, #000000) no-repeat }\n"
        "#radbad92 { background-color: #123456; background-image: linear-gradient(1rad, #ff0000, #0000ff) }\n"
        "@property --a92 { syntax: '<angle>'; inherits: false; initial-value: 0deg }\n"
        "#ang92 { --a92: mod(450deg, 360deg); background-image: linear-gradient(var(--a92), #ff0000, #0000ff) }\n"
        "#angu92 { --u92: mod(450deg, 360deg); background-color: #654321; background-image: linear-gradient(var(--u92), #ff0000, #0000ff) }\n"
        "</style></head><body><h1>Fonds 92</h1>"
        "<div id=\"rad92\"><p>radkeep92</p></div>"
        "<div id=\"radn92\"><p>radnkeep92</p></div>"
        "<div id=\"radbad92\"><p>radbadkeep92</p></div>"
        "<div id=\"ang92\"><p>angkeep92</p></div>"
        "<div id=\"angu92\"><p>angukeep92</p></div>"
        "<p>fin92b</p></body></html>"),
    # registered <length> values computed: a calc() radius, a round()
    # font size, a computed initial value (1in / 8 = 12px) inherited;
    # sin() was typed and kept in Lot 92; Lot 93 computes it (5px)
    "/lot92/props.html": (
        "<!doctype html><html><head><title>Lot 92 math</title><style>"
        "@property --r92 { syntax: '<length>'; inherits: false; initial-value: 0px }\n"
        "@property --s92 { syntax: '<length>'; inherits: true; initial-value: calc(1in / 8) }\n"
        "@property --n92 { syntax: '<integer>'; inherits: false; initial-value: 0 }\n"
        "#circ92 { --r92: calc(20px * 2); background-image: radial-gradient(circle var(--r92), #ff0000, #0000ff) }\n"
        "#ucirc92 { --u92: calc(20px * 2); background-color: #224466; background-image: radial-gradient(circle var(--u92), #ff0000, #0000ff) }\n"
        "#size92 { --s92: round(up, 21px, 4px); font-size: var(--s92) }\n"
        "#init92 { font-size: var(--s92) }\n"
        "#trig92 { --s92: calc(sin(30deg) * 10px); font-size: var(--s92) }\n"
        "</style></head><body><h1>Maths 92</h1>"
        "<div id=\"circ92\"><p>circkeep92</p></div>"
        "<div id=\"ucirc92\"><p>ucirckeep92</p></div>"
        "<p id=\"size92\">sizekeep92</p>"
        "<p id=\"init92\">initkeep92</p>"
        "<p id=\"trig92\">trigkeep92</p>"
        "<p>fin92p</p></body></html>"),
}


# Lot 93: reader page (tests/scripts/test_qemu_lot93.py)
LOT93_PAGES = {
    # registered <angle> values computed by atan2() and acos() feed the
    # gradient (90deg, 180deg); the computed initial value atan2(1, 1) is
    # 45deg, which the engine did not draw (the colour stayed; Lot 94: it
    # is drawn); the same
    # atan2() unregistered keeps its text and is refused. A registered
    # <length> computed by hypot() is a 50px radius; pow(), pi with
    # round(), the initial sqrt() and log() with exp() give font sizes;
    # tan(90deg) is infinite and kept, so font-size does not take it
    "/lot93/math.html": (
        "<!doctype html><html><head><title>Lot 93 math</title><style>"
        "@property --a93 { syntax: '<angle>'; inherits: false; initial-value: atan2(1, 1) }\n"
        "@property --r93 { syntax: '<length>'; inherits: false; initial-value: 0px }\n"
        "@property --s93 { syntax: '<length>'; inherits: true; initial-value: calc(sqrt(144) * 1px) }\n"
        "#ang93 { --a93: atan2(1, 0); background-image: linear-gradient(var(--a93), #ff0000, #0000ff) }\n"
        "#acos93 { --a93: acos(-1); background: linear-gradient(var(--a93), #00ff00, #000000) no-repeat }\n"
        "#init93 { background-color: #123456; background-image: linear-gradient(var(--a93), #ff0000, #0000ff) }\n"
        "#uang93 { --u93: atan2(1, 0); background-color: #654321; background-image: linear-gradient(var(--u93), #ff0000, #0000ff) }\n"
        "#rad93 { --r93: hypot(30px, 40px); background-image: radial-gradient(circle var(--r93), #ff0000, #0000ff) }\n"
        "#pow93 { --s93: calc(pow(2, 4) * 1px); font-size: var(--s93) }\n"
        "#pi93 { --s93: round(calc(pi * 5px), 1px); font-size: var(--s93) }\n"
        "#sqrt93 { font-size: var(--s93) }\n"
        "#tan93 { --s93: calc(tan(90deg) * 1px); font-size: var(--s93) }\n"
        "#log93 { --s93: calc(log(8, 2) * exp(0) * 7px); font-size: var(--s93) }\n"
        "</style></head><body><h1>Maths 93</h1>"
        "<div id=\"ang93\"><p>angkeep93</p></div>"
        "<div id=\"acos93\"><p>acoskeep93</p></div>"
        "<div id=\"init93\"><p>initkeep93</p></div>"
        "<div id=\"uang93\"><p>uangkeep93</p></div>"
        "<div id=\"rad93\"><p>radkeep93</p></div>"
        "<p id=\"pow93\">powkeep93</p>"
        "<p id=\"pi93\">pikeep93</p>"
        "<p id=\"sqrt93\">sqrtkeep93</p>"
        "<p id=\"tan93\">tankeep93</p>"
        "<p id=\"log93\">logkeep93</p>"
        "<p>fin93</p></body></html>"),
}


# Lot 94: reader page (tests/scripts/test_qemu_lot94.py)
LOT94_PAGES = {
    # 0.7854rad is written as 45deg; a corner and a conic gradient keep
    # their words; a registered angle computed to 45deg is drawn now; a
    # conic stop past 360deg refuses the gradient (the colour stays)
    "/lot94/grad.html": (
        "<!doctype html><html><head><title>Lot 94 gradients</title><style>"
        "@property --a94 { syntax: '<angle>'; inherits: false; initial-value: 0deg }\n"
        "#lin94 { background-image: linear-gradient(0.7854rad, #ff0000, #0000ff) }\n"
        "#cor94 { background: linear-gradient(TO Bottom   left, #00ff00, #000000) }\n"
        "#con94 { background-image: conic-gradient(from 30deg at 25% 75%, #ff0000, #0000ff 180deg, #00ff00) }\n"
        "#reg94 { --a94: calc(30deg + 15deg); background-image: linear-gradient(var(--a94), #ff0000, #0000ff) }\n"
        "#bad94 { background-color: #123456; background-image: conic-gradient(#ff0000 400deg, #0000ff) }\n"
        "#deg94 { background: linear-gradient(-30.5DEG, #ff0000 10%, #0000ff) }\n"
        "</style></head><body><h1>Gradients 94</h1>"
        "<div id=\"lin94\"><p>linkeep94</p></div>"
        "<div id=\"cor94\"><p>corkeep94</p></div>"
        "<div id=\"con94\"><p>conkeep94</p></div>"
        "<div id=\"reg94\"><p>regkeep94</p></div>"
        "<div id=\"bad94\"><p>badkeep94</p></div>"
        "<div id=\"deg94\"><p>degkeep94</p></div>"
        "<p>fin94</p></body></html>"),
}


# Lot 95: reader page (tests/scripts/test_qemu_lot95.py)
LOT95_PAGES = {
    # @property with up to eight alternatives and the Lot 95 types, nine
    # alternatives refused, a 31-byte name, more than eight registrations;
    # registered values computed: an initial 0.125in (12px), 2.5vw at the
    # 640 x 480 reader viewport (16px), a one-item <angle># list (100grad
    # -> 90deg), a length-percentage mix (calc(8% + 96px), indent 97.28px
    # as the reader resolved that text before), a transform list and a
    # resolution (counted: simplified 5)
    "/lot95/props.html": (
        "<!doctype html><html><head><title>Lot 95 @property</title><style>"
        "@property --l95 { syntax: '<length> | <transform-list>'; inherits: true; initial-value: 0.125in }\n"
        "@property --e95 { syntax: 'a | b | c | d | e | f | g | <length>'; inherits: false; initial-value: 1pc }\n"
        "@property --nine95 { syntax: 'a | b | c | d | e | f | g | h | i'; inherits: false; initial-value: a }\n"
        "@property --a95 { syntax: '<angle>#'; inherits: false; initial-value: 0.25turn }\n"
        "@property --m95 { syntax: '<length-percentage>'; inherits: false; initial-value: 0px }\n"
        "@property --t95 { syntax: '<transform-list>'; inherits: false; initial-value: rotate(0) }\n"
        "@property --r95 { syntax: '<resolution>'; inherits: false; initial-value: 1x }\n"
        "@property --i95 { syntax: '<image>'; inherits: false; initial-value: linear-gradient(#ff0000, #0000ff) }\n"
        "@property --s95 { syntax: '<string> | <url>'; inherits: false; initial-value: 'x' }\n"
        "@property --abcdefghijklmnopqrstuvwxyz095 { syntax: '<length>'; inherits: false; initial-value: 0.25in }\n"
        "#in95 { font-size: var(--l95) }\n"
        "#vw95 { --l95: 2.5vw; font-size: var(--l95) }\n"
        "#pc95 { font-size: var(--e95) }\n"
        "#ang95 { --a95: 100grad; background-image: linear-gradient(var(--a95), #ff0000, #0000ff) }\n"
        "#mix95 { --m95: calc(1in + 10% - 2%); text-indent: var(--m95) }\n"
        "#t95 { --t95: translate(1in) rotate(0) }\n"
        "#r95 { --r95: 96dpi }\n"
        "#img95 { background-image: var(--i95) }\n"
        "#long95 { font-size: var(--abcdefghijklmnopqrstuvwxyz095) }\n"
        "</style></head><body><h1>Props 95</h1>"
        "<p id=\"in95\">inkeep95</p>"
        "<div id=\"vwbox95\"><p id=\"vw95\">vwkeep95</p></div>"
        "<p id=\"pc95\">pckeep95</p>"
        "<div id=\"ang95\"><p>angkeep95</p></div>"
        "<p id=\"mix95\">mixkeep95</p>"
        "<p id=\"t95\">tkeep95</p>"
        "<p id=\"r95\">rkeep95</p>"
        "<div id=\"img95\"><p>imgkeep95</p></div>"
        "<p id=\"long95\">longkeep95</p>"
        "<p>fin95</p></body></html>"),
}


# Lot 96: reader page (tests/scripts/test_qemu_lot96.py)
LOT96_PAGES = {
    # repeating gradients (1rad written as 57.3deg, a radian conic "from",
    # a 45.5deg stop), a period of 0 (Lot 97: passed on with the colour;
    # Lot 96 refused it), a registered <image> with a period of 0 (Lot 97:
    # its own value), a conic gradient with stops in hundredths of a degree
    "/lot96/grad.html": (
        "<!doctype html><html><head><title>Lot 96 gradients</title><style>"
        "@property --i96 { syntax: '<image>'; inherits: false; initial-value: linear-gradient(#ff0000, #0000ff) }\n"
        "#rl96 { background-image: repeating-linear-gradient(1rad, #ff0000, #0000ff 20%) }\n"
        "#rc96 { background: Repeating-Conic-Gradient(from 0.5RAD at 25% 75%, #ff0000, #0000ff 45.5deg) }\n"
        "#rr96 { background-image: repeating-radial-gradient(circle 10px, #00ff00, #000000 50%) }\n"
        "#flat96 { background-color: #123456; background-image: repeating-linear-gradient(#ff0000 50%, #0000ff 50%) }\n"
        "#img96 { --i96: repeating-linear-gradient(#ff0000 10%, #0000ff 10%); background-image: var(--i96) }\n"
        "#deg96 { background-image: conic-gradient(#ff0000 0.25deg, #0000ff 359.75deg) }\n"
        "</style></head><body><h1>Gradients 96</h1>"
        "<div id=\"rl96\"><p>rlkeep96</p></div>"
        "<div id=\"rc96\"><p>rckeep96</p></div>"
        "<div id=\"rr96\"><p>rrkeep96</p></div>"
        "<div id=\"flat96\"><p>flatkeep96</p></div>"
        "<div id=\"img96\"><p>imgkeep96</p></div>"
        "<div id=\"deg96\"><p>degkeep96</p></div>"
        "<p>fin96</p></body></html>"),
}


# Lot 97: reader page (tests/scripts/test_qemu_lot97.py); the guest sets
# the reader clock first (web-css time N)
LOT97_PAGES = {
    "/lot97/anim.html": (
        "<!doctype html><html><head><title>Lot 97 animations</title><style>"
        "@property --c97 { syntax: '<color>'; inherits: true; initial-value: black }\n"
        "@property --w97 { syntax: '<length>'; inherits: true; initial-value: 0px }\n"
        "@property --t97 { syntax: '<color>'; inherits: false; initial-value: black }\n"
        "@keyframes k97 { from { --c97: rgb(0, 0, 0) } to { --c97: rgb(200, 100, 0) } }\n"
        "@keyframes 'q97' { from { --c97: rgb(0, 0, 0) } to { --c97: rgb(0, 200, 0) } }\n"
        "@keyframes a.b { to { --c97: red } }\n"
        "#a97 { color: var(--c97); animation: k97 1000ms linear }\n"
        "#q97 { color: var(--c97); animation: q97 1000ms steps(2) }\n"
        "#i97 { --c97: rgb(1, 2, 3) !important; color: var(--c97); animation: k97 1000ms linear }\n"
        "#f97 { font-size: 20px; --w97: 2em } #f97 p { font-size: 10px } #f97 span { font-size: var(--w97) }\n"
        "#t97 { --t97: rgb(0, 0, 255); background-color: var(--t97); transition: --t97 1000ms linear }\n"
        "@starting-style { #t97 { --t97: rgb(0, 0, 55) } #s97 { color: #ff0000 } }\n"
        "</style></head><body><h1>Animations 97</h1>"
        "<div id=\"a97\"><p>akeep97</p></div>"
        "<div id=\"q97\"><p>qkeep97</p></div>"
        "<div id=\"i97\"><p>ikeep97</p></div>"
        "<div id=\"f97\"><p>fkeep97 <span id=\"sp97\">spkeep97</span></p></div>"
        "<div id=\"t97\"><p>tkeep97</p></div>"
        "<div id=\"s97\"><p>skeep97</p></div>"
        "<p>fin97</p></body></html>"),
}


# Lot 98: reader page (tests/scripts/test_qemu_lot98.py); the guest sets
# the reader clock first (web-css time N)
LOT98_PAGES = {
    "/lot98/anim.html": (
        "<!doctype html><html><head><title>Lot 98 longhands</title><style>"
        "@property --c98 { syntax: '<color>'; inherits: true; initial-value: black }\n"
        "@property --w98 { syntax: '<length>'; inherits: true; initial-value: 0px }\n"
        "@property --t98 { syntax: '<color>'; inherits: false; initial-value: black }\n"
        "@scope (#a98) { @keyframes k98 { from { --c98: rgb(0, 0, 0) } to { --c98: rgb(200, 100, 0) } } }\n"
        "@scope (#a98) { @property --x98 { syntax: '<length>'; inherits: false; initial-value: 0px } }\n"
        "#a98 { color: var(--c98); animation-name: k98; animation-duration: 1000ms; animation-timing-function: linear }\n"
        "#b98 { --c98: rgb(0, 0, 100); color: var(--c98); animation: k98 1000ms linear; animation-composition: add }\n"
        "#h98 { --t98: hsl(240, 100%, 50%); background-color: var(--t98); transition-property: --t98;"
        " transition-duration: 1000ms; transition-timing-function: linear }\n"
        "@starting-style { #h98 { --t98: hsl(0 100% 50%) } }\n"
        "#f98 { font-size: 16px; --w98: calc(2ex + 1ch) } #f98 span { font-size: var(--w98) }\n"
        "</style></head><body><h1>Longhands 98</h1>"
        "<div id=\"a98\"><p>akeep98</p></div>"
        "<div id=\"b98\"><p>bkeep98</p></div>"
        "<div id=\"h98\"><p>hkeep98</p></div>"
        "<div id=\"f98\"><p>fkeep98 <span id=\"sp98\">spkeep98</span></p></div>"
        "<p>fin98</p></body></html>"),
}


# Lot 99: reader page (tests/scripts/test_qemu_lot99.py); the guest sets
# the reader clock first (web-css time N)
LOT99_PAGES = {
    "/lot99/anim.html": (
        "<!doctype html><html><head><title>Lot 99 composition</title><style>"
        "@property --w99 { syntax: '<length>'; inherits: true; initial-value: 0px }\n"
        "@property --c99 { syntax: '<color>'; inherits: false; initial-value: black }\n"
        "@property --h99 { syntax: '<color>'; inherits: false; initial-value: black }\n"
        "@keyframes k99 { to { --w99: 20px } }\n"
        "@keyframes m99 { from { --c99: rgb(0, 0, 0) } to { --c99: rgb(200, 0, 0) } }\n"
        "#c99 { color: hsl(0.5turn 100% 50%) }\n"
        "#g99 { background: hsl(200grad 100% 25%) }\n"
        "#a99 { --w99: 10px; animation: k99 1000ms linear; animation-composition: add }\n"
        "#a99 span { font-size: var(--w99) }\n"
        "#n99 { --c99: rgb(0, 0, 200); color: var(--c99); animation: m99 1000ms linear; animation-timeline: none }\n"
        "#h99 { --h99: hsl(0.25turn 100% 50%); background-color: var(--h99) }\n"
        "</style></head><body><h1>Composition 99</h1>"
        "<div id=\"c99\"><p>ckeep99</p></div>"
        "<div id=\"g99\"><p>gkeep99</p></div>"
        "<div id=\"a99\"><p>akeep99 <span id=\"sp99\">spkeep99</span></p></div>"
        "<div id=\"n99\"><p>nkeep99</p></div>"
        "<div id=\"h99\"><p>hkeep99</p></div>"
        "<p>fin99</p></body></html>"),
}


# Lot 100: reader page (tests/scripts/test_qemu_lot100.py); the guest sets
# the reader clock first (web-css time N)
LOT100_PAGES = {
    "/lot100/color.html": (
        "<!doctype html><html><head><title>Lot 100 colours</title><style>"
        "@keyframes k100 { to { color: blue } }\n"
        "#c100 { color: hwb(120 30% 20%) }\n"
        "#m100 { background-color: color-mix(in srgb, red 20%, blue 20%) }\n"
        "#n100 { color: RebeccaPurple }\n"
        "#g100 { background: darkorange }\n"
        "#k100 { color: red; animation: k100 1000ms linear }\n"
        "#t100 { color: lime; transition: color 1s linear }\n"
        "@starting-style { #t100 { color: red } }\n"
        "</style></head><body><h1>Colours 100</h1>"
        "<div id=\"c100\"><p>ckeep100</p></div>"
        "<div id=\"m100\"><p>mkeep100</p></div>"
        "<div id=\"n100\"><p>nkeep100</p></div>"
        "<div id=\"g100\"><p>gkeep100</p></div>"
        "<div id=\"k100\"><p>kkeep100</p></div>"
        "<div id=\"t100\"><p>tkeep100</p></div>"
        "<p>fin100</p></body></html>"),
}


# Lot 101: reader page (tests/scripts/test_qemu_lot101.py); the guest sets
# the reader scroll position first (web-css scroll N)
LOT101_PAGES = {
    "/lot101/space.html": (
        "<!doctype html><html><head><title>Lot 101 spaces</title><style>"
        "@keyframes k101 { from { color: #000000 } to { color: #ffffff } }\n"
        "html { scroll-timeline: --page101 }\n"
        "#l101 { color: lab(50 0 0) }\n"
        "#o101 { background-color: oklch(0.5 0 0) }\n"
        "#a101 { color: color(a98-rgb 0.5 0.5 0.5) }\n"
        "#u101 { color: red; background-color: color-mix(in srgb, currentcolor 25%, blue) }\n"
        "#s101 { animation: k101 1000ms linear; animation-timeline: --page101 }\n"
        "#v101 { view-timeline: --v101; animation: k101 1000ms linear; animation-timeline: --v101 }\n"
        "</style></head><body><h1>Spaces 101</h1>"
        "<div id=\"l101\"><p>lkeep101</p></div>"
        "<div id=\"o101\"><p>okeep101</p></div>"
        "<div id=\"a101\"><p>akeep101</p></div>"
        "<div id=\"u101\"><p>ukeep101</p></div>"
        "<div id=\"s101\"><p>skeep101</p></div>"
        "<div id=\"v101\"><p>vkeep101</p></div>"
        "<p>fin101</p></body></html>"),
}


# Lot 102: reader page (tests/scripts/test_qemu_lot102.py); the guest sets
# the reader scroll position first (web-css scroll N)
LOT102_PAGES = {
    "/lot102/range.html": (
        "<!doctype html><html><head><title>Lot 102 ranges</title><style>"
        "@keyframes k102 { from { color: #000000 } to { color: #ffffff } }\n"
        "html { scroll-timeline: --page102 }\n"
        "body { timeline-scope: --page102 }\n"
        "#n102 { color: rgb(255 none 0) }\n"
        "#m102 { background-color: color-mix(in srgb, rgb(none 0 0), rgb(200 0 0)) }\n"
        "#s102 { animation: k102 1000ms linear; animation-timeline: scroll() }\n"
        "#r102 { animation: k102 1000ms linear; animation-timeline: scroll(root); animation-range: 20% 60% }\n"
        "#q102 { animation: k102 1000ms linear; animation-timeline: --page102 }\n"
        "#v102 { animation: k102 1000ms linear; animation-timeline: view() }\n"
        "</style></head><body><h1>Ranges 102</h1>"
        "<div id=\"n102\"><p>nkeep102</p></div>"
        "<div id=\"m102\"><p>mkeep102</p></div>"
        "<div id=\"s102\"><p>skeep102</p></div>"
        "<div id=\"r102\"><p>rkeep102</p></div>"
        "<div id=\"q102\"><p>qkeep102</p></div>"
        "<div id=\"v102\"><p>vkeep102</p></div>"
        "<p>fin102</p></body></html>"),
}


# Lot 103: reader page (tests/scripts/test_qemu_lot103.py)
LOT103_PAGES = {
    "/lot103/gamut.html": (
        "<!doctype html><html><head><title>Lot 103 gamut</title><style>"
        "@keyframes k103 { from { color: color(display-p3 0 1 0) } to { color: #000000 } }\n"
        "#g103 { color: color(display-p3 1 0 0) }\n"
        "#o103 { background-color: oklch(0.7 0.4 30) }\n"
        "#m103 { color: color-mix(in oklch, red, blue) }\n"
        "#l103 { color: color-mix(in hsl longer hue, red, blue) }\n"
        "#n103 { background-color: color-mix(in lch, lch(50 40 none), lch(70 60 240)) }\n"
        "#h103 { color: color-mix(in hsl, hsl(none 50% 50%), hsl(120 100% 50%)) }\n"
        "#b103 { color: color-mix(in srgb longer hue, red, blue) }\n"
        "#a103 { animation: k103 1000ms linear }\n"
        "</style></head><body><h1>Gamut 103</h1>"
        "<div id=\"g103\"><p>gkeep103</p></div>"
        "<div id=\"o103\"><p>okeep103</p></div>"
        "<div id=\"m103\"><p>mkeep103</p></div>"
        "<div id=\"l103\"><p>lkeep103</p></div>"
        "<div id=\"n103\"><p>nkeep103</p></div>"
        "<div id=\"h103\"><p>hkeep103</p></div>"
        "<div id=\"b103\"><p>bkeep103</p></div>"
        "<div id=\"a103\"><p>akeep103</p></div>"
        "<p>fin103</p></body></html>"),
}


# Lot 104: reader page with view timelines (tests/scripts/test_qemu_lot104.py)
LOT104_FILL = "".join("<p>line104 %d</p>" % i for i in range(12))
LOT104_PAGES = {
    "/lot104/view.html": (
        "<!doctype html><html><head><title>Lot 104 view</title><style>"
        "@keyframes k104 { from { color: #000000 } to { color: #ffffff } }\n"
        "#a104 { animation: k104 1000ms linear; animation-timeline: view() }\n"
        "#e104 { animation: k104 1000ms linear; animation-timeline: view(); animation-range: entry 0% exit 0% }\n"
        "#n104 { view-timeline-name: --v104; view-timeline-axis: block; view-timeline-inset: 0px 100px;"
        " animation: k104 1000ms linear; animation-timeline: --v104; animation-range: contain }\n"
        "#l104 { animation: k104 1000ms linear; animation-timeline: view(); animation-range: cover 0px cover 200px }\n"
        "#d104 { animation: k104 1000ms linear; animation-timeline: view(diagonal) }\n"
        "</style></head><body><h1>View 104</h1>"
        "<div id=\"a104\">akeep104</div>"
        + LOT104_FILL +
        "<div id=\"e104\">ekeep104</div>"
        + LOT104_FILL +
        "<div id=\"n104\">nkeep104</div>"
        + LOT104_FILL +
        "<div id=\"l104\">lkeep104</div>"
        "<div id=\"d104\">dkeep104</div>"
        + LOT104_FILL +
        "<p>fin104</p></body></html>"),
}


# Lot 105: reader page with a box scroller (tests/scripts/test_qemu_lot105.py)
LOT105_BOX = "".join("<p>box105 %d</p>" % i for i in range(8))
LOT105_FILL = "".join("<p>line105 %d</p>" % i for i in range(24))
LOT105_PAGES = {
    "/lot105/scroll.html": (
        "<!doctype html><html><head><title>Lot 105 scroll</title><style>"
        "@keyframes k105 { from { color: #000000 } to { color: #ffffff } }\n"
        "#o105 { overflow-y: auto; height: 120px; scroll-timeline: --s105 }\n"
        "#i105 { animation: k105 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#j105 { animation: k105 1000ms linear; animation-timeline: --s105; animation-range: 0px 100px }\n"
        "#v105 { animation: k105 1000ms linear; animation-timeline: view() }\n"
        "#h105 { overflow: hidden; height: 40px }\n"
        "#c105 { animation: k105 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#r105 { animation: k105 1000ms linear; animation-timeline: scroll(root) }\n"
        "</style></head><body><main>"
        "<div id=\"o105\"><p id=\"i105\">ikeep105</p><p id=\"j105\">jkeep105</p>"
        + LOT105_BOX +
        "<p id=\"v105\">vkeep105</p>"
        + LOT105_BOX +
        "</div>"
        "<div id=\"h105\"><p id=\"c105\">ckeep105</p><p>hidden105</p><p>hidden105</p></div>"
        "<p id=\"r105\">rkeep105</p>"
        "<form action=\"/echo\"><input name=\"q105\" value=\"\"></form>"
        + LOT105_FILL +
        "<p>fin105</p></main></body></html>"),
}


# Lot 106: reader page with the body as a view timeline subject
# (tests/scripts/test_qemu_lot106.py)
LOT106_FILL = "".join("<p>line106 %d</p>" % i for i in range(30))
LOT106_PAGES = {
    "/lot106/body.html": (
        "<!doctype html><html><head><title>Lot 106 body</title><style>"
        "@keyframes k106 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes c106 { from { color: color(srgb 1 0 0) } to { color: blue } }\n"
        "@keyframes s106 { from { color: red } to { color: blue } }\n"
        "html { view-timeline: --h106 }\n"
        "body { view-timeline: --b106 }\n"
        "#b106 { animation: k106 1000ms linear; animation-timeline: --b106 }\n"
        "#h106 { animation: k106 1000ms linear; animation-timeline: --h106 }\n"
        "#o106 { animation: c106 1000ms linear }\n"
        "#s106 { animation: s106 1000ms linear }\n"
        "</style></head><body><h1>Body 106</h1>"
        "<div id=\"b106\">bkeep106</div>"
        "<div id=\"h106\">hkeep106</div>"
        "<div id=\"o106\">okeep106</div>"
        "<div id=\"s106\">skeep106</div>"
        + LOT106_FILL +
        "<p>fin106</p></body></html>"),
}


# Lot 107: reader page with relative heights, max-height, scroll-padding
# insets and the body's own style (tests/scripts/test_qemu_lot107.py)
LOT107_BOX = "".join("<p>box107 %d</p>" % i for i in range(8))
LOT107_FILL = "".join("<p>line107 %d</p>" % i for i in range(12))
LOT107_PAGES = {
    "/lot107/box.html": (
        "<!doctype html><html><head><title>Lot 107 box</title><style>"
        "@keyframes k107 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes e107 { from { color: transparent } to { color: palegoldenrod } }\n"
        "html { scroll-padding-block: 100px 50px }\n"
        "body { animation: k107 1000ms linear; font-size: 20px }\n"
        "#o107 { overflow-y: auto; height: 10em; font-size: 10px }\n"
        "#i107 { animation: k107 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#m107 { overflow: auto; max-height: 5em }\n"
        "#n107 { animation: k107 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#v107 { animation: k107 1000ms linear; animation-timeline: view() }\n"
        "#e107 { animation: e107 1000ms cubic-bezier(0.5, 1.5, 0.5, 1.5) }\n"
        "</style></head><body><main><h1>Box 107</h1>"
        "<div id=\"o107\"><p id=\"i107\">ikeep107</p>" + LOT107_BOX + "</div>"
        "<div id=\"m107\"><p id=\"n107\">nkeep107</p>" + LOT107_BOX + "</div>"
        + "".join("<p>line107 %d</p>" % i for i in range(24)) +  # one section (< 120 nodes)
        "<p id=\"v107\">vkeep107</p>"
        "<p id=\"e107\">ekeep107</p>"
        + LOT107_FILL +
        "<p>fin107</p></main></body></html>"),
}


# Lot 108: reader page with box scrollers along x, min-height and relative
# colours (tests/scripts/test_qemu_lot108.py)
LOT108_WIDE = "aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee ffffffffff gggggggggg"
LOT108_FILL = "".join("<p>line108 %d</p>" % i for i in range(12))
LOT108_PAGES = {
    "/lot108/x.html": (
        "<!doctype html><html><head><title>Lot 108 x</title><style>"
        "@keyframes k108 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes c108 { from { color: rgb(from red r g b) } to { color: rgb(from red b g r) } }\n"
        "#o108 { overflow-x: auto; width: 300px }\n"
        "#i108 { white-space: nowrap; animation: k108 1000ms linear; animation-timeline: scroll(nearest inline) }\n"
        "#m108 { overflow: auto; max-width: 15em; height: 2em; min-height: 5em; scroll-timeline: --x108 x }\n"
        "#n108 { white-space: nowrap; animation: k108 1000ms linear; animation-timeline: --x108 }\n"
        "#r108 { color: rgb(from #336699 r g calc(b - 16)) }\n"
        "#h108 { color: hsl(from rgb(from red b g r) calc(h - 120) s calc(l - 10)) }\n"
        "#c108 { animation: c108 1000ms linear }\n"
        "#v108 { animation: k108 1000ms linear; animation-timeline: view(inline) }\n"
        "</style></head><body><main><h1>X 108</h1>"
        "<div id=\"o108\"><p id=\"i108\">ikeep108 " + LOT108_WIDE + "</p></div>"
        "<div id=\"m108\"><p id=\"n108\">nkeep108 " + LOT108_WIDE + "</p><p id=\"v108\">m108 a</p><p>m108 b</p></div>"
        "<p id=\"r108\">rkeep108</p>"
        "<p id=\"h108\">hkeep108</p>"
        "<p id=\"c108\">ckeep108</p>"
        + LOT108_FILL +
        "<p>fin108</p></main></body></html>"),
}


# Lot 109: reader page with box scrollers sized in ex / lh / a percentage
# in clamp() and relative lab/lch/hwb/color() (tests/scripts/test_qemu_lot109.py)
LOT109_FILL = "".join("<p>line109 %d</p>" % i for i in range(12))
LOT109_PAGES = {
    "/lot109/box.html": (
        "<!doctype html><html><head><title>Lot 109 box</title><style>"
        "@keyframes k109 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes c109 { from { color: lab(from #000000 l a b) } to { color: lch(from #ffffff l c h) } }\n"
        "#o109 { overflow: auto; height: 20ex }\n"
        "#i109 { animation: k109 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#p109 { overflow: auto; height: 12lh; scroll-timeline: --p109 }\n"
        "#q109 { overflow: auto; height: clamp(20%, calc(50% + 2ch), 90%) }\n"
        "#s109 { animation: k109 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#t109 { animation: k109 1000ms linear; animation-timeline: --p109 }\n"
        "#l109 { color: lab(from #336699 l a b) }\n"
        "#h109 { color: lch(from #336699 l c calc(h + 180)) }\n"
        "#w109 { color: hwb(from #808080 h calc(w + 20) b) }\n"
        "#x109 { color: color(from red display-p3 r g b) }\n"
        "#u109 { color: rgb(from color(display-p3 1 0 0) calc(r - 40) g b) }\n"
        "#c109 { animation: c109 1000ms linear }\n"
        "</style></head><body><main><h1>Box 109</h1>"
        "<div id=\"o109\"><p id=\"i109\">ikeep109</p>" + LOT109_FILL + "</div>"
        "<div id=\"p109\"><div id=\"q109\"><p id=\"s109\">skeep109</p>" + LOT109_FILL + "</div>"
        "<p id=\"t109\">tkeep109</p>" + LOT109_FILL + "</div>"
        "<p id=\"l109\">lkeep109</p>"
        "<p id=\"h109\">hkeep109</p>"
        "<p id=\"w109\">wkeep109</p>"
        "<p id=\"x109\">xkeep109</p>"
        "<p id=\"u109\">ukeep109</p>"
        "<p id=\"c109\">ckeep109</p>"
        "<p>fin109</p></main></body></html>"),
}


# Lot 110: reader page whose body is a box scroller (html overflow hidden),
# opacity animated and transitioned (tests/scripts/test_qemu_lot110.py)
LOT110_FILL = "".join("<p>line110 %d</p>" % i for i in range(12))
LOT110_PAGES = {
    "/lot110/body.html": (
        "<!doctype html><html><head><title>Lot 110 body</title><style>"
        "@keyframes k110 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes f110 { from { opacity: 0 } to { opacity: 100% } }\n"
        "html { overflow: hidden; height: 400px }\n"
        "body { overflow: auto; height: 50%; margin: 0; scroll-timeline: --b110 }\n"
        "#i110 { animation: k110 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#n110 { animation: k110 1000ms linear; animation-timeline: --b110 }\n"
        "#v110 { animation: k110 1000ms linear; animation-timeline: view() }\n"
        "#o110 { opacity: 0.5 }\n"
        "#a110 { animation: f110 1000ms linear }\n"
        "#t110 { opacity: 0.8; transition: opacity 1s linear }\n"
        "@starting-style { #t110 { opacity: 0 } }\n"
        "</style></head><body><h1>Body 110</h1>"
        "<p id=\"i110\">ikeep110</p><p id=\"n110\">nkeep110</p>" + LOT110_FILL +
        "<p id=\"v110\">vkeep110</p>" + LOT110_FILL +
        "<p id=\"o110\">okeep110</p><p id=\"a110\">akeep110</p><p id=\"t110\">tkeep110</p>"
        "<p>fin110</p></body></html>"),
}


# Lot 111: the Lot 110 page with html's height an expression (lh against
# html's line-height, a mixed min() nested in max()), opacity values from
# calc(), var() and revert-layer, a relative colour with a missing origin
# component (tests/scripts/test_qemu_lot111.py). Lot 112: the body's
# line-height normal keeps the Lot 110 geometry now that html's 20px
# reaches the engine (the report's node lines end with "lh normal")
LOT111_FILL = "".join("<p>line111 %d</p>" % i for i in range(12))
LOT111_PAGES = {
    "/lot111/box.html": (
        "<!doctype html><html><head><title>Lot 111 box</title><style>"
        "@keyframes k111 { from { color: #000000 } to { color: #ffffff } }\n"
        "html { overflow: hidden; line-height: 20px; height: max(20lh, min(10%, 40px)) }\n"
        "body { overflow: auto; height: 50%; margin: 0; scroll-timeline: --b111; --a: 40%; line-height: normal }\n"
        "#i111 { animation: k111 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#n111 { animation: k111 1000ms linear; animation-timeline: --b111 }\n"
        "#v111 { animation: k111 1000ms linear; animation-timeline: view() }\n"
        "#o111 { opacity: calc(0.25 + 0.5) }\n"
        "#a111 { opacity: var(--a) }\n"
        "@layer l111 { #t111 { opacity: 0.2 } }\n"
        "#t111 { opacity: 0.9; opacity: revert-layer; color: color-mix(in srgb, rgb(from rgb(none 0 0) r g b), "
        "rgb(200 0 0)) }\n"
        "</style></head><body><h1>Body 111</h1>"
        "<p id=\"i111\">ikeep111</p><p id=\"n111\">nkeep111</p>" + LOT111_FILL +
        "<p id=\"v111\">vkeep111</p>" + LOT111_FILL +
        "<p id=\"o111\">okeep111</p><p id=\"a111\">akeep111</p><p id=\"t111\">tkeep111</p>"
        "<p>fin111</p></body></html>"),
}


# Lot 112: line-height reaches the engine (whole px within 10..40): the
# body's calc(100% + 4px) is 20px on each line, so the body's content and
# its scroll range grow; html's height is calc(26rlh + 10px) with html's
# line-height 15px (400px), so the body's height: 50% is 200px; rlh,
# revert-layer and var() unset on line-height, var() in opacity and color
# keyframes
# (tests/scripts/test_qemu_lot112.py)
LOT112_FILL = "".join("<p>line112 %d</p>" % i for i in range(12))
LOT112_FILL9 = "".join("<p>line112 %d</p>" % i for i in range(9))
LOT112_PAGES = {
    "/lot112/lh.html": (
        "<!doctype html><html><head><title>Lot 112 lh</title><style>"
        "@keyframes k112 { from { color: #000000 } to { color: #ffffff } }\n"
        "@keyframes o112 { from { opacity: var(--a) } to { opacity: calc(var(--a) * 3) } }\n"
        "@keyframes c112 { from { color: var(--c) } to { color: #ffffff } }\n"
        "html { overflow: hidden; line-height: 15px; height: calc(26rlh + 10px) }\n"
        "body { overflow: auto; height: 50%; margin: 0; scroll-timeline: --b112; "
        "line-height: calc(100% + 4px) }\n"
        "#i112 { animation: k112 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#n112 { animation: k112 1000ms linear; animation-timeline: --b112 }\n"
        "#r112 { line-height: 2rlh; animation: k112 1000ms linear; animation-timeline: view() }\n"
        "#u112 { line-height: 3; line-height: var(--u112) }\n"
        "@layer l112 { #t112 { line-height: 18px } }\n"
        "#t112 { line-height: 3; line-height: revert-layer }\n"
        "#k112 { --a: 0.2; --c: #ff0000; animation: o112 1000ms linear, c112 1000ms linear }\n"
        "@property --m112 { syntax: '<color>'; inherits: false; initial-value: #000000 }\n"
        "@keyframes m112 { from { --m112: var(--c112) } to { --m112: #ffffff } }\n"
        "#g112 { font-size: 18px; color: #0000ff }\n"
        "#f112 { font-size: 2ex; color: #00ff00; color: var(--bad112) }\n"
        "#e112 { font-size: 3ch }\n"
        "#h112 { font-size: calc(1lh + 2px) }\n"
        "#m112 { --c112: #00ff00; color: var(--m112); animation: m112 1000ms linear }\n"
        "</style></head><body><h1>Body 112</h1>"
        "<p id=\"i112\">ikeep112</p><p id=\"n112\">nkeep112</p>" + LOT112_FILL +
        "<p id=\"r112\">rkeep112</p>" + LOT112_FILL9 +
        "<p id=\"g112\">gkeep112 <span id=\"f112\">fkeep112</span> <span id=\"e112\">ekeep112</span></p>"
        "<p id=\"h112\">hkeep112</p><p id=\"m112\">mkeep112</p>" +
        "<p id=\"u112\">ukeep112</p><p id=\"t112\">tkeep112</p><p id=\"k112\">kkeep112</p>"
        "<p>fin112</p></body></html>"),
}


# Lot 113 (US-031): a page whose content comes from its inline scripts (the
# JavaScript subset of the page pass, web-js on): DOM edits, document.write,
# DOMContentLoaded, a timer, a regex, JSON, and a script that throws (the
# next one still runs); with web-js off the page is the static one
# (tests/scripts/test_qemu_lot113.py)
LOT113_PAGES = {
    "/lot113/js.html": (
        "<!doctype html><html><head><title>Lot 113 js</title></head><body>"
        "<h1 id=\"h\">static113</h1><noscript><p>nojs113</p></noscript>"
        "<ul id=\"list\"></ul><p id=\"w\">wait113</p>"
        "<script>\n"
        "var items = ['alpha113', 'beta113', 'gamma113'];\n"
        "var ul = document.getElementById('list');\n"
        "items.forEach(function (s, i) { var li = document.createElement('li'); li.textContent = (i + 1) + '. ' + s; ul.appendChild(li); });\n"
        "document.getElementById('h').textContent = 'dynamic113 ' + [1, 2, 3].map(x => x * x).join('+');\n"
        "document.write('<p id=\"dw\">written113 ' + JSON.stringify({n: 42}) + '</p>');\n"
        "console.log('log113', items.length);\n"
        "</script>"
        "<script>\n"
        "document.addEventListener('DOMContentLoaded', function () {\n"
        "  document.getElementById('w').textContent = 'ready113 ' + document.querySelectorAll('#list li').length; });\n"
        "setTimeout(function () { var p = document.createElement('p');\n"
        "  p.textContent = 'timer113 ' + /(\\d+)-(\\d+)/.exec('10-20')[2]; document.body.appendChild(p); }, 10);\n"
        "missing113();\n"
        "</script>"
        "<p>fin113</p></body></html>"),
}


# Lot 114 (US-031): a page whose scripts use the Lot 114 parts of the page
# pass: an external script (src=) and a deferred one, a missing one
# (onerror), fetch() of JSON, an XMLHttpRequest POST (echo114), an async
# function reading a layout value, a cross-origin fetch the guest refuses,
# and click, key and input listeners reached after load through
# "web-js click|key|input" (tests/scripts/test_qemu_lot114.py)
# Lot 115 (US-031): layout values from the renderer: a box with padding and
# border, a flex row of two fixed-width items, read by the page script
# (tests/scripts/test_qemu_lot115.py); /lot115/compat/NAME.html serves the
# compatibility fixture tests/fixtures/lot115/NAME.html
LOT115_FILES = {
    "/lot115/layout.html": ("text/html; charset=utf-8",
        "<!doctype html><html><head><title>Lot 115 layout</title><style>"
        "#b { width: 200px; height: 50px; padding: 10px; border: 2px solid #c00 }"
        " .row { display: flex; justify-content: flex-start } .row div { width: 100px; height: 20px }</style></head><body>"
        "<div id=\"b\">box115</div><div class=\"row\"><div id=\"r1\">r1</div><div id=\"r2\">r2</div></div>"
        "<p id=\"o\">layout115 wait</p><script>\n"
        "var b = document.getElementById('b'), r2 = document.getElementById('r2');\n"
        "document.getElementById('o').textContent = 'layout115 ' + b.offsetWidth + 'x' + b.offsetHeight +\n"
        "  ' c' + b.clientWidth + ' r2 ' + (r2.offsetLeft - b.offsetLeft) + ' ' + r2.offsetWidth;\n"
        "</script><p>fin115</p></body></html>"),
    # Lot 115: Symbol, the iterator protocol, private members, UTF-16
    # strings, WeakMap, WeakRef, Reflect and Proxy in a page script (node prints
    # the same line for the script)
    "/lot115/lang.html": ("text/html; charset=utf-8",
        "<!doctype html><html><head><title>Lot 115 lang</title></head><body>"
        "<p id=\"o\">lang115 wait</p><script>\n"
        "class Store { #items = []; static #made = 0; constructor() { Store.#made++ }\n"
        "  add(x) { this.#items.push(x); return this } *[Symbol.iterator]() { yield* this.#items }\n"
        "  static made() { return Store.#made } static is(o) { return #items in o } }\n"
        "var st = new Store().add('a').add('b'); var parts = [...st];\n"
        "var word = 'caf\\u00e9 \\u{1F600}';\n"
        "var tag = Symbol('t'); var o = {}; o[tag] = 1;\n"
        "document.getElementById('o').textContent = 'lang115 ' + parts.join('') + ' ' + Store.made() + ' ' +\n"
        "  Store.is(st) + ' u16 ' + word.length + ' ' + word.charCodeAt(5).toString(16) + ' sym ' +\n"
        "  Object.keys(o).length + ' ' + typeof tag;\n"
        "var wm = new WeakMap([[st, 'w']]), wr = new WeakRef(st);\n"
        "document.getElementById('o').textContent += ' weak ' + wm.get(st) + ' ' + (wr.deref() === st) + ' ' +\n"
        "  Reflect.ownKeys(o).length + ' ' + Reflect.defineProperty(Object.freeze({}), 'x', { value: 1 }) +\n"
        "  ' px ' + new Proxy({}, { get: function (t, k) { return k.length } }).abcd;\n"
        "async function* feed() { yield 'x'; await null; yield* ['y'] }\n"
        "(async function () { var s = ''; for await (var v of feed()) s += v;\n"
        "  document.getElementById('o').textContent += ' ag ' + s })();\n"
        "</script><p>end115</p></body></html>"),
}

LOT114_FILES = {
    "/lot114/app.html": ("text/html; charset=utf-8",
        "<!doctype html><html><head><title>Lot 114 js</title>"
        "<script src=\"lib114.js\"></script><script src=\"late114.js\" defer></script></head><body>"
        "<h1 id=\"h\">static114</h1><p id=\"c\">count114 0</p><button id=\"inc\">plus114</button>"
        "<ul id=\"l\"></ul><p id=\"x\">xhr114 wait</p><p id=\"k\">keys114 none</p><p id=\"a\">async114 wait</p><p id=\"u\">api114 wait</p><p id=\"hs\">hist114 wait</p>"
        "<input id=\"q\" value=\"\">"
        "<form id=\"f114\" action=\"never114\"><input name=\"who\" id=\"who\"><button>send114</button></form>"
        "<script src=\"missing114.js\" onerror=\"document.getElementById('h').setAttribute('data-e', '1')\"></script>"
        "<script>\n"
        "document.getElementById('h').textContent = 'ext114 ' + Lib114.twice(21);\n"
        "var n = 0;\n"
        "document.getElementById('inc').addEventListener('click', function () {\n"
        "  n++; document.getElementById('c').textContent = 'count114 ' + n; });\n"
        "fetch('data114.json').then(r => r.json()).then(d => d.items.forEach(i => {\n"
        "  var li = document.createElement('li'); li.textContent = 'item114 ' + i; document.getElementById('l').appendChild(li); }));\n"
        "var x = new XMLHttpRequest(); x.open('POST', 'echo114'); x.setRequestHeader('Content-Type', 'text/plain');\n"
        "x.onload = function () { document.getElementById('x').textContent = 'xhr114 ' + x.status + ' ' + x.responseText; };\n"
        "x.send('ping');\n"
        "(async function () { await null; var w = document.getElementById('inc').offsetWidth;\n"
        "  document.getElementById('a').textContent = 'async114 ' + w; })();\n"
        "document.addEventListener('keydown', function (e) { document.getElementById('k').textContent = 'keys114 ' + e.key; });\n"
        "document.getElementById('q').addEventListener('input', function (e) {\n"
        "  document.getElementById('k').textContent = 'input114 ' + e.target.value; });\n"
        "fetch('http://example.com/').catch(e => console.log('cors114', e.message));\n"
        "var u114 = new URL('data114.json?x=1#h', location.href); localStorage.setItem('k114', u114.search);\n"
        "fetch('echo114', {method: 'POST', body: new URLSearchParams({q: 'a b', n: u114.searchParams.get('x')})})\n"
        "  .then(r => r.text()).then(t => { document.getElementById('u').textContent = 'api114 ' + localStorage.getItem('k114') + ' ' +\n"
        "    (t.indexOf(' application/x-www-form-urlencoded') > 0) + ' ' + t.split(' ').pop(); });\n"
        "history.replaceState({s: 1}, '', 'app.html?h=1');\n"
        "document.getElementById('hs').textContent = 'hist114 ' + history.length + ' ' + location.search + ' ' + structuredClone(history.state).s;\n"
        "var who = document.getElementById('who');\n"
        "who.addEventListener('input', function () { document.getElementById('k').textContent = 'who114 ' + who.value; });\n"
        "document.getElementById('f114').addEventListener('submit', function (e) {\n"
        "  e.preventDefault(); document.getElementById('k').textContent = 'sent114 ' + who.value; });\n"
        "</script><p>fin114</p></body></html>"),
    "/lot114/lib114.js": ("text/javascript", "var Lib114 = { twice: function (x) { return 2 * x; } };\n"),
    "/lot114/late114.js": ("text/javascript",
        "var p = document.createElement('p'); p.textContent = 'defer114 ' + document.readyState;\n"
        "document.body.appendChild(p);\n"),
    "/lot114/data114.json": ("application/json", "{\"items\": [1, 2, 3]}"),
}


# Lot 116: line-height as the engine reads it now (a number inherited as
# a number, px with hundredths, past the old 40 px), cap and the root's
# rcap, a mixed max() of five arguments and var() unset on a box height
# (tests/scripts/test_qemu_lot116.py)
LOT116_FILL = "".join("<p>line116 %d</p>" % i for i in range(10))
LOT116_FILL6 = "".join("<p>line116 %d</p>" % i for i in range(6))
LOT116_PAGES = {
    "/lot116/lh.html": (
        "<!doctype html><html><head><title>Lot 116 lh</title><style>"
        "@keyframes k116 { from { color: #000000 } to { color: #ffffff } }\n"
        "html { overflow: hidden; line-height: 15px; height: calc(26rlh + 10px) }\n"
        "body { overflow: auto; height: 50%; margin: 0; scroll-timeline: --b116; line-height: 1.25 }\n"
        "#i116 { animation: k116 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "#n116 { animation: k116 1000ms linear; animation-timeline: --b116 }\n"
        "#r116 { animation: k116 1000ms linear; animation-timeline: view() }\n"
        "#b116 { font-size: 24px }\n"
        "#q116 { line-height: 20.5px }\n"
        "#w116 { line-height: 45px }\n"
        "#c116 { line-height: 4cap }\n"
        "#e116 { font-size: 2rcap }\n"
        "#d116 { overflow: auto; height: max(5% + 10px, 10%, 2% + 30px, 1rlh + 25px, 25% - 5px) }\n"
        "#v116 { overflow: auto; height: 30px; height: var(--x116) }\n"
        "#dd116, #vv116 { animation: k116 1000ms linear; animation-timeline: scroll(nearest) }\n"
        "</style></head><body><h1>Body 116</h1>"
        "<p id=\"i116\">ikeep116</p><p id=\"n116\">nkeep116</p>"
        "<p id=\"b116\">bkeep116</p><p id=\"q116\">qkeep116<br>qline116</p><p id=\"w116\">wkeep116</p>"
        "<p id=\"c116\">ckeep116</p><p id=\"e116\">ekeep116</p>"
        "<div id=\"d116\"><p id=\"dd116\">dkeep116</p></div><div id=\"v116\"><p id=\"vv116\">vkeep116</p></div>" + LOT116_FILL +
        "<p id=\"r116\">rkeep116</p>" + LOT116_FILL6 +
        "<p>fin116</p></body></html>"),
}


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def _ka_log(self):
        # Lot 72: client port per request (keep-alive reuse shows one port)
        print(f"KA port={self.client_address[1]} path={self.path}", flush=True)

    def do_GET(self):
        if self.path.startswith("/lot157/"):
            self._lot157(self.path, urllib.parse.urlsplit(self.path).query)
            return
        if self.path.startswith("/lot158/"):
            self._lot158(self.path, urllib.parse.urlsplit(self.path).query)
            return
        if self.path.startswith("/ka/"):
            self._ka_log()
            self._send(200, ("keep-alive answer %s\n" % self.path[4:]).encode(), "text/plain")
            return
        if self.path.startswith("/kastray/"):
            # Lot 89: an answer and a second one nobody asked for, in one
            # write so the client reads both together; the client must not
            # reuse this connection (its next request would read the 404)
            self._ka_log()
            body = ("keep-alive answer %s\n" % self.path[9:]).encode()
            stray = b"HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found"
            head = ("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n\r\n" % len(body)).encode()
            self.wfile.write(head + body + stray)
            self.wfile.flush()
            return
        if self.path.startswith("/kaclose/"):
            # answers then closes: the client must open a new connection
            self._ka_log()
            body = b"closing\n"
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)
            self.close_connection = True
            return
        scheme = "https" if isinstance(self.connection, ssl.SSLSocket) else "http"
        print(f"REQ {scheme} {self.path} host={self.headers.get('Host')}", flush=True)
        p = self.path
        if self._lot71(p, b""):
            return
        if p.startswith("/html/?") or p.startswith("/block/?"):
            q = urllib.parse.parse_qs(urllib.parse.urlsplit(p).query).get("q", [""])[0]
            print(f"SEARCH q={q!r}", flush=True)
            if p.startswith("/block/"):
                body = ('<html><body><div class="anomaly-modal__title">Unfortunately, bots use DuckDuckGo too.'
                        '</div></body></html>')
            else:
                host = self.headers.get("Host", "10.0.2.2")
                items = [("Result for " + q, "http://%s/page.html" % host, "The offline Lot 67 page, opened by search-open."),
                         ("Mohhdy & the web", "https://example.org/mohhdy?a=1&b=2", "Second result with an <b>escaped</b> &amp; snippet."),
                         ("Third result", "https://example.net/", "Third snippet.")]
                rows = []
                for t, u, sn in items:
                    href = "//duckduckgo.com/l/?uddg=" + urllib.parse.quote(u, safe="") + "&amp;rut=0123"
                    rows.append('<div class="result results_links web-result"><h2 class="result__title">'
                                '<a rel="nofollow" class="result__a" href="%s">%s</a></h2>'
                                '<a class="result__snippet" href="%s">%s</a></div>' % (href, html.escape(t), href, sn))
                body = ('<html><head><title>%s at DuckDuckGo</title></head><body><div id="links">'
                        '<a href="/settings">Settings</a>%s</div></body></html>') % (html.escape(q), "".join(rows))
            self._send(200, body.encode("utf-8"), "text/html; charset=utf-8")
        elif p in ("/gzip", "/deflate", "/biggz"):
            # Lot 69: Content-Encoding the guest must decode
            import gzip as _gz, zlib as _zl
            raw = PAGE if p != "/biggz" else (b"<html><head><title>Big gzip page</title></head><body>" +
                                              b"".join(b"<p>line %d of a big compressed page</p>\n" % i for i in range(20000)) +
                                              b"</body></html>\n")
            enc = "deflate" if p == "/deflate" else "gzip"
            body = _zl.compress(raw) if enc == "deflate" else _gz.compress(raw, mtime=0)
            print(f"ENC {p} raw={len(raw)} wire={len(body)}", flush=True)
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Encoding", enc)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            try:
                self.wfile.write(body)
            except OSError:
                pass   # the client may stop once its buffer is full
        elif p.startswith("/to?") or p.startswith("/to/"):
            # Lot 69: cross-scheme / cross-port redirect (http -> https, google.com -> www style)
            # /to?<url-encoded URL> or /to/<scheme>/<host>/<port>/<path> (typable in QEMU)
            if p.startswith("/to?"):
                loc = urllib.parse.unquote(p[4:])
            else:
                sch, hst, prt, rest = (p[4:].split("/", 3) + ["", "", "", ""])[:4]
                loc = "%s://%s:%s/%s" % (sch, hst, prt, rest)
            self.send_response(301)
            self.send_header("Location", loc)
            self.send_header("Content-Length", "0")
            self.end_headers()
        elif p == "/hello":
            self._send(200, b"hello from lot67\n", "text/plain")
        elif p == "/page.html" or p == "/":
            self._send(200, PAGE, "text/html; charset=utf-8")
        elif p == "/chunked":
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for part in (b"chunk-one ", b"chunk-two ", b"chunk-three\n"):
                self.wfile.write(b"%x\r\n%s\r\n" % (len(part), part))
            self.wfile.write(b"0\r\n\r\n")
        elif p == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/page.html")
            self.send_header("Content-Length", "0")
            self.end_headers()
        elif p == "/loop":
            self.send_response(302)
            self.send_header("Location", "/loop")
            self.send_header("Content-Length", "0")
            self.end_headers()
        elif p == "/big":
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(b"x" * (200 * 1024))
            self.close_connection = True
        else:
            self._send(404, b"not found\n", "text/plain")

    def _read_chunked(self):
        """Lot 154: a request body with Transfer-Encoding: chunked (RFC 9112
        7.1): size lines in hex, chunk data, CRLF, the last chunk 0 and the
        trailer section. Returns (body, chunk sizes) or (None, sizes) when
        the body is cut (the client closed without the last chunk)."""
        parts, sizes = [], []
        while True:
            line = self.rfile.readline(100)
            if not line:
                return None, sizes
            try:
                size = int(line.split(b";")[0].strip(), 16)
            except ValueError:
                return None, sizes
            if size == 0:
                while True:                      # trailer fields, then the empty line
                    t = self.rfile.readline(1000)
                    if not t or t in (b"\r\n", b"\n"):
                        break
                return b"".join(parts), sizes
            data = self.rfile.read(size)
            if len(data) != size or self.rfile.read(2) != b"\r\n":
                return None, sizes
            parts.append(data)
            sizes.append(size)

    def do_POST(self):
        if self.path.startswith("/lot157/"):
            n = int(self.headers.get("Content-Length") or "0")
            body = self.rfile.read(n).decode("utf-8", "replace") if n > 0 else ""
            self._lot157(self.path, body, post=True)
            return
        if "chunked" in (self.headers.get("Transfer-Encoding") or "").lower():
            # Lot 154: a streamed fetch body; the same routes answer it as a
            # whole body (Lot 153's echo153 and unzip153 included)
            t_body = time.monotonic()
            body, sizes = self._read_chunked()
            print(f"POST {self.path} ctype={self.headers.get('Content-Type')} chunked chunks={len(sizes)} "
                  f"bytes={sum(sizes)} max={max(sizes) if sizes else 0} complete={body is not None}", flush=True)
            if self.path.startswith("/lot155/"):
                # Lot 155: how long the guest took to send the whole body
                print(f"TIMING {self.path} bytes={sum(sizes)} secs={time.monotonic() - t_body:.1f}", flush=True)
            if body is None:
                self.close_connection = True
                return
            if self.path.startswith("/lot154/"):
                self._lot154(self.path, body, sizes)
                return
            if self.path == "/lot155/count155":
                # Lot 155: the 3 MiB upload of tests/fixtures/lot155/app.html
                total = 0
                for b in body:
                    total = (total + b) % 65521
                self._send(200, ("count155 %d %d %d" % (len(sizes), len(body), total)).encode(), "text/plain")
                return
        else:
            n = int(self.headers.get("Content-Length", "0") or "0")
            body = self.rfile.read(n) if n > 0 else b""
            print(f"POST {self.path} ctype={self.headers.get('Content-Type')} body={body!r}", flush=True)
        if self.path == "/lot114/echo114":
            # Lot 114: the XMLHttpRequest POST of /lot114/app.html
            self._send(200, ("echo114 %s %s" % (self.headers.get("Content-Type"), body.decode("utf-8", "replace"))).encode(),
                       "text/plain")
            return
        if self.path == "/lot153/echo153":
            # Lot 153: a fetch with a ReadableStream body arrives as one body
            self._send(200, ("echo153 %s %s" % (self.headers.get("Content-Type"), body.decode("utf-8", "replace"))).encode(),
                       "text/plain")
            return
        if self.path == "/lot153/unzip153":
            # Lot 153: the page's CompressionStream('gzip') output, checked
            # with Python's gzip (another implementation)
            import gzip as _gzip
            try:
                plain = _gzip.decompress(body)
            except Exception as exc:  # noqa: BLE001 - report any decode error to the page
                self._send(400, ("bad gzip %s" % exc).encode(), "text/plain")
                return
            self._send(200, ("unzip153 %d %s" % (len(plain), plain[:6].decode("utf-8", "replace"))).encode(), "text/plain")
            return
        if self.path.startswith("/post-redirect"):
            # 303 after a POST: the client follows with a GET
            self.send_response(303)
            self.send_header("Location", "/echo?after=post")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if not self._lot71(self.path, body, post=True):
            self._send(404, b"not found\n", "text/plain")

    def _lot154(self, path, body, sizes):
        """Lot 154 routes for a chunked request body (the page's streamed
        fetch uploads, tests/fixtures/lot154/app.html)."""
        if path == "/lot154/count154":
            total = 0
            for b in body:
                total = (total + b) % 65521
            self._send(200, ("count154 chunked %d %d %d" % (len(sizes), len(body), total)).encode(), "text/plain")
            return
        if path == "/lot154/gunzip154":
            # the page's CompressionStream('gzip') output, checked with
            # Python's gzip (another implementation)
            import gzip as _gzip
            try:
                plain = _gzip.decompress(body)
            except Exception as exc:  # noqa: BLE001 - report any decode error to the page
                self._send(400, ("bad gzip %s" % exc).encode(), "text/plain")
                return
            word = plain.split(b" ", 1)[0].decode("utf-8", "replace")
            self._send(200, ("gunzip154 chunked %d %d %s" % (len(sizes), len(plain), word)).encode(), "text/plain")
            return
        if path == "/lot154/redir307":
            # a 307 asks for the same body again: a browser cannot resend a
            # stream body and fails the fetch
            self.send_response(307)
            self.send_header("Location", "/lot154/count154")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        self._send(404, b"not found\n", "text/plain")

    def _lot87(self, p):
        """Lot 87 routes: external stylesheets and script walls."""
        sheets = {
            "/lot87/main.css": "@import url(base.css);\n.side { display: none }\nh1 { text-decoration: underline }\n",
            "/lot87/base.css": "p.ad { display: none }\nem.k { font-style: italic }\n",
            "/lot87/print.css": "body { display: none }\n",
            # cascade layers: reset is a layer, so its more specific rule
            # loses to the unlayered one; gone.css is never fetched
            "/lot87/layers.css": ("@layer reset, site;\n@import url(reset.css) layer(reset);\n"
                                  "@import url(gone.css) supports(not (display: block));\n"
                                  ".keep87 { display: block }\n"
                                  ".back87 { display: block }\np.back87 { display: revert-layer }\n"
                                  ".ini87 { display: initial }\n"),
            "/lot87/reset.css": "div.keep87 { display: none }\n.gone87 { display: none }\n.back87 { display: none }\n.ini87 { display: none }\n",
            "/lot87/gone.css": "body { display: none }\n",
        }
        if p in sheets:
            print("CSS %s" % p.rsplit("/", 1)[1], flush=True)
            self._send(200, sheets[p].encode("ascii"), "text/css")
            return True
        if p == "/lot87/page.html":
            page = ("<!doctype html><html><head><title>Lot 87 sheets</title>"
                    "<link rel=\"stylesheet\" href=\"main.css\">"
                    "<link rel=\"stylesheet\" href=\"print.css\" media=\"print\">"
                    "<style>@import \"missing.css\";\n.keep { color: #336699 }</style></head><body>"
                    "<h1>Feuilles externes</h1><p class=\"ad\">banner87</p>"
                    "<p class=\"keep\">Texte garde <em class=\"k\">important</em></p>"
                    "<div class=\"side\">sidenote87</div></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot87/layers.html":
            page = ("<!doctype html><html><head><title>Lot 87 layers</title>"
                    "<link rel=\"stylesheet\" href=\"layers.css\"></head><body>"
                    "<h1>Couches</h1><div class=\"keep87\">layerkeep87 visible</div>"
                    "<p class=\"gone87\">layergone87</p><p class=\"back87\">layerback87</p><p class=\"ini87\">layerinitial87</p><p>fin87</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT90_PAGES:
            self._send(200, LOT90_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT91_PAGES:
            self._send(200, LOT91_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT92_PAGES:
            self._send(200, LOT92_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT93_PAGES:
            self._send(200, LOT93_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT94_PAGES:
            self._send(200, LOT94_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT95_PAGES:
            self._send(200, LOT95_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT96_PAGES:
            self._send(200, LOT96_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT97_PAGES:
            self._send(200, LOT97_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT98_PAGES:
            self._send(200, LOT98_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT99_PAGES:
            self._send(200, LOT99_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT100_PAGES:
            self._send(200, LOT100_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT101_PAGES:
            self._send(200, LOT101_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT102_PAGES:
            self._send(200, LOT102_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT103_PAGES:
            self._send(200, LOT103_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT104_PAGES:
            self._send(200, LOT104_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT105_PAGES:
            self._send(200, LOT105_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT106_PAGES:
            self._send(200, LOT106_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT107_PAGES:
            self._send(200, LOT107_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT108_PAGES:
            self._send(200, LOT108_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT109_PAGES:
            self._send(200, LOT109_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT110_PAGES:
            self._send(200, LOT110_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT111_PAGES:
            self._send(200, LOT111_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT112_PAGES:
            self._send(200, LOT112_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT113_PAGES:
            self._send(200, LOT113_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p in LOT115_FILES:
            ct, body = LOT115_FILES[p]
            self._send(200, body.encode("utf-8"), ct)
            return True
        m = re.fullmatch(r"/lot115/compat/([a-z_]+)\.html", p)
        if m:
            # Lot 115: the real-page compatibility fixtures, served as they
            # are in the repository (tests/fixtures/lot115)
            f = os.path.join(_ROOT, "tests", "fixtures", "lot115", m.group(1) + ".html")
            if os.path.isfile(f):
                with open(f, "rb") as fh:
                    self._send(200, fh.read(), "text/html; charset=utf-8")
                return True
        if p == "/lot153/app.html":
            # Lot 153: Request, a stream request body, Compression and
            # DecompressionStream, iterator helpers, ArrayBuffer transfer
            # and abort signals in one page script
            # (tests/fixtures/lot153/app.html, tests/scripts/test_qemu_lot153.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot153", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p == "/lot156/app.html":
            # Lot 156: 200 000 distinct property names with a bounded intern
            # table (tests/fixtures/lot156/app.html, tests/scripts/test_qemu_lot156.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot156", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p in ("/lot156/te.txt", "/lot156/tm.txt"):
            self._send(200, b"target", "text/plain")
            return True
        if p == "/lot156/sri.txt":
            # Lot 156: the body the page checks with fetch(..., {integrity})
            self._send(200, b"alert(1);", "text/plain")
            return True
        if p in ("/lot156/r302", "/lot156/r302e", "/lot156/r302m"):
            # Lot 156: a redirect for fetch(..., {redirect: 'error' / 'manual' / 'follow'});
            # r302e and r302m point at targets nothing else asks for, so the
            # log proves a 'error' / 'manual' fetch never fetched its target
            self.send_response(302)
            self.send_header("Location", {"/lot156/r302": "/lot156/sri.txt", "/lot156/r302e": "/lot156/te.txt",
                                          "/lot156/r302m": "/lot156/tm.txt"}[p])
            self.send_header("Content-Length", "0")
            self.end_headers()
            return True
        if p == "/lot155/app.html":
            # Lot 155: relay ring (3 MiB upload, 240 KiB download), see
            # tests/fixtures/lot155/app.html and tests/scripts/test_qemu_lot155.py
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot155", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p == "/lot155/bulk155":
            data = bytes((i * 7 + i // 256) % 251 for i in range(245760))
            self._send(200, data, "application/octet-stream")
            return True
        if p == "/lot154/app.html":
            # Lot 154: s += piece over 100 000 pieces, a DecompressionStream
            # chain, streamed (chunked) fetch uploads, live typed iterators
            # (tests/fixtures/lot154/app.html, tests/scripts/test_qemu_lot154.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot154", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p == "/lot154/nested.gz":
            # Lot 154: 1 050 000 bytes of text gzipped four times; the page
            # chains four DecompressionStream('gzip')
            import gzip as _gzip
            data = b"mohhdy lot 154 chain\n" * 50000
            for _ in range(4):
                data = _gzip.compress(data, mtime=0)
            self._send(200, data, "application/gzip")
            return True
        if p == "/lot153/data.gz":
            # Lot 153: a gzip file (not a Content-Encoding): the page
            # decompresses it with DecompressionStream('gzip')
            import gzip as _gzip
            self._send(200, _gzip.compress(b"mohhdy lot 153 " * 20, mtime=0), "application/gzip")
            return True
        if p == "/lot152/app.html":
            # Lot 152: Intl zone rule history, generic zone names and
            # public-key SubtleCrypto in one page script
            # (tests/fixtures/lot152/app.html, tests/scripts/test_qemu_lot152.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot152", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p == "/lot151/app.html":
            # Lot 151: streams, Blob.stream, Response.formData, SubtleCrypto
            # and Intl time zones in one page script
            # (tests/fixtures/lot151/app.html, tests/scripts/test_qemu_lot151.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot151", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p == "/lot150/app.html":
            # Lot 150: MutationObserver, typed arrays, TextEncoder, Intl and
            # crypto in one page script (tests/fixtures/lot150/app.html,
            # tests/scripts/test_qemu_lot150.py)
            with open(os.path.join(_ROOT, "tests", "fixtures", "lot150", "app.html"), "rb") as fh:
                self._send(200, fh.read(), "text/html; charset=utf-8")
            return True
        if p in LOT114_FILES:
            ct, body = LOT114_FILES[p]
            self._send(200, body.encode("utf-8"), ct)
            return True
        if p in LOT116_PAGES:
            self._send(200, LOT116_PAGES[p].encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot89/scope.html":
            # Lot 89: a start list and an end list, & and :scope with a
            # second pseudo-class (both used to lose the root mark). The end
            # list uses blockquote: the reader drops aside like nav and
            # footer, so an aside limit would prove nothing
            page = ("<!doctype html><html><head><title>Lot 89 scope lists</title><style>"
                    "@scope (.la89, .lb89) to (.keep89, blockquote) { p { display: none } }\n"
                    "@scope (.amp89) { &:first-child { display: none } }\n"
                    "@scope (.sc89) { :scope:last-child { display: none } }\n"
                    "</style></head><body><h1>Listes</h1>"
                    "<div class=\"la89\"><p>listhidea89</p><div class=\"keep89\"><p>listkeepa89</p></div></div>"
                    "<div class=\"lb89\"><p>listhideb89</p><blockquote><p>listkeepb89</p></blockquote></div>"
                    "<div class=\"lc89\"><p>listout89</p></div>"
                    "<section><div class=\"amp89\"><p>amphide89</p></div><div class=\"amp89\"><p>ampkeep89</p></div></section>"
                    "<section><div class=\"sc89\"><p>sckeep89</p></div><div class=\"sc89\"><p>schide89</p></div></section>"
                    "<p>fin89s</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot89/stray.html":
            # Lot 89: what a buggy route did by accident: the page, then a
            # 404 nobody asked for, on the same kept-alive connection
            page = ("<!doctype html><html><head><title>Lot 89 stray</title></head>"
                    "<body><p>stray89</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            self.wfile.write(b"HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n"
                             b"Content-Length: 9\r\n\r\nnot found")
            self.wfile.flush()
            print("STRAY sent", flush=True)
            return True
        if p == "/lot89/stray1.html":
            # Lot 89: the page and an unasked 404 in one write, so the guest
            # reads them together and must not keep the connection
            page = ("<!doctype html><html><head><title>Lot 89 stray one</title></head>"
                    "<body><p>strayone89</p></body></html>").encode("utf-8")
            head = ("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                    "Content-Length: %d\r\n\r\n" % len(page)).encode()
            self.wfile.write(head + page + b"HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found")
            self.wfile.flush()
            print("STRAY1 sent", flush=True)
            return True
        if p == "/lot89/vars.html":
            # Lot 89: custom properties per element
            page = ("<!doctype html><html><head><title>Lot 89 vars</title><style>"
                    ":root { --fs89: 14px }\n"
                    ".card89 { --fs89: 20px }\n"
                    ".card89 .big89 { --fs89: 24px }\n"
                    "@scope (.panel89) { --fs89: 22px }\n"
                    "p { font-size: var(--fs89); text-indent: var(--in89, 1px) }\n"
                    "</style></head><body>"
                    "<p id=root89>varroot89</p>"
                    "<div class=card89><div><p id=deep89>vardeep89</p></div>"
                    "<p id=big89 class=big89>varbig89</p></div>"
                    "<div class=panel89><p id=pan89>varpan89</p></div>"
                    "<div style=\"--in89: 5px\"><p id=inl89>varinl89</p></div>"
                    "<p>fin89v</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot89/props.html":
            # Lot 89: math functions and var() in the reader's lengths
            page = ("<!doctype html><html><head><title>Lot 89 lengths</title><style>"
                    ":root { --b89: 1rem; --g89: var(--u89); --u89: 3px; --a89: var(--c89); --c89: var(--a89) }\n"
                    "#calc89 { font-size: calc(1rem + 4px); text-indent: min(2em, 150%) }\n"
                    "#clamp89 { font-size: clamp(1rem, 0.5rem + 1.3vw, 2rem); letter-spacing: max(1px, 0.5px * 4) }\n"
                    "#var89 { font-size: calc(var(--b89) + 2px); text-indent: var(--no89, var(--g89)) }\n"
                    "#cyc89 { font-size: 20px; font-size: var(--a89, 30px) }\n"
                    "#mix89 { text-indent: 1em; text-indent: calc(1em + 2px) }\n"
                    "</style></head><body><h1>Longueurs</h1>"
                    "<p id=\"calc89\">lencalc89</p><p id=\"clamp89\">lenclamp89</p><p id=\"var89\">lenvar89</p>"
                    "<p id=\"cyc89\">lencyc89</p><p id=\"mix89\">lenmix89</p><p>fin89p</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot88/scope.html":
            # Lot 88: @scope with a limit, an implicit scope (the parent of
            # the <style> in body), declarations in the block, the all
            # shorthand and text-transform
            page = ("<!doctype html><html><head><title>Lot 88 scope</title><style>"
                    "@scope (.card88) to (.foot88) { p { display: none } :scope { text-transform: uppercase } }\n"
                    "p.all88 { display: none } p.all88 { all: revert }\n"
                    "</style></head><body><h1>Portee</h1>"
                    "<div class=\"card88\"><p>scopehide88</p><div class=\"foot88\"><p>scopekeep88</p></div></div>"
                    "<p>scopeout88</p><p class=\"all88\">allback88</p>"
                    "<div class=\"wrap88\"><style>@scope { em { display: none } }</style><em>implhide88</em></div>"
                    "<p><em>implkeep88</em> fin88</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot88/props.html":
            # Lot 88 (chunk 4): five more properties the reader passes on,
            # an invalid list-style and an all: initial reset
            page = ("<!doctype html><html><head><title>Lot 88 props</title><style>"
                    "#big88 { font-size: 1.5em; letter-spacing: 2px; background: #FFEEDD }\n"
                    "#ind88 { text-indent: 2em }\n"
                    "ol.roman88 { list-style: upper-roman inside }\n"
                    "ul.bad88 { list-style: square sideways }\n"
                    "p.reset88 { font-size: 30px } p.reset88 { all: initial }\n"
                    "</style></head><body><h1>Proprietes</h1>"
                    "<p id=\"big88\">propbig88</p><p id=\"ind88\">propind88</p>"
                    "<ol class=\"roman88\" id=\"rom88\"><li>romi88</li><li>romii88</li></ol>"
                    "<ul class=\"bad88\" id=\"bad88\"><li>badli88</li></ul>"
                    "<p class=\"reset88\" id=\"res88\">propreset88</p><p>fin88p</p></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot87/wall.html":
            page = ("<!doctype html><html><head><title>Wall</title><script>var x=1;</script></head><body>"
                    "<noscript><p>Please enable JavaScript or use the "
                    "<a href=\"/lot87/basic.html\">basic page</a>.</p></noscript></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot87/basic.html":
            page = "<html><head><title>Basic</title></head><body><p>basic87 plain page</p></body></html>"
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot87/blocked":
            page = "<html><head><title>Blocked</title></head><body><p>You have been blocked by network security.</p></body></html>"
            self._send(403, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        return False

    def _lot71(self, p, body, post=False):
        """Lot 71 routes: forms, charsets, long page, SearXNG, cookies."""
        if self._lot87(p):
            return True
        if p == "/lot72/images.html":
            self._send(200, LOT72_PAGE.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot73/anim.html":
            self._send(200, LOT73_PAGE.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot73/pic.html":
            self._send(200, LOT73_PIC.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/lot73/etag.txt":
            # revalidated every time (no-cache), 304 while the ETag matches
            if self.headers.get("If-None-Match") == '"lot73v1"':
                print("ETAG 304", flush=True)
                self.send_response(304)
                self.send_header("ETag", '"lot73v1"')
                self.end_headers()
                return True
            print("ETAG 200", flush=True)
            body = b"etag body lot73\n"
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("ETag", '"lot73v1"')
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            self.wfile.write(body)
            return True
        if p == "/lot73/fresh.txt":
            print("FRESH GET", flush=True)
            body = b"fresh body lot73\n"
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "max-age=300")
            self.end_headers()
            self.wfile.write(body)
            return True
        if p.startswith("/lot73/img/"):
            name = p[len("/lot73/img/"):]
            print(f"IMG {name} port={self.client_address[1]}", flush=True)
            ent = LOT73_FILES.get(name)
            if ent is None or ent[0] not in _IMG:
                self._send(404, b"no image\n", "text/plain")
            else:
                self._send(200, _IMG[ent[0]], ent[1])
            return True
        if p == "/lot72/cp1251.html":
            page = ("<html><head><title>\u041d\u043e\u0432\u043e\u0441\u0442\u0438</title></head><body>"
                    "<p>\u041f\u0440\u0438\u0432\u0435\u0442, \u043c\u0438\u0440! \u20ac 5</p>"
                    "<form action=\"/echo\" method=\"get\"><input type=\"text\" name=\"q\" "
                    "value=\"\u041c\u0438\u0440\"><input type=\"submit\" value=\"OK\"></form></body></html>")
            self._send(200, page.encode("cp1251"), "text/html; charset=windows-1251")
            return True
        if p == "/lot72/greek.html":
            page = ("<html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=iso-8859-7\">"
                    "<title>\u0395\u03b9\u03b4\u03ae\u03c3\u03b5\u03b9\u03c2</title></head><body>"
                    "<p>\u039a\u03b1\u03bb\u03b7\u03bc\u03ad\u03c1\u03b1 \u03ba\u03cc\u03c3\u03bc\u03b5</p></body></html>")
            self._send(200, page.encode("iso8859_7"), "text/html")
            return True
        if p.startswith("/lot72/img/") or p == "/favicon.ico":
            name = "fav.ico" if p == "/favicon.ico" else p[len("/lot72/img/"):]
            print(f"IMG {name} port={self.client_address[1]}", flush=True)
            ent = LOT72_FILES.get(name)
            if ent is None or ent[0] not in _IMG:
                self._send(404, b"no image\n", "text/plain")
            else:
                self._send(200, _IMG[ent[0]], ent[1])
            return True
        if p == "/controls.html":
            page = ("<html><head><meta charset=\"utf-8\"><title>Options</title></head><body>"
                    "<form action=\"/echo\" method=\"get\">"
                    "<p><input type=\"checkbox\" name=\"safe\" title=\"Filtre\"> filtre</p>"
                    "<p><input type=\"radio\" name=\"t\" value=\"web\" checked> web "
                    "<input type=\"radio\" name=\"t\" value=\"img\"> images</p>"
                    "<p><select name=\"lr\"><option value=\"\">toutes</option>"
                    "<option value=\"lang_fr\" selected>fran\u00e7ais</option><option value=\"lang_en\">anglais</option></select></p>"
                    "<input type=\"submit\" value=\"Chercher\"></form></body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p.startswith("/cookie/login"):
            # a login answer: session cookie, then a redirect (as most sites do)
            self.send_response(302)
            self.send_header("Location", "/cookie/home")
            self.send_header("Set-Cookie", "sid=s3cr3t-session; Path=/cookie; HttpOnly")
            self.send_header("Set-Cookie", "theme=dark")
            self.send_header("Set-Cookie", "evil=1; Domain=example.com")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return True
        if p.startswith("/cookie/home"):
            ck = self.headers.get("Cookie", "")
            print(f"COOKIE home={ck!r}", flush=True)
            ok = "sid=s3cr3t-session" in ck
            page = "<html><head><title>%s</title></head><body><p>cookie=%s</p></body></html>" % (
                "Connecte" if ok else "Anonyme", html.escape(ck))
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/form.html":
            page = ("<!doctype html><html><head><meta charset=\"utf-8\"><title>Formulaire \u00e9t\u00e9</title></head><body>"
                    "<h1>Recherche caf\u00e9 &amp; th\u00e9</h1>"
                    "<form action=\"/echo\" method=\"get\" role=\"search\">"
                    "<input type=\"text\" name=\"q\" placeholder=\"Rechercher\">"
                    "<input type=\"hidden\" name=\"lang\" value=\"fr\">"
                    "<input type=\"submit\" name=\"go\" value=\"Envoyer\"></form>"
                    "<form action=\"/echo\" method=\"post\"><input name=\"user\" value=\"\">"
                    "<textarea name=\"msg\">bonjour</textarea><button type=\"submit\">Poster</button></form>"
                    "<form action=\"/post-redirect\" method=\"post\"><input name=\"x\"><input type=\"submit\"></form>"
                    "</body></html>")
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p.startswith("/echo"):
            q = urllib.parse.urlsplit(p).query
            ans = ("<html><head><title>Echo</title></head><body><p id=\"m\">method=%s</p><p>query=%s</p>"
                   "<p>body=%s</p><p>decoded=%s</p></body></html>") % (
                "POST" if post else "GET", html.escape(q), html.escape(body.decode("latin-1")),
                html.escape(repr(urllib.parse.parse_qs(body.decode("latin-1") if post else q))))
            print(f"ECHO {'POST' if post else 'GET'} q={q!r} body={body!r}", flush=True)
            self._send(200, ans.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p == "/latin1.html":
            page = ("<html><head><title>Caf\u00e9 Latin-1</title></head><body><p>\u00e9t\u00e9 \u00e0 la "
                    "plage, &eacute;l&egrave;ve &#233; &#x153;uvre &euro; &laquo;ok&raquo;</p></body></html>")
            self._send(200, page.encode("latin-1", "xmlcharrefreplace"), "text/html; charset=iso-8859-1")
            return True
        if p == "/long.html":
            rows = "".join("<p>Paragraphe num\u00e9ro %d de la longue page.</p>\n" % i for i in range(1, 1501))
            page = "<html><head><title>Longue page</title></head><body><h1>D\u00e9but</h1>%s<p>FIN-DE-PAGE</p></body></html>" % rows
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        if p.startswith("/searx/search"):
            qs = urllib.parse.parse_qs(urllib.parse.urlsplit(p).query)
            q = qs.get("q", [""])[0]
            print(f"SEARX q={q!r} format={qs.get('format', [''])[0]}", flush=True)
            res = [("R\u00e9sultat pour " + q, "https://example.org/1", "Premier extrait."),
                   ("Second & co", "https://example.org/2?a=1&b=2", "Deuxi\u00e8me extrait.")]
            if qs.get("format", [""])[0] == "json":
                import json as _js
                body = _js.dumps({"query": q, "results": [{"title": t, "url": u, "content": c} for t, u, c in res]})
                self._send(200, body.encode("utf-8"), "application/json")
                return True
            arts = "".join('<article class="result result-default"><h3><a href="%s">%s</a></h3>'
                           '<p class="content">%s</p></article>' % (html.escape(u), html.escape(t), html.escape(c))
                           for t, u, c in res)
            page = "<html><head><title>%s - SearXNG</title></head><body><div id=\"urls\">%s</div></body></html>" % (
                html.escape(q), arts)
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return True
        return False


    def _lot158(self, path, query):
        """Lot 158: 25-row search results table beside a small 0-option form
        (the exact link-density case that Lot 157's reader dropped)."""
        route = path.split("?", 1)[0]
        print("LOT158 GET %s" % route, flush=True)
        if route == "/lot158/many.html":
            rows = []
            for i in range(1, 26):
                rows.append(
                    '<tr><td>%d. <a href="/lot158/item/%d">hit158 number %d</a></td></tr>'
                    '<tr><td>Detailed snippet line for hit158 number %d with extra words for reader scoring.</td></tr>'
                    % (i, i, i, i)
                )
            page = (
                '<!doctype html><html><head><title>Lot 158 Many Results</title></head><body>'
                '<form action="/lot158/many.html" method="GET">'
                '<input type="text" name="q" value="mohhdy"><input type="submit" value="Search">'
                '</form>'
                '<table>%s</table>'
                '</body></html>' % "".join(rows)
            )
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return
        if route.startswith("/lot158/item/"):
            num = route.rsplit("/", 1)[-1]
            page = (
                '<!doctype html><html><head><title>Item %s</title></head><body>'
                '<main><h1>item158 page %s</h1><p>Opened item %s from the 25-row search table.</p></main>'
                '</body></html>' % (html.escape(num), html.escape(num), html.escape(num))
            )
            self._send(200, page.encode("utf-8"), "text/html; charset=utf-8")
            return
        self._send(404, b"not found\n", "text/plain")

    def _lot157(self, path, query, post=False):
        """Lot 157: a small search engine for the browser test of
        tests/scripts/test_qemu_lot157.py (search page with a GET and a
        POST form, a results page with result links, the result pages)."""
        p = urllib.parse.urlsplit(path).path
        q = urllib.parse.parse_qs(query).get("q", [""])[0]
        print("LOT157 %s %s q=%s" % ("POST" if post else "GET", p, q), flush=True)
        if p == "/lot157/search.html":
            body = ("<!DOCTYPE html><html><head><title>Search157</title></head><body>"
                    "<h1>Search157</h1>"
                    "<form action=\"/lot157/results\" method=\"get\"><input type=\"text\" name=\"q\">"
                    "<input type=\"submit\" value=\"Go\"></form>"
                    "<form action=\"/lot157/results\" method=\"post\"><input type=\"search\" name=\"q\">"
                    "<input type=\"submit\" value=\"Post\"></form>"
                    "<p><a href=\"/lot157/about.html\">about157</a></p></body></html>")
        elif p == "/lot157/results":
            esc = q.replace("&", "&amp;").replace("<", "&lt;")
            qq = urllib.parse.quote_plus(q)
            items = "".join("<li><a href=\"/lot157/r/%d?q=%s\">result%d %s</a><p>snippet %d for %s</p></li>"
                            % (k, qq, k, esc, k, esc) for k in (1, 2, 3))
            body = ("<!DOCTYPE html><html><head><title>Results157 %s</title></head><body>"
                    "<p>results157 for [%s] via %s</p><ol>%s</ol></body></html>") % (esc, esc, "POST" if post else "GET", items)
            if post:
                # the DuckDuckGo Lite shape measured live: a search form with
                # a region select, ten results in table rows and a Next Page
                # form of hidden fields (one section used to go over the
                # engine node budget: no links, no history entry)
                opts = "".join("<option value=\"r%d\">Region %d</option>" % (k, k) for k in range(30))
                rows = "".join("<tr><td>%d.&nbsp;</td><td><a rel=\"nofollow\" href=\"/lot157/r/%d?q=%s\" "
                               "class='result-link'>result%d %s</a></td></tr>"
                               "<tr><td></td><td class='result-snippet'>snippet %d for %s</td></tr>"
                               "<tr><td></td><td><span class='link-text'>r%d.lot157</span></td></tr>"
                               % (k, k, qq, k, esc, k, esc, k) for k in range(1, 11))
                hidden = "".join("<input type=\"hidden\" name=\"h%d\" value=\"v%d\">" % (k, k) for k in range(9))
                body = ("<!DOCTYPE html><html><head><title>Results157 %s</title></head><body>"
                        "<form action=\"/lot157/results\" method=\"post\"><input type=\"text\" name=\"q\" value=\"%s\">"
                        "<input type=\"submit\" value=\"Search\"><select name=\"kl\">%s</select></form>"
                        "<table><tr><td></td><td>results157 for [%s] via POST</td></tr>%s</table>"
                        "<form action=\"/lot157/results\" method=\"post\"><input type=\"submit\" value=\"Next Page\">%s</form>"
                        "</body></html>") % (esc, esc, opts, esc, rows, hidden)
        elif p.startswith("/lot157/r/"):
            esc = q.replace("&", "&amp;").replace("<", "&lt;")
            body = ("<!DOCTYPE html><html><head><title>Page157</title></head><body>"
                    "<p>page157 number %s for [%s]</p><p><a href=\"/lot157/search.html\">home157</a></p></body></html>"
                    % (p[len("/lot157/r/"):], esc))
        elif p == "/lot157/about.html":
            body = "<!DOCTYPE html><html><head><title>About157</title></head><body><p>about page157</p></body></html>"
        else:
            self._send(404, b"not found", "text/plain")
            return
        self._send(200, body.encode("utf-8"), "text/html; charset=utf-8")

    def _send(self, code, body, ctype):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class S(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    pki, hp, sp = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    bind = sys.argv[4] if len(sys.argv) > 4 else "127.0.0.1"
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.set_ciphers("ECDHE-ECDSA-AES128-GCM-SHA256:ECDHE-RSA-AES128-GCM-SHA256")
    ctx.set_ecdh_curve("X25519")
    ctx.load_cert_chain(f"{pki}/server_chain.pem", f"{pki}/server_key.pem")
    plain = S((bind, hp), H)
    tls = S((bind, sp), H)
    tls.socket = ctx.wrap_socket(tls.socket, server_side=True)
    threading.Thread(target=plain.serve_forever, daemon=True).start()
    # Lot 69: sp+1 TLS 1.3 only (ECDSA leaf), sp+2 TLS 1.3 only (RSA leaf,
    # RSA-PSS CertificateVerify), sp+3 TLS 1.2 ECDHE-RSA with P-256 only.
    # Lot 72: sp+4 TLS 1.2 ECDSA leaf and sp+5 TLS 1.2 RSA leaf with the
    # AES-256-GCM-SHA384 and ChaCha20-Poly1305 suites (P-256 on sp+5).
    extra = []
    for off, ver, chain, key, curve, ciphers in (
            (1, "1.3", "server_chain", "server_key", None, None),
            (2, "1.3", "server_rsa_chain", "server_rsa_key", None, None),
            (3, "1.2", "server_rsa_chain", "server_rsa_key", "prime256v1", "ECDHE-RSA-AES128-GCM-SHA256"),
            (4, "1.2", "server_chain", "server_key", None,
             "ECDHE-ECDSA-AES256-GCM-SHA384:ECDHE-ECDSA-CHACHA20-POLY1305:ECDHE-ECDSA-AES128-GCM-SHA256"),
            (5, "1.2", "server_rsa_chain", "server_rsa_key", "prime256v1",
             "ECDHE-RSA-AES256-GCM-SHA384:ECDHE-RSA-CHACHA20-POLY1305:ECDHE-RSA-AES128-GCM-SHA256")):
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        if ver == "1.3":
            c.minimum_version = ssl.TLSVersion.TLSv1_3
        else:
            c.minimum_version = c.maximum_version = ssl.TLSVersion.TLSv1_2
            c.set_ciphers(ciphers)
        if curve:
            c.set_ecdh_curve(curve)
        c.load_cert_chain(f"{pki}/{chain}.pem", f"{pki}/{key}.pem")
        srv = S((bind, sp + off), H)
        srv.socket = c.wrap_socket(srv.socket, server_side=True)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        extra.append(sp + off)
    print(f"READY http={hp} https={sp} tls13={extra[0]} tls13rsa={extra[1]} p256={extra[2]} tls12ec={extra[3]} tls12rsa={extra[4]}", flush=True)
    tls.serve_forever()


if __name__ == "__main__":
    main()
