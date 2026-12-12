/* Lot 156: md5sum, sha1sum, cksum, expand, unexpand (shell_sum.c).
 * Expected digests from Python hashlib and GNU cksum; tab tool outputs
 * from GNU expand/unexpand (coreutils) on 400 random lines. */
#include "../../framework/unity.h"
#include "mockfs.h"
#include <string.h>
#include <stdio.h>
#include "shell_sum.h"

typedef struct { int len; const char *md5, *sha1; unsigned int ck; } sumcase_t;
static const sumcase_t k_sums[] = {
    { 0, "d41d8cd98f00b204e9800998ecf8427e", "da39a3ee5e6b4b0d3255bfef95601890afd80709", 4294967295U },
    { 1, "dcb9be2f604e5df91deb9659bed4748d", "11f4de6b8b45cf8051b1d17fa4cde9ad935cea41", 3863691631U },
    { 3, "c67870824d305d6148ab92ad9ef243a1", "293b4ca554c515422b3c3c8098e74336ee391cfc", 2451256118U },
    { 55, "974d25fbd0f43ba8c7364eea731c2b6d", "a6990cb63862b5a18ddbb09b57bcef267f1fa2a5", 1138856513U },
    { 56, "a2ff45202407deb99be7fdc01b1577cb", "33928e27faf8f246537d91ad1462b0c28fed0cd0", 1323201317U },
    { 57, "badf90b4e7e69201dc246dac3b665d19", "e7de2b8cc7a9a28f7ae4c1523bf2c55dcd99d89b", 212664784U },
    { 63, "655fe49c2258d2de4de638ace1c1a618", "9439fbfddfef553eea4f0a2edd53e7e8e758ecc2", 1853788903U },
    { 64, "e3ab394ce4eb7da020a27d2e2443143c", "5f55a35e13f1865e7ffc22dca1275b1a49b0ff56", 3582761898U },
    { 65, "801046e72893b95fa85c29056a96575f", "2dfb5edd09685e98c019993a0b9f36122add5118", 3910874233U },
    { 119, "def9fbe3a5e16d82789ed91833f9cb02", "db21ab4a5968be9c783df59ab0cffdc4e7179419", 188414969U },
    { 120, "9bafdf32277ca087bf47e7a92a125b6a", "5e5a86ec318ceb13f771a7b0ef3bf82add4d978c", 1069319255U },
    { 127, "6659b15fd850baa9d9ca0ddb27e81ac2", "1cf0c6e053e4dc5362dc411a3164e5dd6189062d", 4116687543U },
    { 128, "52cc29caecfd9380a2261a80c58e6787", "0a44ac02432f6ead67d86fcb70a4d8ce589e50ec", 1156281237U },
    { 200, "0b4adde3d22fc8d8ccf8705fa1893149", "2e660190442cc5360a9519ce7c184a4c30c94c63", 3529245759U },
    { 1000, "f8005195b42b4d79210e605abd0ddad1", "ab5d80e76176da69243d475335b54c74f6e3fe98", 394388225U },
    { 5000, "cb82a0bae688e43068ba6388ab912172", "fa170c74d9810ab57318bfe8951b17a26e0ab889", 2843482396U },
    { 65535, "9a4c31bce3ba7c0db7db54f327989f1b", "2b9475af2ba068e0c76b70ea44a1eeafa0f705d9", 655794583U },
};

