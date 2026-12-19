#ifndef MOHHDY_SHELL_FETCH_H
#define MOHHDY_SHELL_FETCH_H
/* Lot 67: `fetch` / `http-get` (real HTTP/HTTPS GET through the networker)
 * and the /browser network loader. One code path for the console and the
 * GUI: both call shell_fetch_page / wf_guest_fetch. */
int shell_fetch_is(const char* line);
int shell_fetch_line(const char* line);
/* GUI hook (osui_gui_set_web_fetch): fetches url, writes the reduced HTML
 * for the engine into src (NUL-terminated) and the final URL into final_url;
 * status gets one "osui web fetch ..." line. Returns the source length or -1. */
int shell_fetch_page(const char* url, char* src, int src_max, char* final_url, int url_max, char* status, int st_max);
/* Lot 71: the last fetched page (GUI): sections of a long page, its forms
 * (focus, typing, submit with GET or POST urlencoded). */
int shell_page_sections(void);
int shell_page_find(const char* text, int from, int* count);
int shell_page_current(void);
int shell_page_section(int k, char* src, int src_max);
int shell_page_form_link(const char* href);
int shell_page_form_key(int key);
int shell_page_form_set(int n, const char* value);
int shell_page_forms_list(char* out, int cap);
/* Lot 85: plain text of the page the reader kept (headings, lists, tables). */
int shell_page_article(char* out, int cap);
/* Lot 74: POST of a form of the rendered page (urlencoded body) */
/* Lot 75: ctype may be 0 (urlencoded) or multipart/form-data; boundary=... */
int shell_page_request(const char* url, const char* body, int body_len, const char* ctype,
                       char* src, int src_max, char* final_url, int url_max,
                       char* status, int st_max);
int shell_page_submit(int n, char* src, int src_max, char* final_url, int url_max, char* status, int st_max);
/* Lot 157: the kept answer of the last POST form at address url becomes
 * the page again; section 0 to src. Length, or -1 (not kept). */
int shell_page_restore_post(const char* url, char* src, int src_max);
/* Lot 86: open a saved page against a base URL (stylesheet on), show the
 * request a field would submit, offer remembered values, toggle site CSS. */
int shell_page_load(const char* path, const char* url, char* status, int st_max);
int shell_page_preview(int field, char* out, int cap);
int shell_page_fill_cmd(const char* line, char* out, int cap);
int shell_page_css_cmd(const char* line, char* out, int cap);
/* Lot 114 (US-031): web-js events after load (console and GUI, one path) */
int shell_page_js(const char* line, char* src, int src_max, char* out, int out_max);
/* Lot 104: the layout geometry of the presented page back to the reader
 * (doc a we_doc_t laid out from its section 0); section 0 reduced again
 * in src, 0 when the page did not wait for it */
int shell_page_geom(const void *doc, char *src, int src_max);
/* Lot 72: images of the fetched page (wf_webimg): the atlas for the
 * compositor, slot sizes for the engine, on / off ("web-images") and the
 * counters of the last section. */
#include "../include/os_syscalls.h"
#include "wf_webimg.h"
const os_fb_webimg_t* shell_page_atlas(void);
int shell_page_atlas_dims(void* ctx, int slot, int* w, int* h);
void shell_page_images(int on);
int shell_page_images_on(void);
const wf_webimg_stats_t* shell_page_image_stats(void);
/* Lot 73: animated images of the shown page (wf_webimg_tick at the 100 Hz
 * system ticks), frames copied so far, one line per animation */
int shell_page_anim_tick(void);
unsigned shell_page_anim_changes(void);
int shell_page_anim_text(char* out, int cap);
#endif
