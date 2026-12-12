/* test_lot156_sri.c - Lot 156 (US-031): Subresource Integrity for
 * fetch(url, { integrity }) (userspace/wf_jssri.c), on the host.
 *
 * The digests below were made with Python hashlib and base64 on the same
 * bytes. The rules checked are those of the W3C SRI specification: the
 * strongest algorithm present decides, unknown and malformed tokens are
 * ignored, no usable token means the body passes, options after '?' are
 * ignored, several values of one algorithm match when any one matches. */
#include "../../framework/unity.h"
#include <string.h>
#include "wf_jssri.h"

#define S256 "5jFwrAK0UV47oFbVg/iCCBbxD8X1w+QvoOUepu4C2YA="
#define S256U "5jFwrAK0UV47oFbVg_iCCBbxD8X1w-QvoOUepu4C2YA"
#define S384 "dnux3uAPxaf+IhCrFG1D/XVNzP1XLDNcn3Pe3jyxouEAoot5kfwC5u8rMwNhE5oi"
#define S512 "yth/AKDfYyamGdVY92SJHjP5YqBda8LtutursuX70OzxIztHmFivMqd2l3Hm/STWljOjS5/MGmJn2+NkmIDPnw=="
#define E256 "47DEQpj8HBSa+/TImW+5JCeuQeRkm5NMpJWZG3hSuFU="
#define A512 "3a81oZNherrMQXNJriBBMRLm+k6JqX6iCp7u5ktV05ohkpkqJ0/BqDa6PCOj/uu9RU1EI2Q86A4qmslPpUyknw=="

static const char *BODY = "alert(1);";

static int chk(const char *meta, const char *body, int *alg) {
    return js_sri_check(meta, (int)strlen(meta), (const uint8_t *)body, (uint32_t)strlen(body), alg);
}

void test_sri_each_alg(void) {
    int alg = 0;
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha256-" S256, BODY, &alg));
    TEST_ASSERT_EQUAL(2, alg);
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha384-" S384, BODY, &alg));
    TEST_ASSERT_EQUAL(3, alg);
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha512-" S512, BODY, &alg));
    TEST_ASSERT_EQUAL(4, alg);
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha256-" E256, "", &alg));
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha512-" A512, "abc", &alg));
}

void test_sri_mismatch(void) {
    int alg = 0;
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha256-" S256, "alert(2);", &alg));
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha384-" S384, "", &alg));
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha512-" A512, BODY, &alg));
    /* a value of the wrong length for its algorithm never matches */
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha384-" S256, BODY, &alg));
    /* corrupt base64 (a character outside both alphabets) */
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha256-5jFwrAK0UV47oFbVg*iCCBbxD8X1w+QvoOUepu4C2YA=", BODY, &alg));
}

void test_sri_strongest_wins(void) {
    int alg = 0;
    /* a good sha256 does not help when a sha512 value is present and wrong */
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("sha256-" S256 " sha512-" A512, BODY, &alg));
    TEST_ASSERT_EQUAL(4, alg);
    /* a wrong sha256 is ignored when the sha384 one matches */
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha256-" E256 "\tsha384-" S384, BODY, &alg));
    TEST_ASSERT_EQUAL(3, alg);
    /* any one of several values of the strongest algorithm */
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha512-" A512 " sha512-" S512, BODY, &alg));
}

void test_sri_no_metadata(void) {
    int alg = 7;
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("", BODY, &alg));
    TEST_ASSERT_EQUAL(0, alg);
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("   \n ", BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("md5-abcd sha1-" S256, BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("sha256", BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("sha256-", BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_NONE, chk("SHA256-" S256, BODY, &alg));   /* algorithm names are lower case */
    /* an unknown token next to a usable one does not stop the check */
    TEST_ASSERT_EQUAL(JS_SRI_FAIL, chk("md5-x sha256-" E256, BODY, &alg));
}

void test_sri_options_and_alphabets(void) {
    int alg = 0;
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha256-" S256 "?foo=bar", BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("sha256-" S256U, BODY, &alg));
    TEST_ASSERT_EQUAL(JS_SRI_PASS, chk("  sha256-" S256 "  ", BODY, &alg));
}

void test_sri_b64(void) {
    uint8_t out[8];
    TEST_ASSERT_EQUAL(3, js_sri_b64("YWJj", 4, out, 8));
    TEST_ASSERT_EQUAL(0, memcmp(out, "abc", 3));
    TEST_ASSERT_EQUAL(2, js_sri_b64("YWI=", 4, out, 8));
    TEST_ASSERT_EQUAL(2, js_sri_b64("YWI", 3, out, 8));
    TEST_ASSERT_EQUAL(1, js_sri_b64("YQ==", 4, out, 8));
    TEST_ASSERT_EQUAL(-1, js_sri_b64("Y", 1, out, 8));
    TEST_ASSERT_EQUAL(-1, js_sri_b64("YQ=a", 4, out, 8));
    TEST_ASSERT_EQUAL(-1, js_sri_b64("YWJjZGVmZ2hp", 12, out, 8));   /* over the output bound */
    TEST_ASSERT_EQUAL(2, js_sri_alg("sha256", 6));
    TEST_ASSERT_EQUAL(0, js_sri_alg("sha1", 4));
    TEST_ASSERT_EQUAL_STRING("sha384", js_sri_alg_name(3));
}

int main(void) {
    unity_init();
    RUN_TEST(test_sri_each_alg);
    RUN_TEST(test_sri_mismatch);
    RUN_TEST(test_sri_strongest_wins);
    RUN_TEST(test_sri_no_metadata);
    RUN_TEST(test_sri_options_and_alphabets);
    RUN_TEST(test_sri_b64);
    unity_print_results();
    unity_cleanup();
    return unity_stats.tests_failed == 0 ? 0 : 1;
}