typedef struct { const char *in; int tab; const char *ex, *exi, *un, *una; } tabcase_t;
static const tabcase_t k_tabs[] = {
    { "x\tb \t  \nxb     \n xx b ab  \n a  \n", 8, "x       b         \nxb     \n xx b ab  \n a  \n", "x\tb \t  \nxb     \n xx b ab  \n a  \n", "x\tb \t  \nxb     \n xx b ab  \n a  \n", "x\tb\t  \nxb     \n xx b ab  \n a  \n" },
    { "  \na\n", 4, "  \na\n", "  \na\n", "  \na\n", "  \na\n" },
    { "bx x \t  \n", 3, "bx x    \n", "bx x \t  \n", "bx x \t  \n", "bx x\t  \n" },
    { "b bx x x bx\n", 5, "b bx x x bx\n", "b bx x x bx\n", "b bx x x bx\n", "b bx x x bx\n" },
    { "aa\nx b\n", 8, "aa\nx b\n", "aa\nx b\n", "aa\nx b\n", "aa\nx b\n" },
    { " a \n\n \tax \t x  b\naa\txa b\t x \t \tb\t \t xb \n", 5, " a \n\n     ax    x  b\naa   xa b  x        b          xb \n", " a \n\n     ax \t x  b\naa\txa b\t x \t \tb\t \t xb \n", " a \n\n\tax \t x  b\naa\txa b\t x \t \tb\t \t xb \n", " a \n\n\tax\t x  b\naa\txa b\t x\t\tb\t\t xb \n" },
    { "b\n  b  bxa x   bx  a\t a b\n", 8, "b\n  b  bxa x   bx  a       a b\n", "b\n  b  bxa x   bx  a\t a b\n", "b\n  b  bxa x   bx  a\t a b\n", "b\n  b  bxa x   bx\t a\t a b\n" },
    { " b \t\t\ta  \tbb a\t    \t\tx\n\n \n\nb  ax\n", 5, " b             a    bb a           x\n\n \n\nb  ax\n", " b \t\t\ta  \tbb a\t    \t\tx\n\n \n\nb  ax\n", " b \t\t\ta  \tbb a\t    \t\tx\n\n \n\nb  ax\n", " b\t\t\ta\tbb a\t\t\tx\n\n \n\nb  ax\n" },
    { "a\nbb \n bx x  \t\ta\t\n", 8, "a\nbb \n bx x           a       \n", "a\nbb \n bx x  \t\ta\t\n", "a\nbb \n bx x  \t\ta\t\n", "a\nbb \n bx x\t\ta\t\n" },
    { " \t \n", 4, "     \n", "     \n", "\t \n", "\t \n" },
    { "a\tbbaxxxx  a  baa   \n \n", 5, "a    bbaxxxx  a  baa   \n \n", "a\tbbaxxxx  a  baa   \n \n", "a\tbbaxxxx  a  baa   \n \n", "a\tbbaxxxx  a  baa   \n \n" },
    { " xa\n\nx b \n\t\ta\nbxx\t a xa ab \tx xxa\tb\n", 1, " xa\n\nx b \n  a\nbxx  a xa ab  x xxa b\n", " xa\n\nx b \n  a\nbxx\t a xa ab \tx xxa\tb\n", "\txa\n\nx b \n\t\ta\nbxx\t a xa ab \tx xxa\tb\n", "\txa\n\nx b \n\t\ta\nbxx\t\ta xa ab\t\tx xxa\tb\n" },
    { "bb ax b  xbb ax  bb  x   \t\tabbxb \tx  \t  \n", 3, "bb ax b  xbb ax  bb  x        abbxb    x       \n", "bb ax b  xbb ax  bb  x   \t\tabbxb \tx  \t  \n", "bb ax b  xbb ax  bb  x   \t\tabbxb \tx  \t  \n", "bb ax b\txbb ax  bb\tx\t\t\tabbxb\t\tx\t\t  \n" },
    { "x  \t \nx \n", 3, "x      \nx \n", "x  \t \nx \n", "x  \t \nx \n", "x\t\t \nx \n" },
    { " aaxxx\n\t x a\n\t\n \tb\t xb a\t aa  ba axx\n", 8, " aaxxx\n         x a\n        \n        b        xb a    aa  ba axx\n", " aaxxx\n         x a\n        \n        b\t xb a\t aa  ba axx\n", " aaxxx\n\t x a\n\t\n\tb\t xb a\t aa  ba axx\n", " aaxxx\n\t x a\n\t\n\tb\t xb a\t aa  ba axx\n" },
    { " \tab x\n", 5, "     ab x\n", "     ab x\n", "\tab x\n", "\tab x\n" },
    { "\n\t\t    \n", 8, "\n                    \n", "\n                    \n", "\n\t\t    \n", "\n\t\t    \n" },
    { " \n  x\n  \t\n\n \tab    bbbb\na\t\t b\n \n", 4, " \n  x\n    \n\n    ab    bbbb\na        b\n \n", " \n  x\n    \n\n    ab    bbbb\na\t\t b\n \n", " \n  x\n\t\n\n\tab    bbbb\na\t\t b\n \n", " \n  x\n\t\n\n\tab\t  bbbb\na\t\t b\n \n" },
    { " \nb\n \naa x\t\t \t  \n \na\t\t xx   bxxxa  a\n", 8, " \nb\n \naa x                      \n \na                xx   bxxxa  a\n", " \nb\n \naa x\t\t \t  \n \na\t\t xx   bxxxa  a\n", " \nb\n \naa x\t\t \t  \n \na\t\t xx   bxxxa  a\n", " \nb\n \naa x\t\t\t  \n \na\t\t xx   bxxxa  a\n" },
    { "b b \n", 8, "b b \n", "b b \n", "b b \n", "b b \n" },
    { "  x \txxab \n \n", 8, "  x     xxab \n \n", "  x \txxab \n \n", "  x \txxab \n \n", "  x\txxab \n \n" },
    { "xbabxaxx\nx\n\nb   \t xb \t\nbab\n\t \n", 8, "xbabxaxx\nx\n\nb        xb     \nbab\n         \n", "xbabxaxx\nx\n\nb   \t xb \t\nbab\n         \n", "xbabxaxx\nx\n\nb   \t xb \t\nbab\n\t \n", "xbabxaxx\nx\n\nb\t xb\t\nbab\n\t \n" },
    { "xb\n  \n", 3, "xb\n  \n", "xb\n  \n", "xb\n  \n", "xb\n  \n" },
    { "xbaa\n\n \n a\tx a\n   \t     a \n  xa  x a \na \n", 3, "xbaa\n\n \n a x a\n           a \n  xa  x a \na \n", "xbaa\n\n \n a\tx a\n           a \n  xa  x a \na \n", "xbaa\n\n \n a\tx a\n\t\t\t  a \n  xa  x a \na \n", "xbaa\n\n \n a\tx a\n\t\t\t  a \n  xa\tx a \na \n" },
    { "xaxa  \n", 3, "xaxa  \n", "xaxa  \n", "xaxa  \n", "xaxa\t\n" },
    { "\ta\na  \n", 3, "   a\na  \n", "   a\na  \n", "\ta\na  \n", "\ta\na\t\n" },
    { "bb a  xbb\n   a\n \n  \nb x \tb\tx a bx\n a \n", 5, "bb a  xbb\n   a\n \n  \nb x  b    x a bx\n a \n", "bb a  xbb\n   a\n \n  \nb x \tb\tx a bx\n a \n", "bb a  xbb\n   a\n \n  \nb x \tb\tx a bx\n a \n", "bb a\t xbb\n   a\n \n  \nb x\tb\tx a bx\n a \n" },
    { "bb a \n", 3, "bb a \n", "bb a \n", "bb a \n", "bb a \n" },
    { " bba \txbx\n", 1, " bba  xbx\n", " bba \txbx\n", "\tbba \txbx\n", "\tbba\t\txbx\n" },
    { " \na x  xbb a\n", 8, " \na x  xbb a\n", " \na x  xbb a\n", " \na x  xbb a\n", " \na x  xbb a\n" },
    { "\n a a  \t  \ta  b \t a a\tx\n\n\t\nbab\nx x x\n\nx\n", 8, "\n a a            a  b     a a    x\n\n        \nbab\nx x x\n\nx\n", "\n a a  \t  \ta  b \t a a\tx\n\n        \nbab\nx x x\n\nx\n", "\n a a  \t  \ta  b \t a a\tx\n\n\t\nbab\nx x x\n\nx\n", "\n a a\t\ta  b\t a a\tx\n\n\t\nbab\nx x x\n\nx\n" },
    { "b  b a x\t \n", 3, "b  b a x  \n", "b  b a x\t \n", "b  b a x\t \n", "b\tb a x\t \n" },
    { "xa\t\t xax\n  aaax   a x x\t bx b\n", 3, "xa     xax\n  aaax   a x x  bx b\n", "xa\t\t xax\n  aaax   a x x\t bx b\n", "xa\t\t xax\n  aaax   a x x\t bx b\n", "xa\t\t xax\n  aaax\ta x x\t bx b\n" },
    { " x\t\n", 8, " x      \n", " x\t\n", " x\t\n", " x\t\n" },
    { " \n\tx  \t\naa\t\t      axx a\n", 8, " \n        x       \naa                    axx a\n", " \n        x  \t\naa\t\t      axx a\n", " \n\tx  \t\naa\t\t      axx a\n", " \n\tx\t\naa\t\t      axx a\n" },
    { "ba\na\t\nbx\t bax a\n \n \tx \tb ax\t a  a \n", 3, "ba\na  \nbx  bax a\n \n   x  b ax   a  a \n", "ba\na\t\nbx\t bax a\n \n   x \tb ax\t a  a \n", "ba\na\t\nbx\t bax a\n \n\tx \tb ax\t a  a \n", "ba\na\t\nbx\t bax a\n \n\tx\tb ax\t a\t a \n" },
    { "\t\tax  \n  \t \n", 8, "                ax  \n         \n", "                ax  \n         \n", "\t\tax  \n\t \n", "\t\tax  \n\t \n" },
    { " ab xxx\ta x\t\tx  b xx   xxxa    x\n", 3, " ab xxx  a x      x  b xx   xxxa    x\n", " ab xxx\ta x\t\tx  b xx   xxxa    x\n", " ab xxx\ta x\t\tx  b xx   xxxa    x\n", " ab xxx\ta x\t\tx\tb xx\t xxxa\t\tx\n" },
    { "a\na\t\n", 8, "a\na       \n", "a\na\t\n", "a\na\t\n", "a\na\t\n" },
    { "\n\t x \t   b\nab\n", 8, "\n         x         b\nab\n", "\n         x \t   b\nab\n", "\n\t x \t   b\nab\n", "\n\t x\t   b\nab\n" },
    { "\t x \t\n  x \naxb   x x \n", 5, "      x   \n  x \naxb   x x \n", "      x \t\n  x \naxb   x x \n", "\t x \t\n  x \naxb   x x \n", "\t x\t\n  x \naxb\t x x \n" },
    { " \na\n  bx b\n\t\n b  b  \n b\t\t\n\t\n", 8, " \na\n  bx b\n        \n b  b  \n b              \n        \n", " \na\n  bx b\n        \n b  b  \n b\t\t\n        \n", " \na\n  bx b\n\t\n b  b  \n b\t\t\n\t\n", " \na\n  bx b\n\t\n b  b  \n b\t\t\n\t\n" },
    { "xxxbb\txbb   \n x     \n x\n", 3, "xxxbb xbb   \n x     \n x\n", "xxxbb\txbb   \n x     \n x\n", "xxxbb\txbb   \n x     \n x\n", "xxxbb\txbb\t\n x\t\t \n x\n" },
    { "\ta\n  xx  aa a \n xxa\nabb  a\t  b\nxx \nbx\n", 4, "    a\n  xx  aa a \n xxa\nabb  a    b\nxx \nbx\n", "    a\n  xx  aa a \n xxa\nabb  a\t  b\nxx \nbx\n", "\ta\n  xx  aa a \n xxa\nabb  a\t  b\nxx \nbx\n", "\ta\n  xx  aa a \n xxa\nabb\t a\t  b\nxx \nbx\n" },
    { "  a  \n xxa a    baaa\txx a\n \n\nx\t   \t\nb\n", 4, "  a  \n xxa a    baaa  xx a\n \n\nx       \nb\n", "  a  \n xxa a    baaa\txx a\n \n\nx\t   \t\nb\n", "  a  \n xxa a    baaa\txx a\n \n\nx\t   \t\nb\n", "  a\t \n xxa a\t  baaa\txx a\n \n\nx\t\t\nb\n" },
    { " xb \n", 5, " xb \n", " xb \n", " xb \n", " xb \n" },
    { "a x\t  x  \nb \t  \t a x \t  x \t\n", 4, "a x   x  \nb        a x      x     \n", "a x\t  x  \nb \t  \t a x \t  x \t\n", "a x\t  x  \nb \t  \t a x \t  x \t\n", "a x\t  x\t \nb\t\t a x\t  x\t\t\n" },
    { "\tx b\na   b\n \t x\t \ta \t\ta\n\n\nb\tbxa a\t\n", 3, "   x b\na   b\n    x    a     a\n\n\nb  bxa a \n", "   x b\na   b\n    x\t \ta \t\ta\n\n\nb\tbxa a\t\n", "\tx b\na   b\n\t x\t \ta \t\ta\n\n\nb\tbxa a\t\n", "\tx b\na\t b\n\t x\t\ta\t\ta\n\n\nb\tbxa a\t\n" },
    { "\n \t \n", 1, "\n   \n", "\n   \n", "\n\t\t\t\n", "\n\t\t\t\n" },
    { " \n \txb\n xb\t\n\n \t\tx\n \n", 8, " \n        xb\n xb     \n\n                x\n \n", " \n        xb\n xb\t\n\n                x\n \n", " \n\txb\n xb\t\n\n\t\tx\n \n", " \n\txb\n xb\t\n\n\t\tx\n \n" },
    { "bba\nb  a  a\n", 5, "bba\nb  a  a\n", "bba\nb  a  a\n", "bba\nb  a  a\n", "bba\nb  a\t a\n" },
    { "aa\t\n   b  \n\n bxx\t \n \n", 1, "aa \n   b  \n\n bxx  \n \n", "aa\t\n   b  \n\n bxx\t \n \n", "aa\t\n\t\t\tb  \n\n\tbxx\t \n\t\n", "aa\t\n\t\t\tb\t\t\n\n\tbxx\t\t\n\t\n" },
    { " \na \tx b  x\t  \t\nx xx\n  xb \t\tb\n    x\t\n", 5, " \na    x b  x         \nx xx\n  xb           b\n    x     \n", " \na \tx b  x\t  \t\nx xx\n  xb \t\tb\n    x\t\n", " \na \tx b  x\t  \t\nx xx\n  xb \t\tb\n    x\t\n", " \na\tx b\tx\t\t\nx xx\n  xb\t\t\tb\n    x\t\n" },
    { " a  a\n   ab \n\n\n\nbbbb\n", 4, " a  a\n   ab \n\n\n\nbbbb\n", " a  a\n   ab \n\n\n\nbbbb\n", " a  a\n   ab \n\n\n\nbbbb\n", " a\ta\n   ab \n\n\n\nbbbb\n" },
    { " b b b \tx\n\n  b \n\tx\t\n \n", 4, " b b b  x\n\n  b \n    x   \n \n", " b b b \tx\n\n  b \n    x\t\n \n", " b b b \tx\n\n  b \n\tx\t\n \n", " b b b\tx\n\n  b \n\tx\t\n \n" },
    { "x     \n\tx\n\ta a   x \nb bx\n", 5, "x     \n     x\n     a a   x \nb bx\n", "x     \n     x\n     a a   x \nb bx\n", "x     \n\tx\n\ta a   x \nb bx\n", "x\t \n\tx\n\ta a\t x \nb bx\n" },
    { "   x\n\nxaxbxx\t  b\n", 8, "   x\n\nxaxbxx    b\n", "   x\n\nxaxbxx\t  b\n", "   x\n\nxaxbxx\t  b\n", "   x\n\nxaxbxx\t  b\n" },
    { " a\t\t\t\t \nx\tx\n", 8, " a                               \nx       x\n", " a\t\t\t\t \nx\tx\n", " a\t\t\t\t \nx\tx\n", " a\t\t\t\t \nx\tx\n" },
    { " \nba   \nb   a axx\t a   bx\tx\n", 8, " \nba   \nb   a axx        a   bx x\n", " \nba   \nb   a axx\t a   bx\tx\n", " \nba   \nb   a axx\t a   bx\tx\n", " \nba   \nb   a axx\t a   bx\tx\n" },
    { "a\n b\tb \na\na \na\nx x\n\n  \t \n", 5, "a\n b   b \na\na \na\nx x\n\n      \n", "a\n b\tb \na\na \na\nx x\n\n      \n", "a\n b\tb \na\na \na\nx x\n\n\t \n", "a\n b\tb \na\na \na\nx x\n\n\t \n" },
    { "\tb    \nb\n\t a\nb bx x\n\na a\n\na bb\t\txx  \n   \n", 1, " b    \nb\n  a\nb bx x\n\na a\n\na bb  xx  \n   \n", " b    \nb\n  a\nb bx x\n\na a\n\na bb\t\txx  \n   \n", "\tb    \nb\n\t\ta\nb bx x\n\na a\n\na bb\t\txx  \n\t\t\t\n", "\tb\t\t\t\t\nb\n\t\ta\nb bx x\n\na a\n\na bb\t\txx\t\t\n\t\t\t\n" },
    { "b\nxx\tb  \n", 3, "b\nxx b  \n", "b\nxx\tb  \n", "b\nxx\tb  \n", "b\nxx\tb\t\n" },
    { "x \txb\nx   \n\n b a b\t  a  xx   ba\n", 5, "x    xb\nx   \n\n b a b      a  xx   ba\n", "x \txb\nx   \n\n b a b\t  a  xx   ba\n", "x \txb\nx   \n\n b a b\t  a  xx   ba\n", "x\txb\nx   \n\n b a b\t  a\txx\tba\n" },
    { " b\ta\n\txab x x xa \n", 5, " b   a\n     xab x x xa \n", " b\ta\n     xab x x xa \n", " b\ta\n\txab x x xa \n", " b\ta\n\txab x x xa \n" },
    { " ab\n", 4, " ab\n", " ab\n", " ab\n", " ab\n" },
    { "a\t ba x a \ta   ab   x\tab\nb\tx a\n \n", 8, "a        ba x a         a   ab   x      ab\nb       x a\n \n", "a\t ba x a \ta   ab   x\tab\nb\tx a\n \n", "a\t ba x a \ta   ab   x\tab\nb\tx a\n \n", "a\t ba x a\t\ta   ab\t x\tab\nb\tx a\n \n" },
    { "\nx\n   \tb  b\t \nx\t a  \n", 4, "\nx\n    b  b     \nx    a  \n", "\nx\n    b  b\t \nx\t a  \n", "\nx\n\tb  b\t \nx\t a  \n", "\nx\n\tb  b\t \nx\t a\t\n" },
    { " \n \n \tb \n\nxab\n\n \n\t\n x \n", 8, " \n \n        b \n\nxab\n\n \n        \n x \n", " \n \n        b \n\nxab\n\n \n        \n x \n", " \n \n\tb \n\nxab\n\n \n\t\n x \n", " \n \n\tb \n\nxab\n\n \n\t\n x \n" },
    { "  xxa\nba\tba a\t   ab \t \n", 3, "  xxa\nba ba a     ab     \n", "  xxa\nba\tba a\t   ab \t \n", "  xxa\nba\tba a\t   ab \t \n", "  xxa\nba\tba a\t\tab\t\t \n" },
    { "bb\n\na a\t\t\n\t\n b\ta\n \tx\n", 8, "bb\n\na a             \n        \n b      a\n        x\n", "bb\n\na a\t\t\n        \n b\ta\n        x\n", "bb\n\na a\t\t\n\t\n b\ta\n\tx\n", "bb\n\na a\t\t\n\t\n b\ta\n\tx\n" },
    { "\nx\t \n  abxa  ab \n\nx  \n a  aa  \tbb \n ba\n", 5, "\nx     \n  abxa  ab \n\nx  \n a  aa    bb \n ba\n", "\nx\t \n  abxa  ab \n\nx  \n a  aa  \tbb \n ba\n", "\nx\t \n  abxa  ab \n\nx  \n a  aa  \tbb \n ba\n", "\nx\t \n  abxa  ab \n\nx  \n a  aa\tbb \n ba\n" },
    { "a\t  \t\n   \n", 5, "a         \n   \n", "a\t  \t\n   \n", "a\t  \t\n   \n", "a\t\t\n   \n" },
    { "\n\t a\t\n  \tax a\n   baa b\n", 5, "\n      a   \n     ax a\n   baa b\n", "\n      a\t\n     ax a\n   baa b\n", "\n\t a\t\n\tax a\n   baa b\n", "\n\t a\t\n\tax a\n   baa b\n" },
    { "ab    \t    x \tb\nb\n    b\n b\n\t x\na  b\n", 8, "ab          x   b\nb\n    b\n b\n         x\na  b\n", "ab    \t    x \tb\nb\n    b\n b\n         x\na  b\n", "ab    \t    x \tb\nb\n    b\n b\n\t x\na  b\n", "ab\t    x\tb\nb\n    b\n b\n\t x\na  b\n" },
    { "  a \n   \t  a\nx x\t\t\n\n\nbx \n a\nb \nx x\n", 3, "  a \n        a\nx x      \n\n\nbx \n a\nb \nx x\n", "  a \n        a\nx x\t\t\n\n\nbx \n a\nb \nx x\n", "  a \n\t\t  a\nx x\t\t\n\n\nbx \n a\nb \nx x\n", "  a \n\t\t  a\nx x\t\t\n\n\nbx \n a\nb \nx x\n" },
    { "  ab \t\taxa\t\tx \tbb  x \t\n", 5, "  ab           axa       x    bb  x     \n", "  ab \t\taxa\t\tx \tbb  x \t\n", "  ab \t\taxa\t\tx \tbb  x \t\n", "  ab\t\t\taxa\t\tx\tbb  x\t\n" },
    { " \n  b\t\nb\n aa \t\tb  a x\tb\t\t\t\t\t a\n  a\n  \n", 8, " \n  b     \nb\n aa             b  a x  b                                        a\n  a\n  \n", " \n  b\t\nb\n aa \t\tb  a x\tb\t\t\t\t\t a\n  a\n  \n", " \n  b\t\nb\n aa \t\tb  a x\tb\t\t\t\t\t a\n  a\n  \n", " \n  b\t\nb\n aa\t\tb  a x\tb\t\t\t\t\t a\n  a\n  \n" },
    { "bab  b\t\n   x   \n\t\n", 4, "bab  b  \n   x   \n    \n", "bab  b\t\n   x   \n    \n", "bab  b\t\n   x   \n\t\n", "bab\t b\t\n   x   \n\t\n" },
    { "     b   \n\na\n  \nb \nbaab\t\t\n", 1, "     b   \n\na\n  \nb \nbaab  \n", "     b   \n\na\n  \nb \nbaab\t\t\n", "\t\t\t\t\tb   \n\na\n\t\t\nb \nbaab\t\t\n", "\t\t\t\t\tb\t\t\t\n\na\n\t\t\nb \nbaab\t\t\n" },
    { "abx  b xbx aa\ta\nx  xa \t\t  \n", 8, "abx  b xbx aa   a\nx  xa             \n", "abx  b xbx aa\ta\nx  xa \t\t  \n", "abx  b xbx aa\ta\nx  xa \t\t  \n", "abx  b xbx aa\ta\nx  xa\t\t  \n" },
    { "a\n", 5, "a\n", "a\n", "a\n", "a\n" },
    { "x  \tx\n  \n \n ba\t aab\n", 5, "x    x\n  \n \n ba   aab\n", "x  \tx\n  \n \n ba\t aab\n", "x  \tx\n  \n \n ba\t aab\n", "x\tx\n  \n \n ba\t aab\n" },
    { "   \n   baa\t a  \ta\t\n bb\n\n\nb\t\nb \tb\n a xb\n", 5, "   \n   baa     a   a    \n bb\n\n\nb    \nb    b\n a xb\n", "   \n   baa\t a  \ta\t\n bb\n\n\nb\t\nb \tb\n a xb\n", "   \n   baa\t a  \ta\t\n bb\n\n\nb\t\nb \tb\n a xb\n", "   \n   baa\t a\ta\t\n bb\n\n\nb\t\nb\tb\n a xb\n" },
    { " b bbbbba  bbax\n b x\tb\n", 3, " b bbbbba  bbax\n b x  b\n", " b bbbbba  bbax\n b x\tb\n", " b bbbbba  bbax\n b x\tb\n", " b bbbbba  bbax\n b x\tb\n" },
    { " \n b  a \n", 3, " \n b  a \n", " \n b  a \n", " \n b  a \n", " \n b\t a \n" },
    { " a\n \n", 3, " a\n \n", " a\n \n", " a\n \n", " a\n \n" },
    { "\ta\nbx a \t x\naa\n\nx\n \t\n", 4, "    a\nbx a     x\naa\n\nx\n    \n", "    a\nbx a \t x\naa\n\nx\n    \n", "\ta\nbx a \t x\naa\n\nx\n\t\n", "\ta\nbx a\t x\naa\n\nx\n\t\n" },
    { "   \t\n", 8, "        \n", "        \n", "\t\n", "\t\n" },
    { "\nb b  x \t \tb\t\tbb    x \t\n\nba\n\nb \tx\n", 3, "\nb b  x      b     bb    x  \n\nba\n\nb  x\n", "\nb b  x \t \tb\t\tbb    x \t\n\nba\n\nb \tx\n", "\nb b  x \t \tb\t\tbb    x \t\n\nba\n\nb \tx\n", "\nb b  x\t\tb\t\tbb\t\tx\t\n\nba\n\nb\tx\n" },
    { "\tbb\n\tbb\t x\n\n  a  \na\n", 3, "   bb\n   bb  x\n\n  a  \na\n", "   bb\n   bb\t x\n\n  a  \na\n", "\tbb\n\tbb\t x\n\n  a  \na\n", "\tbb\n\tbb\t x\n\n  a  \na\n" },
    { "   bxax\t xb x b\n  x x\n \n", 8, "   bxax  xb x b\n  x x\n \n", "   bxax\t xb x b\n  x x\n \n", "   bxax\t xb x b\n  x x\n \n", "   bxax\t xb x b\n  x x\n \n" },
    { "\t   \t\t\tax b x  \t\n\na\t ba b   bb  \n", 8, "                                ax b x          \n\na        ba b   bb  \n", "                                ax b x  \t\n\na\t ba b   bb  \n", "\t\t\t\tax b x  \t\n\na\t ba b   bb  \n", "\t\t\t\tax b x\t\t\n\na\t ba b\tbb  \n" },
    { "  x\t \t\t \n    \n", 5, "  x             \n    \n", "  x\t \t\t \n    \n", "  x\t \t\t \n    \n", "  x\t\t\t \n    \n" },
    { " b xx xa aa\n", 1, " b xx xa aa\n", " b xx xa aa\n", "\tb xx xa aa\n", "\tb xx xa aa\n" },
    { " \n", 4, " \n", " \n", " \n", " \n" },
    { "xx a\tb \n b    b  xx\t \ta\n\t\tb\tx\n", 4, "xx a    b \n b    b  xx     a\n        b   x\n", "xx a\tb \n b    b  xx\t \ta\n        b\tx\n", "xx a\tb \n b    b  xx\t \ta\n\t\tb\tx\n", "xx a\tb \n b\t  b\t xx\t\ta\n\t\tb\tx\n" },
    { "x a\tb\n", 1, "x a b\n", "x a\tb\n", "x a\tb\n", "x a\tb\n" },
    { "b bx\tb \n", 3, "b bx  b \n", "b bx\tb \n", "b bx\tb \n", "b bx\tb \n" },
    { "x x ba a \nx\txa   \n", 4, "x x ba a \nx   xa   \n", "x x ba a \nx\txa   \n", "x x ba a \nx\txa   \n", "x x ba a \nx\txa\t \n" },
    { "a   a\n \txb\t\n \tax x\t bx\n", 4, "a   a\n    xb  \n    ax x     bx\n", "a   a\n    xb\t\n    ax x\t bx\n", "a   a\n\txb\t\n\tax x\t bx\n", "a\ta\n\txb\t\n\tax x\t bx\n" },
    { " ax\n  x\n  b\t\t\t \n", 3, " ax\n  x\n  b          \n", " ax\n  x\n  b\t\t\t \n", " ax\n  x\n  b\t\t\t \n", " ax\n  x\n  b\t\t\t \n" },
    { "\t b  \t\t\n\n\nxa\n ab\n", 8, "         b              \n\n\nxa\n ab\n", "         b  \t\t\n\n\nxa\n ab\n", "\t b  \t\t\n\n\nxa\n ab\n", "\t b\t\t\n\n\nxa\n ab\n" },
    { " \t x b xa a \t \n x\n   a \nb  aa  \n", 5, "      x b xa a       \n x\n   a \nb  aa  \n", "      x b xa a \t \n x\n   a \nb  aa  \n", "\t x b xa a \t \n x\n   a \nb  aa  \n", "\t x b xa a\t\t \n x\n   a \nb  aa  \n" },
    { "  x  bx\t  \nb\n", 1, "  x  bx   \nb\n", "  x  bx\t  \nb\n", "\t\tx  bx\t  \nb\n", "\t\tx\t\tbx\t\t\t\nb\n" },
    { "  b    \n b\n", 8, "  b    \n b\n", "  b    \n b\n", "  b    \n b\n", "  b    \n b\n" },
    { "\n    \n  x xx a \nbxa\t\t\tx\ta   x  \n", 5, "\n    \n  x xx a \nbxa            x    a   x  \n", "\n    \n  x xx a \nbxa\t\t\tx\ta   x  \n", "\n    \n  x xx a \nbxa\t\t\tx\ta   x  \n", "\n    \n  x xx a \nbxa\t\t\tx\ta   x  \n" },
    { "   \tbb x \na \tab\t  bb  \nb\na aa \na\ta\na a\n\t\n", 1, "    bb x \na  ab   bb  \nb\na aa \na a\na a\n \n", "    bb x \na \tab\t  bb  \nb\na aa \na\ta\na a\n \n", "\t\t\t\tbb x \na \tab\t  bb  \nb\na aa \na\ta\na a\n\t\n", "\t\t\t\tbb x \na\t\tab\t\t\tbb\t\t\nb\na aa \na\ta\na a\n\t\n" },
    { "\t\n \nax b\n", 3, "   \n \nax b\n", "   \n \nax b\n", "\t\n \nax b\n", "\t\n \nax b\n" },
    { "\t b\t  xxaa axb\n", 8, "         b        xxaa axb\n", "         b\t  xxaa axb\n", "\t b\t  xxaa axb\n", "\t b\t  xxaa axb\n" },
    { "\t\t \n    x  ax \t\n", 1, "   \n    x  ax  \n", "   \n    x  ax \t\n", "\t\t\t\n\t\t\t\tx  ax \t\n", "\t\t\t\n\t\t\t\tx\t\tax\t\t\n" },
    { "b\t xa   \n xx x\n   b\nxb a\n\nb\tabx\n", 1, "b  xa   \n xx x\n   b\nxb a\n\nb abx\n", "b\t xa   \n xx x\n   b\nxb a\n\nb\tabx\n", "b\t xa   \n\txx x\n\t\t\tb\nxb a\n\nb\tabx\n", "b\t\txa\t\t\t\n\txx x\n\t\t\tb\nxb a\n\nb\tabx\n" },
    { " a a   xaax\n abaa\n   \t x x  a\na\n", 8, " a a   xaax\n abaa\n         x x  a\na\n", " a a   xaax\n abaa\n         x x  a\na\n", " a a   xaax\n abaa\n\t x x  a\na\n", " a a   xaax\n abaa\n\t x x  a\na\n" },
    { "\n  b \n\t \t\t\n xa\na ax\n \ta   x  \n", 8, "\n  b \n                        \n xa\na ax\n        a   x  \n", "\n  b \n                        \n xa\na ax\n        a   x  \n", "\n  b \n\t\t\t\n xa\na ax\n\ta   x  \n", "\n  b \n\t\t\t\n xa\na ax\n\ta   x  \n" },
    { "\nxb\n \ta  x\t \nb\t \na   \n  \nxb   a \t \n   a\n", 8, "\nxb\n        a  x     \nb        \na   \n  \nxb   a   \n   a\n", "\nxb\n        a  x\t \nb\t \na   \n  \nxb   a \t \n   a\n", "\nxb\n\ta  x\t \nb\t \na   \n  \nxb   a \t \n   a\n", "\nxb\n\ta  x\t \nb\t \na   \n  \nxb   a\t \n   a\n" },
    { "x \t  b    \t  x   \n\t\t  b\t \tb\n", 4, "x     b       x   \n          b     b\n", "x \t  b    \t  x   \n          b\t \tb\n", "x \t  b    \t  x   \n\t\t  b\t \tb\n", "x\t  b\t\t  x\t  \n\t\t  b\t\tb\n" },
    { "\t \t  \txx\n b\nb  \t\nba \t\tb axb b\n", 8, "                        xx\n b\nb       \nba              b axb b\n", "                        xx\n b\nb  \t\nba \t\tb axb b\n", "\t\t\txx\n b\nb  \t\nba \t\tb axb b\n", "\t\t\txx\n b\nb\t\nba\t\tb axb b\n" },
    { "a x \t \n\t ba\n\n ba   \txxb\n", 1, "a x   \n  ba\n\n ba    xxb\n", "a x \t \n  ba\n\n ba   \txxb\n", "a x \t \n\t\tba\n\n\tba   \txxb\n", "a x\t\t\t\n\t\tba\n\n\tba\t\t\t\txxb\n" },
    { "ba\tb\naba  ba  a\t b\n \ta \n", 4, "ba  b\naba  ba  a   b\n    a \n", "ba\tb\naba  ba  a\t b\n    a \n", "ba\tb\naba  ba  a\t b\n\ta \n", "ba\tb\naba\t ba\t a\t b\n\ta \n" },
    { " \n", 5, " \n", " \n", " \n", " \n" },
    { " \t  a  \nax \n\n x\n\nx\n    a    b \n", 5, "       a  \nax \n\n x\n\nx\n    a    b \n", "       a  \nax \n\n x\n\nx\n    a    b \n", "\t  a  \nax \n\n x\n\nx\n    a    b \n", "\t  a\t\nax \n\n x\n\nx\n    a    b \n" },
    { "xb \t\n", 4, "xb  \n", "xb \t\n", "xb \t\n", "xb\t\n" },
    { "ax\n\t\t \n\tx x\t bbb\n  xx a aa xa\n", 8, "ax\n                 \n        x x      bbb\n  xx a aa xa\n", "ax\n                 \n        x x\t bbb\n  xx a aa xa\n", "ax\n\t\t \n\tx x\t bbb\n  xx a aa xa\n", "ax\n\t\t \n\tx x\t bbb\n  xx a aa xa\n" },
    { "bxxxa ab\t\nx\nabx  x \nb  a a \naba\n \t\n", 8, "bxxxa ab        \nx\nabx  x \nb  a a \naba\n        \n", "bxxxa ab\t\nx\nabx  x \nb  a a \naba\n        \n", "bxxxa ab\t\nx\nabx  x \nb  a a \naba\n\t\n", "bxxxa ab\t\nx\nabx  x \nb  a a \naba\n\t\n" },
    { " xa\nb x\n\t \n bab\t a \naba x \nba\n", 5, " xa\nb x\n      \n bab  a \naba x \nba\n", " xa\nb x\n      \n bab\t a \naba x \nba\n", " xa\nb x\n\t \n bab\t a \naba x \nba\n", " xa\nb x\n\t \n bab\t a \naba x \nba\n" },
    { "a  b\t\n x  \n", 1, "a  b \n x  \n", "a  b\t\n x  \n", "a  b\t\n\tx  \n", "a\t\tb\t\n\tx\t\t\n" },
    { " \t  \t b x\t\t   a ba \na \tx  xa\tbba\t\n", 4, "         b x           a ba \na   x  xa   bba \n", "         b x\t\t   a ba \na \tx  xa\tbba\t\n", "\t\t b x\t\t   a ba \na \tx  xa\tbba\t\n", "\t\t b x\t\t   a ba \na\tx  xa\tbba\t\n" },
    { "b \nxab\t  b\t  ab\n b a\n  x\taaa ax\t \na\t\n", 4, "b \nxab   b   ab\n b a\n  x aaa ax   \na   \n", "b \nxab\t  b\t  ab\n b a\n  x\taaa ax\t \na\t\n", "b \nxab\t  b\t  ab\n b a\n  x\taaa ax\t \na\t\n", "b \nxab\t  b\t  ab\n b a\n  x\taaa ax\t \na\t\n" },
    { "bbbax\n", 3, "bbbax\n", "bbbax\n", "bbbax\n", "bbbax\n" },
    { "ba\nxbaa\n\n \n", 3, "ba\nxbaa\n\n \n", "ba\nxbaa\n\n \n", "ba\nxbaa\n\n \n", "ba\nxbaa\n\n \n" },
    { " \nxbb \n   \naa  b  \n    a\ta  a x \n", 8, " \nxbb \n   \naa  b  \n    a   a  a x \n", " \nxbb \n   \naa  b  \n    a\ta  a x \n", " \nxbb \n   \naa  b  \n    a\ta  a x \n", " \nxbb \n   \naa  b  \n    a\ta  a x \n" },
    { "xax\n\n \n  b ba bb \n", 3, "xax\n\n \n  b ba bb \n", "xax\n\n \n  b ba bb \n", "xax\n\n \n  b ba bb \n", "xax\n\n \n  b ba bb \n" },
    { "\txx\t \n", 8, "        xx       \n", "        xx\t \n", "\txx\t \n", "\txx\t \n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "x x\t \n\n\n", 4, "x x  \n\n\n", "x x\t \n\n\n", "x x\t \n\n\n", "x x\t \n\n\n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "    \n\t  \n  a\n", 8, "    \n          \n  a\n", "    \n          \n  a\n", "    \n\t  \n  a\n", "    \n\t  \n  a\n" },
    { "b x xx\tx \t\nx a\n x \n\n\nax ba a\nbbb\tx \n", 1, "b x xx x  \nx a\n x \n\n\nax ba a\nbbb x \n", "b x xx\tx \t\nx a\n x \n\n\nax ba a\nbbb\tx \n", "b x xx\tx \t\nx a\n\tx \n\n\nax ba a\nbbb\tx \n", "b x xx\tx\t\t\nx a\n\tx \n\n\nax ba a\nbbb\tx \n" },
    { " a \n  \t   \na\t  bbx  xbaa\nx\tb\tab x  \n", 8, " a \n           \na         bbx  xbaa\nx       b       ab x  \n", " a \n           \na\t  bbx  xbaa\nx\tb\tab x  \n", " a \n\t   \na\t  bbx  xbaa\nx\tb\tab x  \n", " a \n\t   \na\t  bbx  xbaa\nx\tb\tab x  \n" },
    { "b\nxa\t \t\t\n       a\n\n  \na abbb \n", 1, "b\nxa    \n       a\n\n  \na abbb \n", "b\nxa\t \t\t\n       a\n\n  \na abbb \n", "b\nxa\t \t\t\n\t\t\t\t\t\t\ta\n\n\t\t\na abbb \n", "b\nxa\t\t\t\t\n\t\t\t\t\t\t\ta\n\n\t\t\na abbb \n" },
    { "\nbba\n\t\t\nb x\t\t  \t\na xa    b\n", 3, "\nbba\n      \nb x         \na xa    b\n", "\nbba\n      \nb x\t\t  \t\na xa    b\n", "\nbba\n\t\t\nb x\t\t  \t\na xa    b\n", "\nbba\n\t\t\nb x\t\t\t\na xa\t  b\n" },
    { "x\n\t\n\n \tx\tx \n a\n", 3, "x\n   \n\n   x  x \n a\n", "x\n   \n\n   x\tx \n a\n", "x\n\t\n\n\tx\tx \n a\n", "x\n\t\n\n\tx\tx \n a\n" },
    { " \n\n xab\nb\n", 1, " \n\n xab\nb\n", " \n\n xab\nb\n", "\t\n\n\txab\nb\n", "\t\n\n\txab\nb\n" },
    { "  b xb \t  aax \n", 3, "  b xb     aax \n", "  b xb \t  aax \n", "  b xb \t  aax \n", "  b xb\t  aax \n" },
    { "\n \n", 1, "\n \n", "\n \n", "\n\t\n", "\n\t\n" },
    { "a \nx  axb\n  x\nba a\n\t\n", 3, "a \nx  axb\n  x\nba a\n   \n", "a \nx  axb\n  x\nba a\n   \n", "a \nx  axb\n  x\nba a\n\t\n", "a \nx\taxb\n  x\nba a\n\t\n" },
    { "  xxa \n \n\tx bbb\tx ab\t aa \n", 8, "  xxa \n \n        x bbb   x ab     aa \n", "  xxa \n \n        x bbb\tx ab\t aa \n", "  xxa \n \n\tx bbb\tx ab\t aa \n", "  xxa \n \n\tx bbb\tx ab\t aa \n" },
    { " b  xb\n", 8, " b  xb\n", " b  xb\n", " b  xb\n", " b  xb\n" },
    { " a   b\naxx   \t  \t \t  \n", 8, " a   b\naxx                       \n", " a   b\naxx   \t  \t \t  \n", " a   b\naxx   \t  \t \t  \n", " a   b\naxx\t\t\t  \n" },
    { "  a\tbaa\n", 8, "  a     baa\n", "  a\tbaa\n", "  a\tbaa\n", "  a\tbaa\n" },
    { "xabxb \tb\tx ba   a bax \t\tx \n \n", 8, "xabxb   b       x ba   a bax            x \n \n", "xabxb \tb\tx ba   a bax \t\tx \n \n", "xabxb \tb\tx ba   a bax \t\tx \n \n", "xabxb\tb\tx ba   a bax\t\tx \n \n" },
    { "a\t  \tx xb\n   b b\nx\n", 8, "a               x xb\n   b b\nx\n", "a\t  \tx xb\n   b b\nx\n", "a\t  \tx xb\n   b b\nx\n", "a\t\tx xb\n   b b\nx\n" },
    { "  \t \nab \n\nx b\n     \t\t \t\n", 4, "     \nab \n\nx b\n                \n", "     \nab \n\nx b\n                \n", "\t \nab \n\nx b\n\t\t\t\t\n", "\t \nab \n\nx b\n\t\t\t\t\n" },
    { "  \t   xab\n\n\tab     \n\nax xb\t\n", 8, "           xab\n\n        ab     \n\nax xb   \n", "           xab\n\n        ab     \n\nax xb\t\n", "\t   xab\n\n\tab     \n\nax xb\t\n", "\t   xab\n\n\tab     \n\nax xb\t\n" },
    { "\nxb\n b   x\t\t \t\ta axa b  \t\ta aa  bbxxx \n", 5, "\nxb\n b   x                   a axa b        a aa  bbxxx \n", "\nxb\n b   x\t\t \t\ta axa b  \t\ta aa  bbxxx \n", "\nxb\n b   x\t\t \t\ta axa b  \t\ta aa  bbxxx \n", "\nxb\n b\tx\t\t\t\ta axa b\t\ta aa\t bbxxx \n" },
    { " \tb \na x \n\n  \n \na \t b\tb \txxx \n", 8, "        b \na x \n\n  \n \na        b      b       xxx \n", "        b \na x \n\n  \n \na \t b\tb \txxx \n", "\tb \na x \n\n  \n \na \t b\tb \txxx \n", "\tb \na x \n\n  \n \na\t b\tb\txxx \n" },
    { " \txxx abxb \n", 3, "   xxx abxb \n", "   xxx abxb \n", "\txxx abxb \n", "\txxx abxb \n" },
    { "x b  b\nb bx\t xx\n \t\n \t xb\n a \na  bb b\n\n\n", 8, "x b  b\nb bx     xx\n        \n         xb\n a \na  bb b\n\n\n", "x b  b\nb bx\t xx\n        \n         xb\n a \na  bb b\n\n\n", "x b  b\nb bx\t xx\n\t\n\t xb\n a \na  bb b\n\n\n", "x b  b\nb bx\t xx\n\t\n\t xb\n a \na  bb b\n\n\n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { " \txx\tba\t    \nb\n b \tb\t b \t \t  x \n  a\t\n", 4, "    xx  ba      \nb\n b  b    b        x \n  a \n", "    xx\tba\t    \nb\n b \tb\t b \t \t  x \n  a\t\n", "\txx\tba\t    \nb\n b \tb\t b \t \t  x \n  a\t\n", "\txx\tba\t\t\nb\n b\tb\t b\t\t  x \n  a\t\n" },
    { "x\t\n    \t \t\t\n", 4, "x   \n                \n", "x\t\n                \n", "x\t\n\t\t\t\t\n", "x\t\n\t\t\t\t\n" },
    { "     \t\tbb\t  aa\n \t\n\n  b \n  b\t xax\n", 1, "       bb   aa\n  \n\n  b \n  b  xax\n", "       bb\t  aa\n  \n\n  b \n  b\t xax\n", "\t\t\t\t\t\t\tbb\t  aa\n\t\t\n\n\t\tb \n\t\tb\t xax\n", "\t\t\t\t\t\t\tbb\t\t\taa\n\t\t\n\n\t\tb \n\t\tb\t\txax\n" },
    { "\t\n", 8, "        \n", "        \n", "\t\n", "\t\n" },
    { "  \t \tb\tba\n\na\t \t\ta\n", 4, "        b   ba\n\na           a\n", "        b\tba\n\na\t \t\ta\n", "\t\tb\tba\n\na\t \t\ta\n", "\t\tb\tba\n\na\t\t\ta\n" },
    { "abax ax\na\nb    \n", 3, "abax ax\na\nb    \n", "abax ax\na\nb    \n", "abax ax\na\nb    \n", "abax ax\na\nb\t  \n" },
    { "\n", 5, "\n", "\n", "\n", "\n" },
    { "b a\n a\n", 1, "b a\n a\n", "b a\n a\n", "b a\n\ta\n", "b a\n\ta\n" },
    { " bb\txxa\n  b ax \txx b  a\nx \n", 1, " bb xxa\n  b ax  xx b  a\nx \n", " bb\txxa\n  b ax \txx b  a\nx \n", "\tbb\txxa\n\t\tb ax \txx b  a\nx \n", "\tbb\txxa\n\t\tb ax\t\txx b\t\ta\nx \n" },
    { " x   \t\nx  \n  \taa a\n   a\n \n \t \n", 1, " x    \nx  \n   aa a\n   a\n \n   \n", " x   \t\nx  \n   aa a\n   a\n \n   \n", "\tx   \t\nx  \n\t\t\taa a\n\t\t\ta\n\t\n\t\t\t\n", "\tx\t\t\t\t\nx\t\t\n\t\t\taa a\n\t\t\ta\n\t\n\t\t\t\n" },
    { " ba aa \ta  b\t\tb\nba \n", 5, " ba aa    a  b      b\nba \n", " ba aa \ta  b\t\tb\nba \n", " ba aa \ta  b\t\tb\nba \n", " ba aa\ta  b\t\tb\nba \n" },
    { "   xx xb\n\naax  \n", 5, "   xx xb\n\naax  \n", "   xx xb\n\naax  \n", "   xx xb\n\naax  \n", "   xx xb\n\naax\t\n" },
    { "a\txa aaab  \t \n \n\na  x\n", 8, "a       xa aaab          \n \n\na  x\n", "a\txa aaab  \t \n \n\na  x\n", "a\txa aaab  \t \n \n\na  x\n", "a\txa aaab\t\t \n \n\na  x\n" },
    { "x\n  xa    \nbbx   x x \n  x\t\n", 4, "x\n  xa    \nbbx   x x \n  x \n", "x\n  xa    \nbbx   x x \n  x\t\n", "x\n  xa    \nbbx   x x \n  x\t\n", "x\n  xa\t\nbbx\t  x x \n  x\t\n" },
    { " \taa  b\t  b\t ax  a x  x\n b\t xa  \n", 4, "    aa  b     b  ax  a x  x\n b   xa  \n", "    aa  b\t  b\t ax  a x  x\n b\t xa  \n", "\taa  b\t  b\t ax  a x  x\n b\t xa  \n", "\taa\tb\t  b\t ax\t a x  x\n b\t xa\t \n" },
    { "\t xa bbx\n\na  \ta  \n\txb x \n\t a\n \t \nb ab \n", 3, "    xa bbx\n\na     a  \n   xb x \n    a\n    \nb ab \n", "    xa bbx\n\na  \ta  \n   xb x \n    a\n    \nb ab \n", "\t xa bbx\n\na  \ta  \n\txb x \n\t a\n\t \nb ab \n", "\t xa bbx\n\na\t\ta\t\n\txb x \n\t a\n\t \nb ab \n" },
    { "a\ta\n  bx  aabba  \t\t b x\n", 8, "a       a\n  bx  aabba              b x\n", "a\ta\n  bx  aabba  \t\t b x\n", "a\ta\n  bx  aabba  \t\t b x\n", "a\ta\n  bx  aabba\t\t b x\n" },
    { "\t x\n\na a\t\tab\t aa \n  b xabxxb  x\t\n", 8, "         x\n\na a             ab       aa \n  b xabxxb  x   \n", "         x\n\na a\t\tab\t aa \n  b xabxxb  x\t\n", "\t x\n\na a\t\tab\t aa \n  b xabxxb  x\t\n", "\t x\n\na a\t\tab\t aa \n  b xabxxb  x\t\n" },
    { "\n xxba\t aa\n\txx b \nb\nab  ba \tx   \t  bb\n", 8, "\n xxba    aa\n        xx b \nb\nab  ba  x         bb\n", "\n xxba\t aa\n        xx b \nb\nab  ba \tx   \t  bb\n", "\n xxba\t aa\n\txx b \nb\nab  ba \tx   \t  bb\n", "\n xxba\t aa\n\txx b \nb\nab  ba\tx\t  bb\n" },
    { "x\n", 3, "x\n", "x\n", "x\n", "x\n" },
    { "bb \nbx\n", 1, "bb \nbx\n", "bb \nbx\n", "bb \nbx\n", "bb \nbx\n" },
    { "  bb \nb  \t\n", 8, "  bb \nb       \n", "  bb \nb  \t\n", "  bb \nb  \t\n", "  bb \nb\t\n" },
    { "   aaxx xa\na  xb x\n", 5, "   aaxx xa\na  xb x\n", "   aaxx xa\na  xb x\n", "   aaxx xa\na  xb x\n", "   aaxx xa\na  xb x\n" },
    { "b\t\t  a\n\naxbxb \t \n", 3, "b       a\n\naxbxb     \n", "b\t\t  a\n\naxbxb \t \n", "b\t\t  a\n\naxbxb \t \n", "b\t\t  a\n\naxbxb\t\t \n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "bb\ta xx x  \tx b   \t ax  b \t  \n", 5, "bb   a xx x    x b        ax  b      \n", "bb\ta xx x  \tx b   \t ax  b \t  \n", "bb\ta xx x  \tx b   \t ax  b \t  \n", "bb\ta xx x\tx b\t\t ax\tb\t  \n" },
    { "\n \nbb\tb\n", 3, "\n \nbb b\n", "\n \nbb\tb\n", "\n \nbb\tb\n", "\n \nbb\tb\n" },
    { "a\taa\t   \nxx \t \t \n", 1, "a aa    \nxx     \n", "a\taa\t   \nxx \t \t \n", "a\taa\t   \nxx \t \t \n", "a\taa\t\t\t\t\nxx\t\t\t\t\t\n" },
    { " x\n  ba  aba \n\t\nb\tx\ta\n", 3, " x\n  ba  aba \n   \nb  x  a\n", " x\n  ba  aba \n   \nb\tx\ta\n", " x\n  ba  aba \n\t\nb\tx\ta\n", " x\n  ba\taba \n\t\nb\tx\ta\n" },
    { " ab b\n", 4, " ab b\n", " ab b\n", " ab b\n", " ab b\n" },
    { " \t x  x\n\t b\n\n \n\n   bab\t  x  \n", 8, "         x  x\n         b\n\n \n\n   bab    x  \n", "         x  x\n         b\n\n \n\n   bab\t  x  \n", "\t x  x\n\t b\n\n \n\n   bab\t  x  \n", "\t x  x\n\t b\n\n \n\n   bab\t  x  \n" },
    { "  b\tx\n\nxbxb a\n abb  b\t   a\n", 3, "  b   x\n\nxbxb a\n abb  b     a\n", "  b\tx\n\nxbxb a\n abb  b\t   a\n", "  b\tx\n\nxbxb a\n abb  b\t   a\n", "  b\tx\n\nxbxb a\n abb\tb\t\ta\n" },
    { "b \n\t\nx aa  \n \t\tba\t\t\n", 8, "b \n        \nx aa  \n                ba              \n", "b \n        \nx aa  \n                ba\t\t\n", "b \n\t\nx aa  \n\t\tba\t\t\n", "b \n\t\nx aa  \n\t\tba\t\t\n" },
    { " \nx\nb\ta b  x  \n", 5, " \nx\nb    a b  x  \n", " \nx\nb\ta b  x  \n", " \nx\nb\ta b  x  \n", " \nx\nb\ta b\tx  \n" },
    { "xba\n     xb x   \t \n", 3, "xba\n     xb x       \n", "xba\n     xb x   \t \n", "xba\n\t  xb x   \t \n", "xba\n\t  xb x\t\t \n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "b\n  \nx \t b \t\n    xa \tb\t ax \t ba\nx\t  \n", 8, "b\n  \nx        b      \n    xa  b        ax      ba\nx         \n", "b\n  \nx \t b \t\n    xa \tb\t ax \t ba\nx\t  \n", "b\n  \nx \t b \t\n    xa \tb\t ax \t ba\nx\t  \n", "b\n  \nx\t b\t\n    xa\tb\t ax\t ba\nx\t  \n" },
    { "b  \n", 1, "b  \n", "b  \n", "b  \n", "b\t\t\n" },
    { "\n", 4, "\n", "\n", "\n", "\n" },
    { "   ba\tab\t\t\n", 1, "   ba ab  \n", "   ba\tab\t\t\n", "\t\t\tba\tab\t\t\n", "\t\t\tba\tab\t\t\n" },
    { " b\nax xx a\t \nba\ta\taa  xax  a\n", 8, " b\nax xx a  \nba      a       aa  xax  a\n", " b\nax xx a\t \nba\ta\taa  xax  a\n", " b\nax xx a\t \nba\ta\taa  xax  a\n", " b\nax xx a\t \nba\ta\taa  xax\t a\n" },
    { " b    \n a x b\nx  \na\n", 3, " b    \n a x b\nx  \na\n", " b    \n a x b\nx  \na\n", " b    \n a x b\nx  \na\n", " b\t\t\n a x b\nx\t\na\n" },
    { "\tbbxx\naa \t \n b\n", 3, "   bbxx\naa     \n b\n", "   bbxx\naa \t \n b\n", "\tbbxx\naa \t \n b\n", "\tbbxx\naa\t\t \n b\n" },
    { "\t\tx\t \t b   x\tx\t   b \n x\tx b \n\txaa a \n", 1, "  x    b   x x    b \n x x b \n xaa a \n", "  x\t \t b   x\tx\t   b \n x\tx b \n xaa a \n", "\t\tx\t \t b   x\tx\t   b \n\tx\tx b \n\txaa a \n", "\t\tx\t\t\t\tb\t\t\tx\tx\t\t\t\tb \n\tx\tx b \n\txaa a \n" },
    { "\n\nx b\nx b bx\t\t\n", 8, "\n\nx b\nx b bx          \n", "\n\nx b\nx b bx\t\t\n", "\n\nx b\nx b bx\t\t\n", "\n\nx b\nx b bx\t\t\n" },
    { "\n\n aa   x aaa\t a\t x\n", 1, "\n\n aa   x aaa  a  x\n", "\n\n aa   x aaa\t a\t x\n", "\n\n\taa   x aaa\t a\t x\n", "\n\n\taa\t\t\tx aaa\t\ta\t\tx\n" },
    { "a  x\t\t  \t  \t\na\tbb\taa bxx\ta\n abaaa   \naba\n", 3, "a  x           \na  bb aa bxx   a\n abaaa   \naba\n", "a  x\t\t  \t  \t\na\tbb\taa bxx\ta\n abaaa   \naba\n", "a  x\t\t  \t  \t\na\tbb\taa bxx\ta\n abaaa   \naba\n", "a\tx\t\t\t\t\na\tbb\taa bxx\ta\n abaaa\t\naba\n" },
    { "  x  \n \n", 3, "  x  \n \n", "  x  \n \n", "  x  \n \n", "  x  \n \n" },
    { " x \t \tba a\t\n\nb\t a b\n", 5, " x        ba a \n\nb     a b\n", " x \t \tba a\t\n\nb\t a b\n", " x \t \tba a\t\n\nb\t a b\n", " x\t\tba a\t\n\nb\t a b\n" },
    { " a \nb    \n  x a\t\n \naa\n", 5, " a \nb    \n  x a     \n \naa\n", " a \nb    \n  x a\t\n \naa\n", " a \nb    \n  x a\t\n \naa\n", " a \nb\t\n  x a\t\n \naa\n" },
    { "\tax \nb  \na \tx b x ax\t\nx\t  \n", 1, " ax \nb  \na  x b x ax \nx   \n", " ax \nb  \na \tx b x ax\t\nx\t  \n", "\tax \nb  \na \tx b x ax\t\nx\t  \n", "\tax \nb\t\t\na\t\tx b x ax\t\nx\t\t\t\n" },
    { " aa\n bx\t x \na\n", 5, " aa\n bx   x \na\n", " aa\n bx\t x \na\n", " aa\n bx\t x \na\n", " aa\n bx\t x \na\n" },
    { "x x   xx \ta  \n xb  b\n\n\t x a \na\txb\n \n", 8, "x x   xx        a  \n xb  b\n\n         x a \na       xb\n \n", "x x   xx \ta  \n xb  b\n\n         x a \na\txb\n \n", "x x   xx \ta  \n xb  b\n\n\t x a \na\txb\n \n", "x x   xx\ta  \n xb  b\n\n\t x a \na\txb\n \n" },
    { "b  \t\n", 4, "b   \n", "b  \t\n", "b  \t\n", "b\t\n" },
    { "\t\txaaa\t\t ba\tb b \nb\n\n\t a   \t\tbb\n  \na\n\n\t\t\n", 4, "        xaaa         ba b b \nb\n\n     a          bb\n  \na\n\n        \n", "        xaaa\t\t ba\tb b \nb\n\n     a   \t\tbb\n  \na\n\n        \n", "\t\txaaa\t\t ba\tb b \nb\n\n\t a   \t\tbb\n  \na\n\n\t\t\n", "\t\txaaa\t\t ba\tb b \nb\n\n\t a\t\t\tbb\n  \na\n\n\t\t\n" },
    { "  \na\n ab  \n\t\nx bb    \n  b\na\n \n", 8, "  \na\n ab  \n        \nx bb    \n  b\na\n \n", "  \na\n ab  \n        \nx bb    \n  b\na\n \n", "  \na\n ab  \n\t\nx bb    \n  b\na\n \n", "  \na\n ab  \n\t\nx bb\t\n  b\na\n \n" },
    { "ab\n \n", 3, "ab\n \n", "ab\n \n", "ab\n \n", "ab\n \n" },
    { " a ab\n\n \nb\n", 8, " a ab\n\n \nb\n", " a ab\n\n \nb\n", " a ab\n\n \nb\n", " a ab\n\n \nb\n" },
    { "xx xb\n\n a\t\n   a\nxbaab aa\t abxxb\n", 4, "xx xb\n\n a  \n   a\nxbaab aa     abxxb\n", "xx xb\n\n a\t\n   a\nxbaab aa\t abxxb\n", "xx xb\n\n a\t\n   a\nxbaab aa\t abxxb\n", "xx xb\n\n a\t\n   a\nxbaab aa\t abxxb\n" },
    { "b ab\t\ta\n", 3, "b ab     a\n", "b ab\t\ta\n", "b ab\t\ta\n", "b ab\t\ta\n" },
    { "x  \n axa a  \na xx\t \tbbaxaxxb \n", 5, "x  \n axa a  \na xx      bbaxaxxb \n", "x  \n axa a  \na xx\t \tbbaxaxxb \n", "x  \n axa a  \na xx\t \tbbaxaxxb \n", "x  \n axa a  \na xx\t\tbbaxaxxb \n" },
    { " x a \n  xx  b\tx \nabx\naaa    \tab \n", 4, " x a \n  xx  b x \nabx\naaa     ab \n", " x a \n  xx  b\tx \nabx\naaa    \tab \n", " x a \n  xx  b\tx \nabx\naaa    \tab \n", " x a \n  xx  b\tx \nabx\naaa\t\tab \n" },
    { " \t\n\n\tx \t\t \t \t   x a\n x   \n", 5, "     \n\n     x                      x a\n x   \n", "     \n\n     x \t\t \t \t   x a\n x   \n", "\t\n\n\tx \t\t \t \t   x a\n x   \n", "\t\n\n\tx\t\t\t\t   x a\n x\t\n" },
    { "   a \txx b  \n\t  \n\n", 1, "   a  xx b  \n   \n\n", "   a \txx b  \n   \n\n", "\t\t\ta \txx b  \n\t\t\t\n\n", "\t\t\ta\t\txx b\t\t\n\t\t\t\n\n" },
    { "\tx\n", 8, "        x\n", "        x\n", "\tx\n", "\tx\n" },
    { "\tbx \txx ab xb  ax \nx\t a\t\t\t\ta    ax  \n", 8, "        bx      xx ab xb  ax \nx        a                              a    ax  \n", "        bx \txx ab xb  ax \nx\t a\t\t\t\ta    ax  \n", "\tbx \txx ab xb  ax \nx\t a\t\t\t\ta    ax  \n", "\tbx\txx ab xb  ax \nx\t a\t\t\t\ta    ax\t \n" },
    { "\t\t\na\n\ta\t \tx\t\naaa\tx xx   a\n\t\t \t b  \n", 8, "                \na\n        a               x       \naaa     x xx   a\n                         b  \n", "                \na\n        a\t \tx\t\naaa\tx xx   a\n                         b  \n", "\t\t\na\n\ta\t \tx\t\naaa\tx xx   a\n\t\t\t b  \n", "\t\t\na\n\ta\t\tx\t\naaa\tx xx   a\n\t\t\t b  \n" },
    { "\t  \taaaa \n b b ab     ba \nx  a \n", 1, "    aaaa \n b b ab     ba \nx  a \n", "    aaaa \n b b ab     ba \nx  a \n", "\t\t\t\taaaa \n\tb b ab     ba \nx  a \n", "\t\t\t\taaaa \n\tb b ab\t\t\t\t\tba \nx\t\ta \n" },
    { "   \n   \n", 8, "   \n   \n", "   \n   \n", "   \n   \n", "   \n   \n" },
    { " x x   \n    b\t a   b     \na \t     \n\nb\n", 4, " x x   \n    b    a   b     \na        \n\nb\n", " x x   \n    b\t a   b     \na \t     \n\nb\n", " x x   \n\tb\t a   b     \na \t     \n\nb\n", " x x   \n\tb\t a\t b\t   \na\t\t \n\nb\n" },
    { "   \t   \nb x \n\n    xbbax x  \n \tax\tb\n", 3, "         \nb x \n\n    xbbax x  \n   ax b\n", "         \nb x \n\n    xbbax x  \n   ax\tb\n", "\t\t\t\nb x \n\n\t xbbax x  \n\tax\tb\n", "\t\t\t\nb x \n\n\t xbbax x\t \n\tax\tb\n" },
    { "bb  a\t \na\ta\tx x aba\nxb\n a ax\t \n\t \n bxxaa\n", 3, "bb  a  \na  a  x x aba\nxb\n a ax  \n    \n bxxaa\n", "bb  a\t \na\ta\tx x aba\nxb\n a ax\t \n    \n bxxaa\n", "bb  a\t \na\ta\tx x aba\nxb\n a ax\t \n\t \n bxxaa\n", "bb\t a\t \na\ta\tx x aba\nxb\n a ax\t \n\t \n bxxaa\n" },
    { " \nab\n   \t\n \t  x\nb\tba\n", 8, " \nab\n        \n          x\nb       ba\n", " \nab\n        \n          x\nb\tba\n", " \nab\n\t\n\t  x\nb\tba\n", " \nab\n\t\n\t  x\nb\tba\n" },
    { "\n xbx\nxaax\n a \n \n", 3, "\n xbx\nxaax\n a \n \n", "\n xbx\nxaax\n a \n \n", "\n xbx\nxaax\n a \n \n", "\n xbx\nxaax\n a \n \n" },
    { "\t a\nbxba\n \n \n", 3, "    a\nbxba\n \n \n", "    a\nbxba\n \n \n", "\t a\nbxba\n \n \n", "\t a\nbxba\n \n \n" },
    { "b\t\t\nb xxaab\t \n", 8, "b               \nb xxaab  \n", "b\t\t\nb xxaab\t \n", "b\t\t\nb xxaab\t \n", "b\t\t\nb xxaab\t \n" },
    { "\tx\t     \t \nx  xa \n      \na\n", 4, "    x            \nx  xa \n      \na\n", "    x\t     \t \nx  xa \n      \na\n", "\tx\t     \t \nx  xa \n\t  \na\n", "\tx\t\t\t \nx  xa \n\t  \na\n" },
    { "a\n\n x  \tb\txaxa\n \n", 8, "a\n\n x      b       xaxa\n \n", "a\n\n x  \tb\txaxa\n \n", "a\n\n x  \tb\txaxa\n \n", "a\n\n x\tb\txaxa\n \n" },
    { " ba   bx\n", 4, " ba   bx\n", " ba   bx\n", " ba   bx\n", " ba\t  bx\n" },
    { "b\t\n\n \n  x xa\n\n\n x\t \t a  \n b a ax\n\n  \n", 8, "b       \n\n \n  x xa\n\n\n x               a  \n b a ax\n\n  \n", "b\t\n\n \n  x xa\n\n\n x\t \t a  \n b a ax\n\n  \n", "b\t\n\n \n  x xa\n\n\n x\t \t a  \n b a ax\n\n  \n", "b\t\n\n \n  x xa\n\n\n x\t\t a  \n b a ax\n\n  \n" },
    { "b\nba\na b    \t\n   x\t\n", 8, "b\nba\na b     \n   x    \n", "b\nba\na b    \t\n   x\t\n", "b\nba\na b    \t\n   x\t\n", "b\nba\na b\t\n   x\t\n" },
    { "   ab\t\na    \na\t\t\n  \n", 4, "   ab   \na    \na       \n  \n", "   ab\t\na    \na\t\t\n  \n", "   ab\t\na    \na\t\t\n  \n", "   ab\t\na\t \na\t\t\n  \n" },
    { "  \nxa b \n\nb xbx \n \naa   aa\t     \nb    \n", 8, "  \nxa b \n\nb xbx \n \naa   aa      \nb    \n", "  \nxa b \n\nb xbx \n \naa   aa\t     \nb    \n", "  \nxa b \n\nb xbx \n \naa   aa\t     \nb    \n", "  \nxa b \n\nb xbx \n \naa   aa\t     \nb    \n" },
    { " \n a\n", 3, " \n a\n", " \n a\n", " \n a\n", " \n a\n" },
    { " \n  \n", 1, " \n  \n", " \n  \n", "\t\n\t\t\n", "\t\n\t\t\n" },
    { "\t \n\t\n  b a\t x\t \tax b\n", 3, "    \n   \n  b a  x    ax b\n", "    \n   \n  b a\t x\t \tax b\n", "\t \n\t\n  b a\t x\t \tax b\n", "\t \n\t\n  b a\t x\t\tax b\n" },
    { " ba\n", 1, " ba\n", " ba\n", "\tba\n", "\tba\n" },
    { "xx x\n\taxaa\t  x\t\t \t  \n \n x   \ta\nb a a\n", 8, "xx x\n        axaa      x                       \n \n x      a\nb a a\n", "xx x\n        axaa\t  x\t\t \t  \n \n x   \ta\nb a a\n", "xx x\n\taxaa\t  x\t\t \t  \n \n x   \ta\nb a a\n", "xx x\n\taxaa\t  x\t\t\t  \n \n x\ta\nb a a\n" },
    { " \n\n   \n  ab a \n", 1, " \n\n   \n  ab a \n", " \n\n   \n  ab a \n", "\t\n\n\t\t\t\n\t\tab a \n", "\t\n\n\t\t\t\n\t\tab a \n" },
    { "aa\n  \nb  a b \t\n\nax abax\tb \t b xaxba\n\t\t\n", 4, "aa\n  \nb  a b  \n\nax abax b    b xaxba\n        \n", "aa\n  \nb  a b \t\n\nax abax\tb \t b xaxba\n        \n", "aa\n  \nb  a b \t\n\nax abax\tb \t b xaxba\n\t\t\n", "aa\n  \nb  a b\t\n\nax abax\tb\t b xaxba\n\t\t\n" },
    { " b\n   xb\n", 5, " b\n   xb\n", " b\n   xb\n", " b\n   xb\n", " b\n   xb\n" },
    { "x \n aabxa\n", 3, "x \n aabxa\n", "x \n aabxa\n", "x \n aabxa\n", "x \n aabxa\n" },
    { "a\n     x x  \n x \n\nb a x \n \t bax   b ba\n", 4, "a\n     x x  \n x \n\nb a x \n     bax   b ba\n", "a\n     x x  \n x \n\nb a x \n     bax   b ba\n", "a\n\t x x  \n x \n\nb a x \n\t bax   b ba\n", "a\n\t x x  \n x \n\nb a x \n\t bax   b ba\n" },
    { "x  \n\tb\t\t\t\n\tax\t  xa x\n  \n \t\t \n", 8, "x  \n        b                       \n        ax        xa x\n  \n                 \n", "x  \n        b\t\t\t\n        ax\t  xa x\n  \n                 \n", "x  \n\tb\t\t\t\n\tax\t  xa x\n  \n\t\t \n", "x  \n\tb\t\t\t\n\tax\t  xa x\n  \n\t\t \n" },
    { " b \n\taa  \nx   x   xb a b  \n", 3, " b \n   aa  \nx   x   xb a b  \n", " b \n   aa  \nx   x   xb a b  \n", " b \n\taa  \nx   x   xb a b  \n", " b \n\taa\t \nx\t x\t  xb a b\t \n" },
    { "  \tx ba  bb \n  \n abb \txx  \txa\n", 8, "        x ba  bb \n  \n abb    xx      xa\n", "        x ba  bb \n  \n abb \txx  \txa\n", "\tx ba  bb \n  \n abb \txx  \txa\n", "\tx ba  bb \n  \n abb\txx\txa\n" },
    { "  x\n ba\t\n", 3, "  x\n ba   \n", "  x\n ba\t\n", "  x\n ba\t\n", "  x\n ba\t\n" },
    { " a   a\nxx \ta\n\t \t b\t\nxb  x\n\n  \nbx \n", 3, " a   a\nxx    a\n       b \nxb  x\n\n  \nbx \n", " a   a\nxx \ta\n       b\t\nxb  x\n\n  \nbx \n", " a   a\nxx \ta\n\t\t b\t\nxb  x\n\n  \nbx \n", " a\t  a\nxx\t\ta\n\t\t b\t\nxb\t x\n\n  \nbx \n" },
    { "bx\n", 3, "bx\n", "bx\n", "bx\n", "bx\n" },
    { "b \t\n b xx  b\n \t\nx\t\n  bb\n \t \nx  xx bx \n", 3, "b  \n b xx  b\n   \nx  \n  bb\n    \nx  xx bx \n", "b \t\n b xx  b\n   \nx\t\n  bb\n    \nx  xx bx \n", "b \t\n b xx  b\n\t\nx\t\n  bb\n\t \nx  xx bx \n", "b\t\n b xx\t b\n\t\nx\t\n  bb\n\t \nx\txx bx \n" },
    { "\n", 4, "\n", "\n", "\n", "\n" },
    { " b\nab \ta  b\t \nb   x     b\nb \n", 4, " b\nab  a  b     \nb   x     b\nb \n", " b\nab \ta  b\t \nb   x     b\nb \n", " b\nab \ta  b\t \nb   x     b\nb \n", " b\nab\ta  b\t \nb\tx\t  b\nb \n" },
    { "x \t x\n\tx a\nb\n\t x\tbx b\n", 8, "x        x\n        x a\nb\n         x      bx b\n", "x \t x\n        x a\nb\n         x\tbx b\n", "x \t x\n\tx a\nb\n\t x\tbx b\n", "x\t x\n\tx a\nb\n\t x\tbx b\n" },
    { " \t \n", 3, "    \n", "    \n", "\t \n", "\t \n" },
    { " \n  \n \t\nb a \t\n", 3, " \n  \n   \nb a   \n", " \n  \n   \nb a \t\n", " \n  \n\t\nb a \t\n", " \n  \n\t\nb a\t\n" },
    { " b \t\t ba \tb \n", 8, " b               ba     b \n", " b \t\t ba \tb \n", " b \t\t ba \tb \n", " b\t\t ba\tb \n" },
    { "b    \n ax x  abb\t\n", 8, "b    \n ax x  abb      \n", "b    \n ax x  abb\t\n", "b    \n ax x  abb\t\n", "b    \n ax x  abb\t\n" },
    { "\txb x\t\t\nx\n\n x\t   \nbx\n", 8, "        xb x            \nx\n\n x         \nbx\n", "        xb x\t\t\nx\n\n x\t   \nbx\n", "\txb x\t\t\nx\n\n x\t   \nbx\n", "\txb x\t\t\nx\n\n x\t   \nbx\n" },
    { "\n\tb ba\t axxb\txb \nab\t\ta  \n  ab \t\t ab \n", 8, "\n        b ba     axxb   xb \nab              a  \n  ab             ab \n", "\n        b ba\t axxb\txb \nab\t\ta  \n  ab \t\t ab \n", "\n\tb ba\t axxb\txb \nab\t\ta  \n  ab \t\t ab \n", "\n\tb ba\t axxb\txb \nab\t\ta  \n  ab\t\t ab \n" },
    { "\t  xxb  \n a\n", 5, "       xxb  \n a\n", "       xxb  \n a\n", "\t  xxb  \n a\n", "\t  xxb  \n a\n" },
    { "   bab axaax x\n ba\n", 8, "   bab axaax x\n ba\n", "   bab axaax x\n ba\n", "   bab axaax x\n ba\n", "   bab axaax x\n ba\n" },
    { "b \n \taxxb \t\n\nx\t\nax  \t    x\n", 8, "b \n        axxb    \n\nx       \nax          x\n", "b \n        axxb \t\n\nx\t\nax  \t    x\n", "b \n\taxxb \t\n\nx\t\nax  \t    x\n", "b \n\taxxb\t\n\nx\t\nax\t    x\n" },
    { "x\t\n", 1, "x \n", "x\t\n", "x\t\n", "x\t\n" },
    { " b ab\t\nbb\nx  bbb ax x\n \n \t \txxa \na\n", 4, " b ab   \nbb\nx  bbb ax x\n \n        xxa \na\n", " b ab\t\nbb\nx  bbb ax x\n \n        xxa \na\n", " b ab\t\nbb\nx  bbb ax x\n \n\t\txxa \na\n", " b ab\t\nbb\nx  bbb ax x\n \n\t\txxa \na\n" },
    { "\n\t \t\naa\n\t \t \ta\t\na\naa bxa\nb \t a\n \t   \n xa\n", 8, "\n                \naa\n                        a       \na\naa bxa\nb        a\n           \n xa\n", "\n                \naa\n                        a\t\na\naa bxa\nb \t a\n           \n xa\n", "\n\t\t\naa\n\t\t\ta\t\na\naa bxa\nb \t a\n\t   \n xa\n", "\n\t\t\naa\n\t\t\ta\t\na\naa bxa\nb\t a\n\t   \n xa\n" },
    { "\t   xab \t \na \t  \n  b \n\nb  \nba\n \t  b\n", 8, "           xab   \na         \n  b \n\nb  \nba\n          b\n", "           xab \t \na \t  \n  b \n\nb  \nba\n          b\n", "\t   xab \t \na \t  \n  b \n\nb  \nba\n\t  b\n", "\t   xab\t \na\t  \n  b \n\nb  \nba\n\t  b\n" },
    { " x\t b\t \n\ta \t\t  a\n\n\n\n\tab\n\n   \n", 5, " x    b    \n     a           a\n\n\n\n     ab\n\n   \n", " x\t b\t \n     a \t\t  a\n\n\n\n     ab\n\n   \n", " x\t b\t \n\ta \t\t  a\n\n\n\n\tab\n\n   \n", " x\t b\t \n\ta\t\t  a\n\n\n\n\tab\n\n   \n" },
    { "\n x b\nb  a b \tb\t   \n    b\n", 5, "\n x b\nb  a b    b       \n    b\n", "\n x b\nb  a b \tb\t   \n    b\n", "\n x b\nb  a b \tb\t   \n    b\n", "\n x b\nb  a b\tb\t   \n    b\n" },
    { " \txb\n\t b\tb\n\t\nx bb b\t\n", 5, "     xb\n      b   b\n     \nx bb b    \n", "     xb\n      b\tb\n     \nx bb b\t\n", "\txb\n\t b\tb\n\t\nx bb b\t\n", "\txb\n\t b\tb\n\t\nx bb b\t\n" },
    { "b\tb  x  \n b\n   xba\na\na  x\n\t x aa\n\na  \t\n", 8, "b       b  x  \n b\n   xba\na\na  x\n         x aa\n\na       \n", "b\tb  x  \n b\n   xba\na\na  x\n         x aa\n\na  \t\n", "b\tb  x  \n b\n   xba\na\na  x\n\t x aa\n\na  \t\n", "b\tb  x  \n b\n   xba\na\na  x\n\t x aa\n\na\t\n" },
    { "\tb \n  a a x\n", 4, "    b \n  a a x\n", "    b \n  a a x\n", "\tb \n  a a x\n", "\tb \n  a a x\n" },
    { "  xb     b   \n", 8, "  xb     b   \n", "  xb     b   \n", "  xb     b   \n", "  xb\t b   \n" },
    { "b bxxx\n  \ta\tb\nx x   bxba\n \tx\n \tb\n", 5, "b bxxx\n     a    b\nx x   bxba\n     x\n     b\n", "b bxxx\n     a\tb\nx x   bxba\n     x\n     b\n", "b bxxx\n\ta\tb\nx x   bxba\n\tx\n\tb\n", "b bxxx\n\ta\tb\nx x\t bxba\n\tx\n\tb\n" },
    { "b x\nx\t\t \nb  \n\t\tb \ta b\n", 5, "b x\nx          \nb  \n          b    a b\n", "b x\nx\t\t \nb  \n          b \ta b\n", "b x\nx\t\t \nb  \n\t\tb \ta b\n", "b x\nx\t\t \nb  \n\t\tb\ta b\n" },
    { "\tbb\t\naab a\ta b\nx b\n", 5, "     bb   \naab a     a b\nx b\n", "     bb\t\naab a\ta b\nx b\n", "\tbb\t\naab a\ta b\nx b\n", "\tbb\t\naab a\ta b\nx b\n" },
    { "  \n\n", 8, "  \n\n", "  \n\n", "  \n\n", "  \n\n" },
    { "b  \t ax\n\na a\t\n \nb xx  \n", 4, "b    ax\n\na a \n \nb xx  \n", "b  \t ax\n\na a\t\n \nb xx  \n", "b  \t ax\n\na a\t\n \nb xx  \n", "b\t ax\n\na a\t\n \nb xx  \n" },
    { "a\t  \tb \t \n\n  a\n  \t  a\nxa\t \nb   xa \n", 1, "a    b   \n\n  a\n     a\nxa  \nb   xa \n", "a\t  \tb \t \n\n  a\n     a\nxa\t \nb   xa \n", "a\t  \tb \t \n\n\t\ta\n\t\t\t\t\ta\nxa\t \nb   xa \n", "a\t\t\t\tb\t\t\t\n\n\t\ta\n\t\t\t\t\ta\nxa\t\t\nb\t\t\txa \n" },
    { " \t a x \t\naxxbax\n", 3, "    a x  \naxxbax\n", "    a x \t\naxxbax\n", "\t a x \t\naxxbax\n", "\t a x\t\naxxbax\n" },
    { " \ta bx  x\n", 8, "        a bx  x\n", "        a bx  x\n", "\ta bx  x\n", "\ta bx  x\n" },
    { "xb xbx   \na\nb\n   \n  b\n", 1, "xb xbx   \na\nb\n   \n  b\n", "xb xbx   \na\nb\n   \n  b\n", "xb xbx   \na\nb\n\t\t\t\n\t\tb\n", "xb xbx\t\t\t\na\nb\n\t\t\t\n\t\tb\n" },
    { "  \n \t x\n\t\t\tx  \t\nba b\n\n \n", 5, "  \n      x\n               x    \nba b\n\n \n", "  \n      x\n               x  \t\nba b\n\n \n", "  \n\t x\n\t\t\tx  \t\nba b\n\n \n", "  \n\t x\n\t\t\tx\t\nba b\n\n \n" },
    { "ab\n", 4, "ab\n", "ab\n", "ab\n", "ab\n" },
    { " a x  \t \tb\nxxxb\tbba\t\nba\nxb\nx   \nx\n", 4, " a x        b\nxxxb    bba \nba\nxb\nx   \nx\n", " a x  \t \tb\nxxxb\tbba\t\nba\nxb\nx   \nx\n", " a x  \t \tb\nxxxb\tbba\t\nba\nxb\nx   \nx\n", " a x\t\tb\nxxxb\tbba\t\nba\nxb\nx\t\nx\n" },
    { "\t\ta\n    \nx  a\tba\tb \n\t\n\t  \taa x\nb\naa\t\t\n", 3, "      a\n    \nx  a  ba b \n   \n      aa x\nb\naa    \n", "      a\n    \nx  a\tba\tb \n   \n      aa x\nb\naa\t\t\n", "\t\ta\n\t \nx  a\tba\tb \n\t\n\t\taa x\nb\naa\t\t\n", "\t\ta\n\t \nx\ta\tba\tb \n\t\n\t\taa x\nb\naa\t\t\n" },
    { "\n     x\t\nabaxb\n", 8, "\n     x  \nabaxb\n", "\n     x\t\nabaxb\n", "\n     x\t\nabaxb\n", "\n     x\t\nabaxb\n" },
    { "  b axx\n", 5, "  b axx\n", "  b axx\n", "  b axx\n", "  b axx\n" },
    { "     xb  a \ta\n", 8, "     xb  a      a\n", "     xb  a \ta\n", "     xb  a \ta\n", "     xb\t a\ta\n" },
    { "  ab\n  axbb\t \t\nb\nba   \t \n", 4, "  ab\n  axbb      \nb\nba       \n", "  ab\n  axbb\t \t\nb\nba   \t \n", "  ab\n  axbb\t \t\nb\nba   \t \n", "  ab\n  axbb\t\t\nb\nba\t\t \n" },
    { " \nax  bxxa\n a\n  \n\t   \n \nbb\n  a   \tx\n", 4, " \nax  bxxa\n a\n  \n       \n \nbb\n  a     x\n", " \nax  bxxa\n a\n  \n       \n \nbb\n  a   \tx\n", " \nax  bxxa\n a\n  \n\t   \n \nbb\n  a   \tx\n", " \nax\tbxxa\n a\n  \n\t   \n \nbb\n  a\t\tx\n" },
    { " \t\n\ta\n\tx\n  x     \n", 8, "        \n        a\n        x\n  x     \n", "        \n        a\n        x\n  x     \n", "\t\n\ta\n\tx\n  x     \n", "\t\n\ta\n\tx\n  x\t\n" },
    { " b \t \t\n  bxx b b \t\n", 8, " b              \n  bxx b b       \n", " b \t \t\n  bxx b b \t\n", " b \t \t\n  bxx b b \t\n", " b\t\t\n  bxx b b\t\n" },
    { "\n\t\t \t \ta   a x xax\n", 1, "\n      a   a x xax\n", "\n      a   a x xax\n", "\n\t\t\t\t\t\ta   a x xax\n", "\n\t\t\t\t\t\ta\t\t\ta x xax\n" },
    { "xxa\t \t  \t   a\na\n", 4, "xxa            a\na\n", "xxa\t \t  \t   a\na\n", "xxa\t \t  \t   a\na\n", "xxa\t\t\t   a\na\n" },
    { "\nabbx b \txb \n", 8, "\nabbx b  xb \n", "\nabbx b \txb \n", "\nabbx b \txb \n", "\nabbx b\txb \n" },
    { "\t ba \n\t \n a  \nb a\n", 4, "     ba \n     \n a  \nb a\n", "     ba \n     \n a  \nb a\n", "\t ba \n\t \n a  \nb a\n", "\t ba \n\t \n a\t\nb a\n" },
    { " \t aaxa\tx \n\ta\n      \t x\n", 8, "         aaxa   x \n        a\n         x\n", "         aaxa\tx \n        a\n         x\n", "\t aaxa\tx \n\ta\n\t x\n", "\t aaxa\tx \n\ta\n\t x\n" },
    { "bxb\ta  b\n ab\n  x   b bb\nb  x x\t\n", 8, "bxb     a  b\n ab\n  x   b bb\nb  x x  \n", "bxb\ta  b\n ab\n  x   b bb\nb  x x\t\n", "bxb\ta  b\n ab\n  x   b bb\nb  x x\t\n", "bxb\ta  b\n ab\n  x   b bb\nb  x x\t\n" },
    { "   xbb \t\n", 4, "   xbb  \n", "   xbb \t\n", "   xbb \t\n", "   xbb\t\n" },
    { "\tb\naxb\n", 8, "        b\naxb\n", "        b\naxb\n", "\tb\naxb\n", "\tb\naxb\n" },
    { "a\t axax x\t \nx  \n\na  \n    b\n ba x \n  x  b\n", 8, "a        axax x  \nx  \n\na  \n    b\n ba x \n  x  b\n", "a\t axax x\t \nx  \n\na  \n    b\n ba x \n  x  b\n", "a\t axax x\t \nx  \n\na  \n    b\n ba x \n  x  b\n", "a\t axax x\t \nx  \n\na  \n    b\n ba x \n  x  b\n" },
    { "b  \t   xa  \na\t   x\n", 4, "b      xa  \na      x\n", "b  \t   xa  \na\t   x\n", "b  \t   xa  \na\t   x\n", "b\t   xa  \na\t   x\n" },
    { "  \t\tx x\t\t a\tb\ta\t  \n\t \t x\n", 3, "      x x       a b  a    \n       x\n", "      x x\t\t a\tb\ta\t  \n       x\n", "\t\tx x\t\t a\tb\ta\t  \n\t\t x\n", "\t\tx x\t\t a\tb\ta\t  \n\t\t x\n" },
    { "xb    \nx\n  \t x\n", 8, "xb    \nx\n         x\n", "xb    \nx\n         x\n", "xb    \nx\n\t x\n", "xb    \nx\n\t x\n" },
    { "a   b\t\nb x   \n\t x x\t x \t\n", 1, "a   b \nb x   \n  x x  x  \n", "a   b\t\nb x   \n  x x\t x \t\n", "a   b\t\nb x   \n\t\tx x\t x \t\n", "a\t\t\tb\t\nb x\t\t\t\n\t\tx x\t\tx\t\t\n" },
    { "\t\n", 3, "   \n", "   \n", "\t\n", "\t\n" },
    { "xa \naaxa\nxa b  a\n\n\n x\na  b\n", 8, "xa \naaxa\nxa b  a\n\n\n x\na  b\n", "xa \naaxa\nxa b  a\n\n\n x\na  b\n", "xa \naaxa\nxa b  a\n\n\n x\na  b\n", "xa \naaxa\nxa b  a\n\n\n x\na  b\n" },
    { "x b\tx   x  x \t b\n", 5, "x b  x   x  x   b\n", "x b\tx   x  x \t b\n", "x b\tx   x  x \t b\n", "x b\tx   x  x\t b\n" },
    { " xx  babaxa\n", 4, " xx  babaxa\n", " xx  babaxa\n", " xx  babaxa\n", " xx\t babaxa\n" },
    { "x\t\n\tx \n  \nb\t\n \tb\t \n", 4, "x   \n    x \n  \nb   \n    b    \n", "x\t\n    x \n  \nb\t\n    b\t \n", "x\t\n\tx \n  \nb\t\n\tb\t \n", "x\t\n\tx \n  \nb\t\n\tb\t \n" },
    { " \n", 8, " \n", " \n", " \n", " \n" },
    { " x\t a  \n  \tbb\n\t  \n\n\nb    \t\t  bx\t x\t\n", 8, " x       a  \n        bb\n          \n\n\nb                 bx     x      \n", " x\t a  \n        bb\n          \n\n\nb    \t\t  bx\t x\t\n", " x\t a  \n\tbb\n\t  \n\n\nb    \t\t  bx\t x\t\n", " x\t a  \n\tbb\n\t  \n\n\nb\t\t  bx\t x\t\n" },
    { "a  axa\t b bx\n x  \naa  \n", 8, "a  axa   b bx\n x  \naa  \n", "a  axa\t b bx\n x  \naa  \n", "a  axa\t b bx\n x  \naa  \n", "a  axa\t b bx\n x  \naa  \n" },
    { "\tb ab\t a\n a\txb \na\t  b \n", 8, "        b ab     a\n a      xb \na         b \n", "        b ab\t a\n a\txb \na\t  b \n", "\tb ab\t a\n a\txb \na\t  b \n", "\tb ab\t a\n a\txb \na\t  b \n" },
    { " ax\n x \n\n", 5, " ax\n x \n\n", " ax\n x \n\n", " ax\n x \n\n", " ax\n x \n\n" },
    { "x \t a\tb \t   x\n  b x bb  b \tx  a\n  \n", 3, "x   a b     x\n  b x bb  b    x  a\n  \n", "x \t a\tb \t   x\n  b x bb  b \tx  a\n  \n", "x \t a\tb \t   x\n  b x bb  b \tx  a\n  \n", "x\t a\tb\t\tx\n  b x bb\t b\t\tx\ta\n  \n" },
    { " xxa\n", 5, " xxa\n", " xxa\n", " xxa\n", " xxa\n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "  axb \n", 4, "  axb \n", "  axb \n", "  axb \n", "  axb \n" },
    { " a a \n b       \na bx\nxb\n \tb \nb b \n \n\n", 8, " a a \n b       \na bx\nxb\n        b \nb b \n \n\n", " a a \n b       \na bx\nxb\n        b \nb b \n \n\n", " a a \n b       \na bx\nxb\n\tb \nb b \n \n\n", " a a \n b\t \na bx\nxb\n\tb \nb b \n \n\n" },
    { "\txxx axx\t    \t xabx\nx\n", 1, " xxx axx       xabx\nx\n", " xxx axx\t    \t xabx\nx\n", "\txxx axx\t    \t xabx\nx\n", "\txxx axx\t\t\t\t\t\t\txabx\nx\n" },
    { " \t b\t\n", 1, "   b \n", "   b\t\n", "\t\t\tb\t\n", "\t\t\tb\t\n" },
    { "a\nb a \nbb\taxx   a\n", 8, "a\nb a \nbb      axx   a\n", "a\nb a \nbb\taxx   a\n", "a\nb a \nbb\taxx   a\n", "a\nb a \nbb\taxx   a\n" },
    { "  ba \ta bbaa\nx \n", 8, "  ba    a bbaa\nx \n", "  ba \ta bbaa\nx \n", "  ba \ta bbaa\nx \n", "  ba\ta bbaa\nx \n" },
    { "ba \n", 1, "ba \n", "ba \n", "ba \n", "ba \n" },
    { "a x x \n\ta   a \t \t\nx  \t\tx x x  b b ax\n", 3, "a x x \n   a   a       \nx        x x x  b b ax\n", "a x x \n   a   a \t \t\nx  \t\tx x x  b b ax\n", "a x x \n\ta   a \t \t\nx  \t\tx x x  b b ax\n", "a x x \n\ta\t a\t\t\t\nx\t\t\tx x x\t b b ax\n" },
    { " bb\ta bx   \nx\n   x bxb    \n\t b\n", 5, " bb  a bx   \nx\n   x bxb    \n      b\n", " bb\ta bx   \nx\n   x bxb    \n      b\n", " bb\ta bx   \nx\n   x bxb    \n\t b\n", " bb\ta bx\t  \nx\n   x bxb\t  \n\t b\n" },
    { " \t abx    \n\ta\t xb\txa \nb\txabxb a\tb \na   \n", 3, "    abx    \n   a   xb   xa \nb  xabxb a  b \na   \n", "    abx    \n   a\t xb\txa \nb\txabxb a\tb \na   \n", "\t abx    \n\ta\t xb\txa \nb\txabxb a\tb \na   \n", "\t abx\t  \n\ta\t xb\txa \nb\txabxb a\tb \na\t \n" },
    { " x\tb \ta\t   xbax \n", 8, " x      b       a          xbax \n", " x\tb \ta\t   xbax \n", " x\tb \ta\t   xbax \n", " x\tb\ta\t   xbax \n" },
    { "b \na  a\n  b x\ta\t xabx\tx\n a\t b\n", 8, "b \na  a\n  b x   a        xabx   x\n a       b\n", "b \na  a\n  b x\ta\t xabx\tx\n a\t b\n", "b \na  a\n  b x\ta\t xabx\tx\n a\t b\n", "b \na  a\n  b x\ta\t xabx\tx\n a\t b\n" },
    { "  \n b \n b\t ax\t \t\n", 5, "  \n b \n b    ax       \n", "  \n b \n b\t ax\t \t\n", "  \n b \n b\t ax\t \t\n", "  \n b \n b\t ax\t\t\n" },
    { "xaa  x\t\t xxa\n  \n  \tb\n", 1, "xaa  x   xxa\n  \n   b\n", "xaa  x\t\t xxa\n  \n   b\n", "xaa  x\t\t xxa\n\t\t\n\t\t\tb\n", "xaa\t\tx\t\t\txxa\n\t\t\n\t\t\tb\n" },
    { " \na x   \n a    x   \t  \n\t   ax\txx\n", 8, " \na x   \n a    x           \n           ax   xx\n", " \na x   \n a    x   \t  \n           ax\txx\n", " \na x   \n a    x   \t  \n\t   ax\txx\n", " \na x   \n a    x\t\t  \n\t   ax\txx\n" },
    { " \naax    ab a\txx\t\tab\nx \tx xx\t\tb\n", 8, " \naax    ab a     xx              ab\nx       x xx            b\n", " \naax    ab a\txx\t\tab\nx \tx xx\t\tb\n", " \naax    ab a\txx\t\tab\nx \tx xx\t\tb\n", " \naax    ab a\txx\t\tab\nx\tx xx\t\tb\n" },
    { "\t\tax   a b   b xa\naab b \t ab\n \t  \t\n", 1, "  ax   a b   b xa\naab b   ab\n     \n", "  ax   a b   b xa\naab b \t ab\n     \n", "\t\tax   a b   b xa\naab b \t ab\n\t\t\t\t\t\n", "\t\tax\t\t\ta b\t\t\tb xa\naab b\t\t\tab\n\t\t\t\t\t\n" },
    { "xa   bxb\ta\t\n", 8, "xa   bxb        a       \n", "xa   bxb\ta\t\n", "xa   bxb\ta\t\n", "xa   bxb\ta\t\n" },
    { "\t a \n\tb \n\n  x \t\t  b axab \nxa x\t   a\n", 8, "         a \n        b \n\n  x               b axab \nxa x       a\n", "         a \n        b \n\n  x \t\t  b axab \nxa x\t   a\n", "\t a \n\tb \n\n  x \t\t  b axab \nxa x\t   a\n", "\t a \n\tb \n\n  x\t\t  b axab \nxa x\t   a\n" },
    { "bx x  \t\t\t\n", 5, "bx x                \n", "bx x  \t\t\t\n", "bx x  \t\t\t\n", "bx x\t\t\t\t\n" },
    { "x \taba\tbxb\n", 4, "x   aba bxb\n", "x \taba\tbxb\n", "x \taba\tbxb\n", "x\taba\tbxb\n" },
    { "\nx  a\n x \n  b\tb\t\n", 3, "\nx  a\n x \n  b   b  \n", "\nx  a\n x \n  b\tb\t\n", "\nx  a\n x \n  b\tb\t\n", "\nx\ta\n x \n  b\tb\t\n" },
    { " \n\t  \nba a\t aa\n  b x  \n \t  a\n", 3, " \n     \nba a   aa\n  b x  \n     a\n", " \n     \nba a\t aa\n  b x  \n     a\n", " \n\t  \nba a\t aa\n  b x  \n\t  a\n", " \n\t  \nba a\t aa\n  b x\t \n\t  a\n" },
    { "xaa \t\t x\n\t\tb\n", 5, "xaa        x\n          b\n", "xaa \t\t x\n          b\n", "xaa \t\t x\n\t\tb\n", "xaa\t\t x\n\t\tb\n" },
    { "\n\t \nbaxx a\t ba \t  a \t a a\t   aa   b\t \t  \n", 8, "\n         \nbaxx a   ba       a      a a       aa   b                 \n", "\n         \nbaxx a\t ba \t  a \t a a\t   aa   b\t \t  \n", "\n\t \nbaxx a\t ba \t  a \t a a\t   aa   b\t \t  \n", "\n\t \nbaxx a\t ba\t  a\t a a\t   aa\tb\t\t  \n" },
    { "    \tbax \nb\txxb  bbx bx\nb  \nx\n\t \naa \n", 5, "     bax \nb    xxb  bbx bx\nb  \nx\n      \naa \n", "     bax \nb\txxb  bbx bx\nb  \nx\n      \naa \n", "\tbax \nb\txxb  bbx bx\nb  \nx\n\t \naa \n", "\tbax \nb\txxb\tbbx bx\nb  \nx\n\t \naa \n" },
    { " \nb\t b\n\n \ta b  xxx\n xxb x bb \nb\n", 8, " \nb        b\n\n        a b  xxx\n xxb x bb \nb\n", " \nb\t b\n\n        a b  xxx\n xxb x bb \nb\n", " \nb\t b\n\n\ta b  xxx\n xxb x bb \nb\n", " \nb\t b\n\n\ta b  xxx\n xxb x bb \nb\n" },
    { "\n\n\t x axx b\t\t\n \n", 8, "\n\n         x axx b                \n \n", "\n\n         x axx b\t\t\n \n", "\n\n\t x axx b\t\t\n \n", "\n\n\t x axx b\t\t\n \n" },
    { "b  bb  bxb \n", 5, "b  bb  bxb \n", "b  bb  bxb \n", "b  bb  bxb \n", "b  bb  bxb \n" },
    { "b\n", 1, "b\n", "b\n", "b\n", "b\n" },
    { "    aa ba\nb\n \t\n", 3, "    aa ba\nb\n   \n", "    aa ba\nb\n   \n", "\t aa ba\nb\n\t\n", "\t aa ba\nb\n\t\n" },
    { "  \nx  a\na a\n xx    a   bxa\t b\t xx\t\n", 8, "  \nx  a\na a\n xx    a   bxa   b       xx     \n", "  \nx  a\na a\n xx    a   bxa\t b\t xx\t\n", "  \nx  a\na a\n xx    a   bxa\t b\t xx\t\n", "  \nx  a\na a\n xx    a   bxa\t b\t xx\t\n" },
    { "b    x\t  x \tb \n", 5, "b    x      x  b \n", "b    x\t  x \tb \n", "b    x\t  x \tb \n", "b\tx\t  x\tb \n" },
    { " \tb a\t\n\taaaa bba \t\ta\n", 3, "   b a   \n   aaaa bba       a\n", "   b a\t\n   aaaa bba \t\ta\n", "\tb a\t\n\taaaa bba \t\ta\n", "\tb a\t\n\taaaa bba\t\t\ta\n" },
    { " \n\tba   bbb \n \nx   \n", 8, " \n        ba   bbb \n \nx   \n", " \n        ba   bbb \n \nx   \n", " \n\tba   bbb \n \nx   \n", " \n\tba   bbb \n \nx   \n" },
    { "bx  \nbx  a a   \tb  ba a\naa\tb x   \n", 8, "bx  \nbx  a a         b  ba a\naa      b x   \n", "bx  \nbx  a a   \tb  ba a\naa\tb x   \n", "bx  \nbx  a a   \tb  ba a\naa\tb x   \n", "bx  \nbx  a a\t\tb  ba a\naa\tb x   \n" },
    { "  \t\nbax\t\nb \n xxxax  x   a\t \t b  \n xx\n", 5, "     \nbax  \nb \n xxxax  x   a        b  \n xx\n", "     \nbax\t\nb \n xxxax  x   a\t \t b  \n xx\n", "\t\nbax\t\nb \n xxxax  x   a\t \t b  \n xx\n", "\t\nbax\t\nb \n xxxax  x\t  a\t\t b  \n xx\n" },
    { " \t\nxa x\t \t\n", 1, "  \nxa x   \n", "  \nxa x\t \t\n", "\t\t\nxa x\t \t\n", "\t\t\nxa x\t\t\t\n" },
    { "ba xaab bx b\t\n   b \nx\n", 5, "ba xaab bx b   \n   b \nx\n", "ba xaab bx b\t\n   b \nx\n", "ba xaab bx b\t\n   b \nx\n", "ba xaab bx b\t\n   b \nx\n" },
    { "\n", 3, "\n", "\n", "\n", "\n" },
    { "\n a\t\n  xa  \n  x \tx\n", 8, "\n a      \n  xa  \n  x     x\n", "\n a\t\n  xa  \n  x \tx\n", "\n a\t\n  xa  \n  x \tx\n", "\n a\t\n  xa  \n  x\tx\n" },
    { "\tb\n ba  b  \t b\n\t\t\tax x\n b\n", 4, "    b\n ba  b       b\n            ax x\n b\n", "    b\n ba  b  \t b\n            ax x\n b\n", "\tb\n ba  b  \t b\n\t\t\tax x\n b\n", "\tb\n ba\t b\t\t b\n\t\t\tax x\n b\n" },
    { "xb \n \ta  a\na  \n", 8, "xb \n        a  a\na  \n", "xb \n        a  a\na  \n", "xb \n\ta  a\na  \n", "xb \n\ta  a\na  \n" },
    { " a \t     x \n  \tx\ta \n", 8, " a           x \n        x       a \n", " a \t     x \n        x\ta \n", " a \t     x \n\tx\ta \n", " a\t     x \n\tx\ta \n" },
    { " ax  x a\n \tbxab    \na \n   bb ax a  xb b\n", 8, " ax  x a\n        bxab    \na \n   bb ax a  xb b\n", " ax  x a\n        bxab    \na \n   bb ax a  xb b\n", " ax  x a\n\tbxab    \na \n   bb ax a  xb b\n", " ax  x a\n\tbxab\t\na \n   bb ax a  xb b\n" },
    { "a\t bx \n", 1, "a  bx \n", "a\t bx \n", "a\t bx \n", "a\t\tbx \n" },
    { "xb b\tx   b  ba \n  \n \n \t  \nb\n \t\n", 8, "xb b    x   b  ba \n  \n \n          \nb\n        \n", "xb b\tx   b  ba \n  \n \n          \nb\n        \n", "xb b\tx   b  ba \n  \n \n\t  \nb\n\t\n", "xb b\tx   b  ba \n  \n \n\t  \nb\n\t\n" },
    { "\n   \t\t \n    aa xab bx   b  a\naa\nx\n", 3, "\n          \n    aa xab bx   b  a\naa\nx\n", "\n          \n    aa xab bx   b  a\naa\nx\n", "\n\t\t\t \n\t aa xab bx   b  a\naa\nx\n", "\n\t\t\t \n\t aa xab bx\t b\t a\naa\nx\n" },
    { "b\t    \t  \t bxa  aax\n", 3, "b            bxa  aax\n", "b\t    \t  \t bxa  aax\n", "b\t    \t  \t bxa  aax\n", "b\t\t\t\t bxa\taax\n" },
    { " a a  \na \n \tbbaa \tx\n\t  \n a \t\n\n \n", 8, " a a  \na \n        bbaa    x\n          \n a      \n\n \n", " a a  \na \n        bbaa \tx\n          \n a \t\n\n \n", " a a  \na \n\tbbaa \tx\n\t  \n a \t\n\n \n", " a a  \na \n\tbbaa\tx\n\t  \n a\t\n\n \n" },
    { "\na \n \n x \t\n  \nb   bb\n", 5, "\na \n \n x   \n  \nb   bb\n", "\na \n \n x \t\n  \nb   bb\n", "\na \n \n x \t\n  \nb   bb\n", "\na \n \n x\t\n  \nb   bb\n" },
    { "a  x\tx a \n \n \na\n        \n", 8, "a  x    x a \n \n \na\n        \n", "a  x\tx a \n \n \na\n        \n", "a  x\tx a \n \n \na\n\t\n", "a  x\tx a \n \n \na\n\t\n" },
    { "bba\t b\t \nab\t \nxa\txa\n  xb \t  \tb\t\n xxb \n", 3, "bba    b  \nab  \nxa xa\n  xb     b  \n xxb \n", "bba\t b\t \nab\t \nxa\txa\n  xb \t  \tb\t\n xxb \n", "bba\t b\t \nab\t \nxa\txa\n  xb \t  \tb\t\n xxb \n", "bba\t b\t \nab\t \nxa\txa\n  xb\t\tb\t\n xxb \n" },
    { "a\nb bx a  a  xa\t a  abxaxa \n", 4, "a\nb bx a  a  xa    a  abxaxa \n", "a\nb bx a  a  xa\t a  abxaxa \n", "a\nb bx a  a  xa\t a  abxaxa \n", "a\nb bx a\ta  xa\t a\tabxaxa \n" },
    { "  \n\t \nb\na\n", 1, "  \n  \nb\na\n", "  \n  \nb\na\n", "\t\t\n\t\t\nb\na\n", "\t\t\n\t\t\nb\na\n" },
    { "\t \ta  \t a\nx \n", 4, "        a    a\nx \n", "        a  \t a\nx \n", "\t\ta  \t a\nx \n", "\t\ta\t a\nx \n" },
    { "xa\n", 8, "xa\n", "xa\n", "xa\n", "xa\n" },
    { "\n", 8, "\n", "\n", "\n", "\n" },
    { "  \t\ta  \t  x\nb\n\n \n\t  x  x\n   x \t\t\ta\t  \t\n", 4, "        a     x\nb\n\n \n      x  x\n   x            a       \n", "        a  \t  x\nb\n\n \n      x  x\n   x \t\t\ta\t  \t\n", "\t\ta  \t  x\nb\n\n \n\t  x  x\n   x \t\t\ta\t  \t\n", "\t\ta\t  x\nb\n\n \n\t  x\t x\n   x\t\t\ta\t\t\n" },
    { " \n\nb \na b\na bb  \n", 1, " \n\nb \na b\na bb  \n", " \n\nb \na b\na bb  \n", "\t\n\nb \na b\na bb  \n", "\t\n\nb \na b\na bb\t\t\n" },
    { "\n\tbb\n  \n\ta\nba   a\n \tx  \n\t\t \n\t\t\t \ta  \n", 3, "\n   bb\n  \n   a\nba   a\n   x  \n       \n            a  \n", "\n   bb\n  \n   a\nba   a\n   x  \n       \n            a  \n", "\n\tbb\n  \n\ta\nba   a\n\tx  \n\t\t \n\t\t\t\ta  \n", "\n\tbb\n  \n\ta\nba\t  a\n\tx\t\n\t\t \n\t\t\t\ta\t\n" },
    { " b a x b\n", 5, " b a x b\n", " b a x b\n", " b a x b\n", " b a x b\n" },
    { " bx  b xa\nx b\n x\ta\n", 4, " bx  b xa\nx b\n x  a\n", " bx  b xa\nx b\n x\ta\n", " bx  b xa\nx b\n x\ta\n", " bx\t b xa\nx b\n x\ta\n" },
    { "\n b xa     x  \n", 3, "\n b xa     x  \n", "\n b xa     x  \n", "\n b xa     x  \n", "\n b xa\t\t x\t \n" },
    { "\t xa\n  \n\n a\n\t\tb\n", 4, "     xa\n  \n\n a\n        b\n", "     xa\n  \n\n a\n        b\n", "\t xa\n  \n\n a\n\t\tb\n", "\t xa\n  \n\n a\n\t\tb\n" },
    { "  a    \nbb\n\t\t   aa  \n", 4, "  a    \nbb\n           aa  \n", "  a    \nbb\n           aa  \n", "  a    \nbb\n\t\t   aa  \n", "  a\t   \nbb\n\t\t   aa  \n" },
    { " bx\n\na\n  xxb\n  a  xxa\t \ta \t\n", 8, " bx\n\na\n  xxb\n  a  xxa                a       \n", " bx\n\na\n  xxb\n  a  xxa\t \ta \t\n", " bx\n\na\n  xxb\n  a  xxa\t \ta \t\n", " bx\n\na\n  xxb\n  a  xxa\t\ta\t\n" },
    { "a   a\nb\naa\t b\n\t  \n", 8, "a   a\nb\naa       b\n          \n", "a   a\nb\naa\t b\n          \n", "a   a\nb\naa\t b\n\t  \n", "a   a\nb\naa\t b\n\t  \n" },
    { "bb x  \nba x\nb  \t\n xx xbx \n", 8, "bb x  \nba x\nb       \n xx xbx \n", "bb x  \nba x\nb  \t\n xx xbx \n", "bb x  \nba x\nb  \t\n xx xbx \n", "bb x  \nba x\nb\t\n xx xbx \n" },
    { "  b \txax\n", 3, "  b   xax\n", "  b \txax\n", "  b \txax\n", "  b\txax\n" },
    { " xb\n bab  x x \tx  \nx\t\n", 8, " xb\n bab  x x       x  \nx       \n", " xb\n bab  x x \tx  \nx\t\n", " xb\n bab  x x \tx  \nx\t\n", " xb\n bab  x x\tx  \nx\t\n" },
    { " x \n \tb  a bb\n\tb\ta\n", 8, " x \n        b  a bb\n        b       a\n", " x \n        b  a bb\n        b\ta\n", " x \n\tb  a bb\n\tb\ta\n", " x \n\tb  a bb\n\tb\ta\n" },
    { "xaa\nxaax  \t \n\t\ta\n\tb\taabab \t\tb\t  \n\t\n\n", 4, "xaa\nxaax     \n        a\n    b   aabab       b     \n    \n\n", "xaa\nxaax  \t \n        a\n    b\taabab \t\tb\t  \n    \n\n", "xaa\nxaax  \t \n\t\ta\n\tb\taabab \t\tb\t  \n\t\n\n", "xaa\nxaax\t \n\t\ta\n\tb\taabab\t\tb\t  \n\t\n\n" },
    { "  bax    x b\n   \nx\nb    a xa\t\n b\n b\n", 4, "  bax    x b\n   \nx\nb    a xa   \n b\n b\n", "  bax    x b\n   \nx\nb    a xa\t\n b\n b\n", "  bax    x b\n   \nx\nb    a xa\t\n b\n b\n", "  bax\t x b\n   \nx\nb\t a xa\t\n b\n b\n" },
};

/* BLAKE2b-512 of the same buffers (Python hashlib.blake2b), then 129 bytes */
static const char *const k_b2[] = {
    "786a02f742015903c6c6fd852552d272912f4740e15847618a86e217f71f5419d25e1031afee585313896444934eb04b903a685b1448b755d56f701afe9be2ce",
    "f5e25392a404fdde29fff6087777f9087d7c216ad4213030b011c1aabc9c7592ef7b3b8ff318c272a31fe7a827400db89e4932c3cf0808d0cb9388b560336cfe",
    "60966b79e1a0f31a1ccc5334b8da3ba33e649d16efa5b5f2ec8ce17439aecab4c107f90dfcff30f7d83b31338317e8124823af22239f93f3a087b4af50946e36",
    "5aeba8733dda63946bf56c7b0d5ef4d20a9fca9c191db8642066eeefb8914fe8660a104721f4504626c35d911c4724354b3e99a7222126aa259398774ca89f69",
    "d6082b2756b1b45166c1aed472aecfe308cc96cf656a9401044dbe921b86b487813f5cf626ab2d0b9a9302854d83ba1c71651d80fb131f2988b417cdd743115c",
    "b050c79f922f7cb70ee03f07a97810076596fbc3234a091766b0d438ca47e93b827192ae10417e531027bebb9c1dd8f21ebfc4607adae05d2a999678a9fbe3f8",
    "f6b39ffe3fb0a3f553198395bc1f40d8ba09124b6d02add0b1ec76a04005a5db6feb1e5a64ca2ff4f87b2f7ca3299d80810b178ca0f89f844365667c1ed84103",
    "04b017780b3cb020ebb61a0f3310f074dd2a723662ad277e41bea807044914ac8839f3558006d650ac7488f682d74b67dcdf230e739af7542383b6d3db250cd4",
    "f68d58686a0d4199a1b468a5e081f7eabba94648435042902a40563f83f24358a818d49dec8ad316bca97913899deb1584fcc089aaca074b282ce7c934a6ef04",
    "f91e563a8a742444fa2892936bbf225298e33e50b02ae4f72f6039856dfa56a4c476cb521b10cd0bc0397195c1eb35c5b31a759e70c8f35ec0a19eccf3912088",
    "336177c38823ed1e52b4a288e4b7e0fb1ee91f248d96cb5a345a84fa25ac550001ab315cadc3e846235743e07957655834ac67e1d9e1c8f12e1c6b771497d312",
    "ab3386c09dad58b3d33e4c05b4b0990c8fbcccc384ccdd0ba8884a9552ccf9aa9ca540982bfbf17c71f8686a33b4f01fb4f3051d02e6e7bc4087f80e974836da",
    "a7b57dba995e20f757a9793ebc8e7cba952c60edddb5bd5e7ffeeb9aa4f36f2cefd66df22deecb664428c45f5cde5756a944f2478efaac33c5faae5683b08f04",
    "96f3982c627cd99fb8026442d434111f3b4fbe0dcff984fe64941bd6738ffc1f24f16217d316968d273e1a6570f374744014fc719f621fdbc1476f81649e38d5",
    "1e19becf4c74502f3e74a7747215776cc8759df3a2768d2b976f4826516ddaac4dfc7c62b3a8be1a60146e603d58d520e4ef4acb938164b5f2d1f7631c1a3c30",
    "1079d462116cd9f7c1f0274d7a28ab71c158b8671522060347d2c99b2428b1772de443895321678f70e98875d26b07d565f13ce5a7dd90c66ae7dc372d021e74",
    "541dd86368ef2f49387df10db79cd24242f6e88a378e4538a775b1e31c007fbf2bef15a5200b4b2e8b186fcdec33b6885cf4a4aa8b1e3553a6e9ce9cdb072e0e",
    "614dd1090951e2bc499dcbed1c3704fbff1630704fc116dbc24dcd16620d9949d3d50154a79d5a0aa0d0c30c1122537aa138279875dae3e73361434abf37f38a",
};

static unsigned char g_data[65536];
static char g_buf[4096];

static void test_digests_vs_coreutils(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_sums) / sizeof(k_sums[0]); k++) {
        unsigned char d[20];
        char hex[41];
        int i, L = k_sums[k].len;
        for (i = 0; i < L; i++) g_data[i] = (unsigned char)((i * 7 + L * 13) & 255);
        shsm_md5(g_data, L, d);
        shsm_hex(d, 16, hex);
        TEST_ASSERT_EQUAL_STRING(k_sums[k].md5, hex);
        shsm_sha1(g_data, L, d);
        shsm_hex(d, 20, hex);
        TEST_ASSERT_EQUAL_STRING(k_sums[k].sha1, hex);
        TEST_ASSERT_TRUE(k_sums[k].ck == shsm_cksum(g_data, L));
    }
    for (k = 0; k < sizeof(k_b2) / sizeof(k_b2[0]); k++) {
        unsigned char d[64];
        char hex[129];
        int i, L = k < sizeof(k_sums) / sizeof(k_sums[0]) ? k_sums[k].len : 129;
        for (i = 0; i < L; i++) g_data[i] = (unsigned char)((i * 7 + L * 13) & 255);
        shsm_blake2b(g_data, L, d);
        shsm_hex(d, 64, hex);
        TEST_ASSERT_EQUAL_STRING(k_b2[k], hex);
    }
    {   /* RFC 1321 and FIPS 180 examples */
        unsigned char d[20];
        char hex[41];
        shsm_md5((const unsigned char *)"abc", 3, d); shsm_hex(d, 16, hex);
        TEST_ASSERT_EQUAL_STRING("900150983cd24fb0d6963f7d28e17f72", hex);
        shsm_sha1((const unsigned char *)"abc", 3, d); shsm_hex(d, 20, hex);
        TEST_ASSERT_EQUAL_STRING("a9993e364706816aba3e25717850c26c9cd0d89d", hex);
    }
}

static void test_tabs_vs_coreutils(void) {
    unsigned k;
    for (k = 0; k < sizeof(k_tabs) / sizeof(k_tabs[0]); k++) {
        const tabcase_t *c = &k_tabs[k];
        int n = (int)strlen(c->in);
        const char *want[4] = { c->ex, c->exi, c->un, c->una };
        int m;
        for (m = 0; m < 4; m++) {
            int r = m < 2 ? shsm_expand(c->in, n, c->tab, m == 1, g_buf, sizeof(g_buf))
                          : shsm_unexpand(c->in, n, c->tab, m == 3, g_buf, sizeof(g_buf));
            if (r < 0 || strcmp(g_buf, want[m])) printf("tab %u mode %d t%d: got [%s]\n", k, m, c->tab, g_buf);
            TEST_ASSERT_EQUAL((int)strlen(want[m]), r);
            TEST_ASSERT_EQUAL_STRING(want[m], g_buf);
        }
    }
    /* a buffer too small is refused, never cut silently */
    TEST_ASSERT_EQUAL(-1, shsm_expand("\t\t\n", 3, 8, 0, g_buf, 8));
}

/* base32: GNU base32 -w W of the bytes (i * 31 + L * 7 + W) & 255 */
typedef struct { int len, wrap; const char *want; } b32case_t;
static const b32case_t k_b32[] = {
    { 0, 0, "" },
    { 0, 76, "" },
    { 0, 10, "" },
    { 1, 0, "A4======" },
    { 1, 76, "KM======\n" },
    { 1, 10, "CE======\n" },
    { 2, 0, "BYWQ====" },
    { 2, 76, "LJ4Q====\n" },
    { 2, 10, "DA3Q====\n" },
    { 3, 0, "CU2FG===" },
    { 3, 76, "MGAJ6===\n" },
    { 3, 10, "D47F2===\n" },
    { 4, 0, "DQ5VU6I=" },
    { 4, 76, "NCD2NRI=\n" },
    { 4, 10, "EZCWJAY=\n" },
    { 5, 0, "ENBGDAE7" },
    { 5, 76, "N6HK3THL\n" },
    { 5, 10, "FVGGXCVJ\n" },
    { 6, 0, "FJEWRB5GYU======" },
    { 6, 76, "O2K3JU7SCE======\n" },
    { 6, 10, "GRJXFENQZ4\n======\n" },
    { 7, 0, "GFIG7DVNZTVQ====" },
    { 7, 76, "PWOLXWXZDA3Q====\n" },
    { 7, 10, "HNNHTGFX23\n2Q====\n" },
    { 8, 0, "HBLXNFNU2PZBC===" },
    { 8, 76, "QSR4FYIAD47F2===\n" },
    { 8, 10, "IJQYBH563X\n6BW===\n" },
    { 9, 0, "H5PH3HF33L4RQNY=" },
    { 9, 76, "ROVMT2AHEZCWJAY=\n" },
    { 9, 10, "JFUIPJWF4Q\nBSEQI=\n" },
    { 10, 0, "IZSYJI6C4EAB6PS5" },
    { 10, 76, "SKY5B3YOFVGGXCVJ\n" },
    { 10, 10, "KBXY5LOM5M\nFCSSDH\n" },
    { 11, 0, "JVWIXKWJ5ADSMRLEQM======" },
    { 11, 76, "TG4NP5QVGRJXFENQZ4======\n" },
    { 11, 10, "K53JLNGT6I\nITAT3ORU==\n====\n" },
    { 12, 0, "KRZZFMOQ54HC2TDLRKUQ====" },
    { 12, 76, "UC7557I4HNNHTGFX232Q====\n" },
    { 12, 10, "LZ6ZZO627E\nMDOVTVSSZQ\n====\n" },
    { 13, 0, "LN5JTOGX6YKTIU3SSGYM6===" },
    { 13, 76, "U7DOKBBDIJQYBH563X6BW===\n" },
    { 13, 10, "MWCKHQXBAA\nPT4XL4TO5N\nS===\n" },
    { 14, 0, "MKA2BP667UODWWTZTC35N5I=" },
    { 14, 76, "V3G6YCZKJFUIPJWF4QBSEQI=\n" },
    { 14, 10, "NSF2VSPIA4\nTEKZEDULA6\nB7Y=\n" },
    { 15, 0, "NGEKPRXFAQRUEYMAT67N37A3" },
    { 15, 76, "WXKPGERRKBXY5LOM5MFCSSDH\n" },
    { 15, 10, "OOJLDUHPBY\nWUY24KVHEO\nOBRF\n" },
    { 16, 0, "OCH25TPMBMVES2EHU3C6IAZCIE======" },
    { 16, 76, "XTN7UGJYK53JLNGT6IITAT3ORU======\n" },
    { 16, 10, "PKM3RV7WCU\n2FG4URWDH6\n4DJMJM====\n==\n" },
    { 17, 0, "O6LLLVHTCIYVA34OVXGOWCRJJBTQ====" },
    { 17, 76, "YPRACIB7LZ6ZZO627EMDOVTVSSZQ====\n" },
    { 17, 10, "QGQL7XX5DQ\n5VU6MYW7LP\nKFBTKJYQ==\n==\n" },
    { 18, 0, "P2O3ZW72DE4FO5UVWTJ7EEJQJ5XI2===" },
    { 18, 76, "ZLUQQJ2GMWCKHQXBAAPT4XL4TO5NS===\n" },
    { 18, 10, "RCT4NZIEEN\nBGDAE7X3O7\nYGZ2LF4JO=\n==\n" },
    { 19, 0, "QWSMHYQBEA7V47M4XPNPSGBXKZ2ZJMY=" },
    { 19, 76, "2HYA6LSNNSF2VSPIA4TEKZEDULA6B7Y=\n" },
    { 19, 10, "R6XM33ALFJ\nEWRB5GYXSA\nGISBMB7Z5P\nI=\n" },
    { 20, 0, "RSV4V2IIE5DGLBFDYLQQAHZ6LV6JXOWZ" },
    { 20, 76, "3D3RMNKUOOJLDUHPBYWUY24KVHEOOBRF\n" },
    { 20, 10, "S225J4YSGF\nIG7DVNZTVQ\nUKKIM6DKLR\nHD\n" },
    { 57, 0, "R6XM33ALFJEWRB5GYXSAGISBMB7Z5PO47MNDSWDXS225J4YSGFIG7DVNZTVQUKKIM6DKLRHDAIQUAX36TW6NX6QZHBLQ====" },
    { 57, 76, "3P5BSOCXO2K3JU7SCEYE63UNVTF6UCJII5TILJGD4IASAP26PWOLXWXZDA3VM5MUWPJPCEBPJZWY\nZK6K5EECORTFQSRQ====\n" },
    { 57, 10, "TG4NP5QVGR\nJXFENQZ7XA\n2LCLNKE2RR\n7GAUSEGYUB\nUC7557I4HN\nNHTGFX232R\nIM2SOGIK7T\nXNBQVUU2MI\nU7DOKBBDIJ\nQQ====\n" },
    { 100, 0, "XTN7UGJYK53JLNGT6IITAT3ORWWMX2QJFBDWNBNEYPRACIB7LZ6ZZO627EMDOVTVSSZ5F4IQF5HG3DFLZLUQQJ2GMWCKHQXBAAPT4XL4TO5NT6AXGZKXJE5S2HYA6LSNNSF2VSPIA4TEKZEDULA6B7Y6HVOHXGVZ" },
    { 100, 76, "BATUMZMEUPBOCAA7HZOXZG523H4BONSVOSJ3FUPQB4XE23ELVLE6QBZGIVSIHIWB4D7R4PK4PONL\nTWHXCY2VI44SWHIO6DRNJRVYVKOI44DCKRDDQKQ4BX76DU6FW6UZXDL7MFJUKNZJDMGP5YGSYS3K\nRGUMPZQF\n" },
    { 100, 10, "Y3SQII2CMG\nAJ7PW57QNT\nUWLYS63NL5\nATGJIXBD5O\nZXWAWKSJNC\nD2NRPEAMRE\nCYD7T265Z6\nY2HFMHPFVV\n2TZREMKQN6\nHK3THLBIUU\nQZ4GUXCOGA\nRBIBPX5HN4\n3P5BSOCXO2\nK3JU7SCEYE\n63UNVTF6UC\nJII5TILJGD\n" },
    { 300, 0, "GRJXFENQZ7XA2LCLNKE2RR7GAUSEGYUBUC7557I4HNNHTGFX232RIM2SOGIK7TXNBQVUU2MIU7DOKBBDIJQYBH563X6BWOSZPCL3NVPUCMZFC4EPV3G6YCZKJFUIPJWF4QBSEQLAP6PL3XH3DI4VQ54WWXKPGERRKBXY5LOM5MFCSSDHQ2S4JYYCEFAF67U5XTN7UGJYK53JLNGT6IITAT3ORWWMX2QJFBDWNBNEYPRACIB7LZ6ZZO627EMDOVTVSSZ5F4IQF5HG3DFLZLUQQJ2GMWCKHQXBAAPT4XL4TO5NT6AXGZKXJE5S2HYA6LSNNSF2VSPIA4TEKZEDULA6B7Y6HVOHXGVZ3D3RMNKUOOJLDUHPBYWUY24KVHEOOBRFIRRYFIOA377B2PC3PKM3RV7WCU2FG4URWDH64DJMJNVITKGH4YCSIQ3CQGQL7XX5DQ5VU6MYW7LPKFBTKJYZBL6O5UGCWSTJ" },
    { 300, 76, "QCP35XP4DM5FS6EXW3K7IEZSKFYI7LWN5QFSUSLIQ6TMLZADEJAWA746XXOPWGRZLB3ZNNOU6MJD\nCUDPR2W4Z2YKFFEGPBVFYTRQEIKAL57J3PG37IMTQV3WSW2NH4QRGBHW5DNMZPVASKCHM2C2JQ7C\nAEQD6XT5TS55V6IYG5LHLFFT2LYRAL2ONWGKXSXJBATUMZMEUPBOCAA7HZOXZG523H4BONSVOSJ3\nFUPQB4XE23ELVLE6QBZGIVSIHIWB4D7R4PK4PONLTWHXCY2VI44SWHIO6DRNJRVYVKOI44DCKRDD\nQKQ4BX76DU6FW6UZXDL7MFJUKNZJDMGP5YGSYS3KRGUMPZQFERBWFANAX7PP2HB3LJ4ZRN6W6UKD\nGUTRSCX453IMFNFGTCFHY3SQII2CMGAJ7PW57QNTUWLYS63NL5ATGJIXBD5OZXWAWKSJNCD2NRPE\nAMRECYD7T265Z6Y2HFMHPFVV\n" },
    { 300, 10, "HZOXZG523H\n4BONSVOSJ3\nFUPQB4XE23\nELVLE6QBZG\nIVSIHIWB4D\n7R4PK4PONL\nTWHXCY2VI4\n4SWHIO6DRN\nJRVYVKOI44\nDCKRDDQKQ4\nBX76DU6FW6\nUZXDL7MFJU\nKNZJDMGP5Y\nGSYS3KRGUM\nPZQFERBWFA\nNAX7PP2HB3\nLJ4ZRN6W6U\nKDGUTRSCX4\n53IMFNFGTC\nFHY3SQII2C\nMGAJ7PW57Q\nNTUWLYS63N\nL5ATGJIXBD\n5OZXWAWKSJ\nNCD2NRPEAM\nRECYD7T265\nZ6Y2HFMHPF\nVV2TZREMKQ\nN6HK3THLBI\nUUQZ4GUXCO\nGARBIBPX5H\nN43P5BSOCX\nO2K3JU7SCE\nYE63UNVTF6\nUCJII5TILJ\nGD4IASAP26\nPWOLXWXZDA\n3VM5MUWPJP\nCEBPJZWYZK\n6K5EECORTF\nQSR4FYIAD4\n7F27E3XLM7\nQFZWKV2JHM\nWR6AHS4TLM\nROVMT2AHEZ\nCWJA5CYHQP\n6HR5LR5ZVO\nOY64LDKVDT\n" },
};

static void test_base32_vs_coreutils(void) {
    static char enc[1024];
    static unsigned char dec[600];
    unsigned k;
    for (k = 0; k < sizeof(k_b32) / sizeof(k_b32[0]); k++) {
        int i, L = k_b32[k].len, w = k_b32[k].wrap, r;
        for (i = 0; i < L; i++) g_data[i] = (unsigned char)((i * 31 + L * 7 + w) & 255);
        r = shsm_b32_encode(g_data, L, w, enc, sizeof(enc));
        if (strcmp(enc, k_b32[k].want)) printf("b32 %u: got [%s]\n", k, enc);
        TEST_ASSERT_EQUAL_STRING(k_b32[k].want, enc);
        TEST_ASSERT_EQUAL((int)strlen(k_b32[k].want), r);
        r = shsm_b32_decode(enc, (int)strlen(enc), dec, sizeof(dec));
        TEST_ASSERT_EQUAL(L, r);
        TEST_ASSERT_EQUAL(0, memcmp(dec, g_data, L));
    }
    TEST_ASSERT_EQUAL(-1, shsm_b32_decode("MZ1W", 4, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL(-1, shsm_b32_decode("MY==MY", 6, dec, sizeof(dec)));
    TEST_ASSERT_EQUAL(-1, shsm_b32_decode("MZXW6YTB", 8, dec, 4));
    TEST_ASSERT_EQUAL(-1, shsm_b32_encode((const unsigned char *)"foobar", 6, 0, enc, 8));
}

static char g_out[8192];
static int g_on;
static void cap(const char *s) { while (*s && g_on < (int)sizeof(g_out) - 1) g_out[g_on++] = *s++; g_out[g_on] = 0; }
static char g_err[256];
static void cap_err(const char *s) { snprintf(g_err, sizeof(g_err), "%s", s); }

static int run(int prog, int argc, const char *a0, const char *a1, const char *a2) {
    char args[3][128];
    snprintf(args[0], 128, "%s", a0 ? a0 : "");
    snprintf(args[1], 128, "%s", a1 ? a1 : "");
    snprintf(args[2], 128, "%s", a2 ? a2 : "");
    g_on = 0; g_out[0] = 0; g_err[0] = 0;
    return shsm_run(&mfs_io, "/w", prog, args, argc, cap, cap_err);
}

static void test_commands(void) {
    mfs_reset();
    mfs_add("/w", 1, 0, 0);
    mfs_add("/w/a.txt", 0, "abc", 3);
    mfs_add("/w/t.txt", 0, "\tx\n        y\n", 13);
    TEST_ASSERT_EQUAL(0, shsm_lookup("md5sum"));
    TEST_ASSERT_EQUAL(4, shsm_lookup("unexpand"));
    TEST_ASSERT_EQUAL(-1, shsm_lookup("fmt"));
    TEST_ASSERT_EQUAL(0, run(SHSM_MD5SUM, 1, "a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("900150983cd24fb0d6963f7d28e17f72  a.txt\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_SHA1SUM, 1, "/w/a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("a9993e364706816aba3e25717850c26c9cd0d89d  /w/a.txt\n", g_out);
    /* printf abc | cksum gives 1219131554 3 */
    TEST_ASSERT_EQUAL(0, run(SHSM_CKSUM, 2, "a.txt", "a.txt", 0));
    TEST_ASSERT_EQUAL_STRING("1219131554 3 a.txt\n1219131554 3 a.txt\n", g_out);
    TEST_ASSERT_EQUAL(1, run(SHSM_MD5SUM, 2, "a.txt", "nope", 0));
    TEST_ASSERT_EQUAL_STRING("md5sum: nope: introuvable", g_err);
    TEST_ASSERT_EQUAL_STRING("900150983cd24fb0d6963f7d28e17f72  a.txt\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_EXPAND, 2, "-t4", "t.txt", 0));
    TEST_ASSERT_EQUAL_STRING("    x\n        y\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_UNEXPAND, 1, "t.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("\tx\n\ty\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_UNEXPAND, 3, "-t", "4", "t.txt"));
    TEST_ASSERT_EQUAL_STRING("\tx\n\t\ty\n", g_out);
    TEST_ASSERT_EQUAL(1, run(SHSM_EXPAND, 2, "-t0", "t.txt", 0));
    TEST_ASSERT_EQUAL_STRING("expand: -t: largeur invalide (1 a 64)", g_err);
    TEST_ASSERT_EQUAL(1, run(SHSM_EXPAND, 1, "-z", 0, 0));
    TEST_ASSERT_EQUAL_STRING("expand: -z: option inconnue", g_err);
    TEST_ASSERT_EQUAL(0, run(SHSM_SHA512SUM, 1, "a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f  a.txt\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_SHA384SUM, 1, "a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7  a.txt\n", g_out);
    TEST_ASSERT_EQUAL(6, shsm_lookup("sha512sum"));
    TEST_ASSERT_EQUAL(0, run(SHSM_B2SUM, 1, "a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d17d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923  a.txt\n", g_out);
    TEST_ASSERT_EQUAL(0, run(SHSM_BASE32, 1, "a.txt", 0, 0));
    TEST_ASSERT_EQUAL_STRING("MFRGG===\n", g_out);
    mfs_add("/w/b.txt", 0, "MFRGG===\n", 9);
    TEST_ASSERT_EQUAL(0, run(SHSM_BASE32, 2, "-d", "b.txt", 0));
    TEST_ASSERT_EQUAL_STRING("abc", g_out);
    TEST_ASSERT_EQUAL(1, run(SHSM_BASE32, 2, "-d", "t.txt", 0));
    TEST_ASSERT_EQUAL_STRING("base32: t.txt: entree invalide", g_err);
    TEST_ASSERT_EQUAL(0, run(SHSM_BASE32, 3, "-w", "4", "a.txt"));
    TEST_ASSERT_EQUAL_STRING("MFRG\nG===\n", g_out);
    TEST_ASSERT_EQUAL(1, run(SHSM_CKSUM, 0, 0, 0, 0));
    TEST_ASSERT_EQUAL_STRING("cksum: fichier attendu", g_err);
}

int main(void) {
    unity_init();
    RUN_TEST(test_digests_vs_coreutils);
    RUN_TEST(test_tabs_vs_coreutils);
    RUN_TEST(test_base32_vs_coreutils);
    RUN_TEST(test_commands);
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
