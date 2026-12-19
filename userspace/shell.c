// shell.c - Shell Interactif Avancé pour MOHHDY v6.0
// Shell utilisateur complet avec IA intégrée et fonctionnalités modernes

#include "osui_parity.h"
#include "imgdec.h"
#include "net_ifcfg.h"
#include <stdint.h>
int shell_prod_is(const char* line);
int shell_persist_is(const char* line);
int shell_persist_line(const char* line);
void shell_persist_tick(void);
void shell_persist_shutdown(void);
int shell_prod_line(const char* line);
void shell_prod_count(const char* line);
#include <stddef.h>
int strlen(const char* str);
void strcpy(char* dest, const char* src);
#include "ramfs.h"
#include "procsim.h"
#include "os_syscalls.h"
#include "os_vfs_service.h"
#include "os_ipc_deferred.h"
#include "osui_runtime.h"
#include "shell_p2p.h"
#include "shell_grpc.h"
#include "shell_fetch.h"
#include "wf_guest.h"
#include "wf_tls.h"
#include "wf_fetch.h"
#include "shell_search.h"
#include "shell_desk.h"
#include "wf_store.h"
int shell_collab_line(const char* line);
#include "shell_platform.h"
#include "osui_gui.h"
#include "umalloc.h"
#include "osui_tools.h"
#include "osui_ide.h"
#include "fsops.h"
#include "shell_gzip.h"
#include "shell_text.h"
#include "shell_find.h"
#include "shell_calc.h"
#include "shell_sed.h"
#include "shell_more.h"
#include "shell_awk.h"
#include "shell_split.h"
#include "shell_sum.h"
#include "shell_pipe.h"
#include "shell_stream.h"
#include "shell_redir.h"
#include "shell_json.h"
#include "shell_csv.h"
#include "shell_pipeutil.h"
#include "shell_diff3.h"
#include "shell_cron.h"
static const char *shell_var_get(void *c, const char *name);
#include "shell_xargs.h"
#include "shell_script.h"
#include "shell_posix.h"
#include "shell_lines.h"
#include "shell_edit.h"
#include "shell_bc.h"
#include "shell_tar.h"
#include "shell_arcmeta.h"
#include "shell_zip.h"
#include "promptmessage.h"
#include "grpcwire.h"
#include "csig.h"
#include "collab.h"
#include "../kernel/sha256.h"
#include "webeng.h"
#include "os_charset.h"
#include "webrt.h"
#include "shell_util.h"
int shell_collab_sign(const uint8_t* m, int len, uint8_t sig[40], uint8_t pk[128]);
/* US-060: FILE.sig = "pmsig1 pk=<hex> sig=<hex>", Schnorr over
 * SHA-256("pmcert1" || source) with the node's collab key */
static char g_pm_sigrec[400];
static int pm_hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static int pm_hex_load(const char* s, int nbytes, uint8_t* out) {
    int i;
    for (i = 0; i < nbytes; i++) {
        int a = pm_hexval(s[2 * i]);
        int b = pm_hexval(s[2 * i + 1]);
        if (a < 0 || b < 0) return -1;
        out[i] = (uint8_t)(a * 16 + b);
    }
    return 0;
}
static void pm_sig_digest(const char* src, int len, uint8_t d[32]) {
    sha256_ctx_t h;
    sha256_init(&h); sha256_update(&h, (const uint8_t*)"pmcert1", 7); sha256_update(&h, (const uint8_t*)src, (uint32_t)len); sha256_final(&h, d);
}
/* Lot 5 US-060: is this source digest on the local revocation list? */
static int pm_crl_revoked(const uint8_t d[32]);
static void pm_sig_path(const char* f, char* out) {
    int k = 0;
    while (f[k] && k < RAMFS_PATH_MAX - 5) { out[k] = f[k]; k++; }
    out[k++] = '.'; out[k++] = 's'; out[k++] = 'i'; out[k++] = 'g'; out[k] = 0;
}

// ==============================================================================
// STRUCTURES ET DÉFINITIONS
// ==============================================================================

#define MAX_COMMAND_LENGTH 512
/* 32 words (args[MAX_ARGS][128] is 4 KiB on the stack of handle_line;
 * 64 overflowed the shell stack under the VBE GUI). Extra words are now
 * reported (g_parse_truncated) instead of being dropped silently. */
#define MAX_ARGS 32
#define MAX_HISTORY 50
#define MAX_PATH_LENGTH 256
#define MAX_ENV_VARS 32

/* Fournisseurs IA : la selection est persistante pendant la session du shell. */
#define AI_PROVIDER_LOCAL  0
#define AI_PROVIDER_OPENAI 1
/* Valeurs ABI réseau, maintenues sans dépendance directe au pilote noyau. */
#define AI_NETWORK_PROVIDER_OLLAMA 0U
#define AI_NETWORK_PROVIDER_OPENAI 1U

/* Premier profil local cible : modele GGUF quantifie embarque sur le support de boot. */
#define AI_DEFAULT_MODEL "gpt2_124M.bin"

// Couleurs ANSI pour un affichage moderne
#define COLOR_RESET   "\x1b[0m"
#define COLOR_RED     "\x1b[31m"
#define COLOR_GREEN   "\x1b[32m"
#define COLOR_YELLOW  "\x1b[33m"
#define COLOR_BLUE    "\x1b[34m"
#define COLOR_MAGENTA "\x1b[35m"
#define COLOR_CYAN    "\x1b[36m"
#define COLOR_WHITE   "\x1b[37m"
#define COLOR_BRIGHT  "\x1b[1m"

// Structure pour l'historique des commandes
typedef struct {
    char commands[MAX_HISTORY][MAX_COMMAND_LENGTH];
    int count;
    int current;
} command_history_t;

// Structure pour les variables d'environnement
typedef struct {
    char name[64];
    char value[256];
} env_var_t;

// Structure pour les alias de commandes
typedef struct {
    char alias[64];
    char command[256];
} alias_t;

// Structure principale du shell
typedef struct {
    char current_dir[MAX_PATH_LENGTH];
    char prompt[128];
    command_history_t history;
    env_var_t env_vars[MAX_ENV_VARS];
    alias_t aliases[MAX_ENV_VARS];
    int env_count;
    int alias_count;
    int show_colors;
    int ai_mode;
    int ai_provider;
    char ai_model[128];
    int debug_mode;
    int ai_query_count;
    int cmd_ticks;
    int last_rc;
} shell_context_t;

static shell_context_t *g_live_ctx;

void handle_line(shell_context_t* ctx, char* input_buffer);

// ==============================================================================
// APPELS SYSTÈME ET UTILITAIRES DE BASE
// ==============================================================================

// Wrappers pour les appels système
/* While a desktop window runs a command (osui_panes.c), its output is
 * captured here instead of reaching the console. */
static char *g_cap_buf;
static int g_cap_n, g_cap_max;
/* Lot 156: the standard input of a pipeline stage (the output of the
 * stage before it), read through the path /dev/stdin */
static const char *g_pipe_in;
static int g_pipe_in_len;
static int g_pipe_depth;
static int pipe_is_stdin(const char *p) {
    const char *q = SHPIPE_STDIN;
    if (!g_pipe_in || !p) return 0;
    while (*q && *p == *q) { p++; q++; }
    return !*q && !*p;
}
static int g_hist_off;   /* Lot 156: commands run by awk stay out of the history */
static shell_context_t *g_awk_ctx;
static int shell_awk_cmd(const char *cmd, char *out, int cap);
static int shell_awk_pipe(const char *cmd, const char *in, int n, char *out, int cap);
/* Lot 157: one command line built by xargs, run on the shared path with
 * no piped input of its own (the items already came from it) */
static shell_context_t *g_xargs_ctx;
static int shell_xargs_line(const char *cmd, void *unused) {
    static char line[MAX_COMMAND_LENGTH];
    const char *sv_in = g_pipe_in;
    int sv_len = g_pipe_in_len, i;
    (void)unused;
    if (!g_xargs_ctx) return 1;
    for (i = 0; cmd[i] && i < MAX_COMMAND_LENGTH - 1; i++) line[i] = cmd[i];
    line[i] = 0;
    g_pipe_in = 0; g_pipe_in_len = 0;
    g_xargs_ctx->last_rc = 0;
    g_hist_off++;
    handle_line(g_xargs_ctx, line);
    g_hist_off--;
    g_pipe_in = sv_in; g_pipe_in_len = sv_len;
    return g_xargs_ctx->last_rc;
}

void putc(char c) {
    if (g_cap_buf) {
        if (g_cap_n < g_cap_max - 1) g_cap_buf[g_cap_n++] = c;
        return;
    }
    asm volatile("int $0x80" : : "a"(1), "b"(c));
}

static int shell_vga_cmd(unsigned int what);

/* Lot 46: while a window runs a command, the programs it launches (spawn,
 * exec) print into the kernel capture (SYS_OUT_CAPTURE, bounded to
 * OS_OUTCAP_MAX bytes); the shell copies it into the same window buffer,
 * after its own text, at the point where the child returns. */
static int g_outcap_on;
static int sys_out_capture(unsigned int op, void* buf, unsigned int len) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_OUT_CAPTURE), "b"(op), "c"(buf), "d"(len) : "memory");
    return r;
}
static void shell_cap_drain(void) {
    static char chunk[1024];
    int n, i;
    if (!g_outcap_on || !g_cap_buf) return;
    while ((n = sys_out_capture(OS_OUTCAP_READ, chunk, sizeof(chunk))) > 0)
        for (i = 0; i < n; i++) putc(chunk[i]);
}

void exit_program(int code) { 
    asm volatile("int $0x80" : : "a"(0), "b"(code)); 
}

void gets(char* buffer, int size) { 
    asm volatile("int $0x80" : : "a"(5), "b"(buffer), "c"(size)); 
}

int sys_getchar(void) {
    int c;
    /* ebx=1: return at once when no key is waiting. keyboard_getc spins
     * inside the syscall, and IRQ0 does not preempt that frame, so the
     * networker and p2p_tick stay frozen while the peer-down timer runs. */
    asm volatile("int $0x80" : "=a"(c) : "a"(2), "b"(1));
    return c;
}

int exec(const char* path, char* argv[]) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(6), "b"(path), "c"(argv));
    shell_cap_drain();   /* Lot 46: the child has exited, its output in order */
    return result;
}

int spawn(const char* path, char* argv[]) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(7), "b"(path), "c"(argv));
    return result;
}

void yield() {
    asm volatile("int $0x80" : : "a"(4));
}

int sys_listdir(const char* path, os_dirent_t* out, int max_n) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LISTDIR), "b"(path), "c"(out), "d"(max_n));
    return result;
}

int sys_readfile(const char* path, char* buf, int max) {
    int result;
    if (pipe_is_stdin(path)) {
        int k, n = g_pipe_in_len < max ? g_pipe_in_len : max;
        for (k = 0; k < n; k++) buf[k] = g_pipe_in[k];
        return n;
    }
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_READFILE), "b"(path), "c"(buf), "d"(max));
    return result;
}

int sys_getpid(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_GETPID));
    return result;
}

int sys_ps(os_proc_t* out, int max_n) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_PS), "b"(out), "c"(max_n));
    return result;
}

int sys_kill_pid(int pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_KILL), "b"(pid));
    return result;
}

unsigned int sys_ticks(void) {
    unsigned int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TICKS));
    return result;
}

unsigned int sys_net_status(void) {
    unsigned int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_NET_STATUS));
    return result;
}

unsigned int sys_llm_session_status(void) {
    unsigned int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LLM_SESSION_STATUS));
    return result;
}

int sys_llm_acquire_start(const os_llm_acquire_start_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LLM_ACQUIRE_START), "b"(request));
    return result;
}
int sys_llm_configure_openai(const os_llm_openai_credential_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LLM_OPENAI_CREDENTIAL), "b"(request));
    return result;
}

int sys_llm_poll_tls(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LLM_POLL_TLS));
    return result;
}

int sys_llm_request(const os_llm_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_LLM_REQUEST), "b"(request));
    return result;
}

int sys_llm_poll_text(os_llm_text_result_t* result) {
    int status;
    asm volatile("int $0x80" : "=a"(status) : "a"(SYS_LLM_POLL_TEXT), "b"(result));
    return status;
}

int sys_llm_poll_sse(os_llm_text_result_t* result) {
    int status;
    asm volatile("int $0x80" : "=a"(status) : "a"(SYS_LLM_POLL_SSE), "b"(result));
    return status;
}

int sys_llm_reset_for_request(void) {
    int status;
    asm volatile("int $0x80" : "=a"(status) : "a"(SYS_LLM_RESET_FOR_REQUEST));
    return status;
}

int sys_llm_close(void) {
    int status;
    asm volatile("int $0x80" : "=a"(status) : "a"(SYS_LLM_CLOSE));
    return status;
}

int sys_peer_listen(const os_peer_listen_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_PEER_LISTEN), "b"(request));
    return result;
}

int sys_peer_tls_poll(const os_peer_tls_poll_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_PEER_TLS_POLL), "b"(request));
    return result;
}

int sys_peer_accept(const os_peer_accept_request_t* request) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_PEER_ACCEPT), "b"(request));
    return result;
}

int sys_meminfo(os_meminfo_t* info) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_MEMINFO), "b"(info));
    return result;
}

int sys_task_metrics(int pid, os_task_metrics_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_METRICS), "b"(pid), "c"(out));
    return result;
}

int sys_task_set_priority(int pid, unsigned int priority) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SET_PRIORITY), "b"(pid), "c"(priority));
    return result;
}

int sys_task_wait(int pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_WAIT), "b"(pid));
    return result;
}

int sys_task_set_name(int pid, const char* name) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SET_NAME), "b"(pid), "c"(name));
    return result;
}

int sys_task_capacity(os_task_capacity_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CAPACITY), "b"(out));
    return result;
}

int sys_task_child_result(int pid, os_task_exit_result_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT), "b"(pid), "c"(out));
    return result;
}

int sys_task_child_result_list(os_task_exit_history_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT_LIST), "b"(out));
    return result;
}

int sys_task_child_result_ack(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT_ACK));
    return result;
}

int sys_task_child_result_observe(uint32_t expected, os_task_exit_history_observation_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT_OBSERVE), "b"(expected), "c"(out));
    return result;
}

int sys_task_child_result_find(int pid, os_task_exit_result_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT_FIND), "b"(pid), "c"(out));
    return result;
}

int sys_task_child_result_forget(int pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_RESULT_FORGET), "b"(pid));
    return result;
}

int sys_task_suspend(int pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUSPEND), "b"(pid));
    return result;
}

int sys_task_resume(int pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_RESUME), "b"(pid));
    return result;
}

int sys_task_kill_children(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_KILL_CHILDREN));
    return result;
}

int sys_task_children(os_task_children_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILDREN), "b"(out));
    return result;
}

int sys_task_wait_any(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_WAIT_ANY));
    return result;
}

int sys_task_child_exit_count(os_task_child_exit_count_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_CHILD_EXIT_COUNT), "b"(out));
    return result;
}

int sys_task_delegate_child(int child_pid, int supervisor_pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_DELEGATE_CHILD),
                 "b"(child_pid), "c"(supervisor_pid));
    return result;
}

int sys_task_supervision_events(os_task_supervision_events_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENTS), "b"(out));
    return result;
}

int sys_task_supervision_events_ack(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENTS_ACK));
    return result;
}

int sys_task_supervision_events_observe(uint32_t expected_generation,
                                        os_task_supervision_events_observation_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENTS_OBSERVE),
                 "b"(expected_generation), "c"(out));
    return result;
}

int sys_task_supervision_event_find(uint32_t sequence, os_task_supervision_event_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENT_FIND),
                 "b"(sequence), "c"(out));
    return result;
}

int sys_task_supervision_event_forget(uint32_t sequence) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENT_FORGET),
                 "b"(sequence));
    return result;
}

int sys_task_supervision_summary(os_task_supervision_summary_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_SUMMARY), "b"(out));
    return result;
}

int sys_task_supervision_notify(uint32_t enabled) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_NOTIFY), "b"(enabled));
    return result;
}

int sys_task_supervision_notify_filter(uint32_t mask) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_NOTIFY_FILTER), "b"(mask));
    return result;
}

int sys_task_supervision_notify_status(os_task_supervision_notify_status_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_NOTIFY_STATUS), "b"(out));
    return result;
}

int sys_task_supervision_watch(int child_pid, uint32_t enabled) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_WATCH),
                 "b"(child_pid), "c"(enabled));
    return result;
}

int sys_task_supervision_watch_status(os_task_supervision_watch_status_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_WATCH_STATUS), "b"(out));
    return result;
}

int sys_task_supervision_delivery_stats(os_task_supervision_delivery_stats_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_DELIVERY_STATS), "b"(out));
    return result;
}

int sys_task_supervision_delivery_stats_ack(void) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_DELIVERY_STATS_ACK));
    return result;
}

int sys_task_supervision_event_replay(uint32_t sequence) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_EVENT_REPLAY), "b"(sequence));
    return result;
}

int sys_task_supervision_priority(int child_pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_PRIORITY), "b"(child_pid));
    return result;
}

int sys_task_supervision_priority_status(os_task_supervision_priority_status_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_PRIORITY_STATUS), "b"(out));
    return result;
}

int sys_task_supervision_notify_budget(uint32_t limit) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_NOTIFY_BUDGET), "b"(limit));
    return result;
}

int sys_task_supervision_notify_budget_status(os_task_supervision_notify_budget_status_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_SUPERVISION_NOTIFY_BUDGET_STATUS), "b"(out));
    return result;
}

int sys_fat16_read(const char* name, char* buffer, uint32_t max) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_FAT16_READ), "b"(name), "c"(buffer), "d"(max));
    return result;
}

int sys_fat16_list(os_fat16_dirent_t* out, uint32_t capacity) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_FAT16_LIST), "b"(out), "c"(capacity));
    return result;
}

int sys_mkdir(const char* path) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_MKDIR), "b"(path));
    return result;
}

int sys_unlink(const char* path) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_UNLINK), "b"(path));
    return result;
}

int sys_writefile(const char* path, const char* buf, int n) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_WRITEFILE), "b"(path), "c"(buf), "d"(n));
    return result;
}

int sys_stat(const char* path, os_dirent_t* out) {
    int result;
    if (out && pipe_is_stdin(path)) {
        out->name[0] = 0;
        out->size = (uint32_t)g_pipe_in_len;
        out->flags = OS_DIRENT_FILE;
        return 0;
    }
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_STAT), "b"(path), "c"(out));
    return result;
}

int sys_rename(const char* oldpath, const char* newpath) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_RENAME), "b"(oldpath), "c"(newpath));
    return result;
}

int sys_copy(const char* src, const char* dst) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_COPY), "b"(src), "c"(dst));
    return result;
}

int sys_append(const char* path, const char* buf, int n) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_APPEND), "b"(path), "c"(buf), "d"(n));
    return result;
}

int sys_gpt2_generate(const char* prompt, char* out, int max) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_GPT2_GENERATE), "b"(prompt), "c"(out), "d"(max));
    return result;
}

int sys_gpt2_gguf_generate(const char* prompt, char* out, int max) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_GPT2_GGUF_GENERATE), "b"(prompt), "c"(out), "d"(max));
    return result;
}

int sys_gpt2_gguf_continue(char* out, int max) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_GPT2_GGUF_CONTINUE), "c"(out), "d"(max));
    return result;
}

int sys_ipc_send(int target_pid, const os_ipc_payload_t* payload) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_IPC_SEND), "b"(target_pid), "c"(payload));
    return result;
}

int sys_ipc_receive(os_ipc_message_t* message) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_IPC_RECV), "b"(message));
    return result;
}

int sys_service_register(const char* name) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_REGISTER), "b"(name));
    return result;
}

int sys_service_lookup(const char* name) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_LOOKUP), "b"(name));
    return result;
}

int sys_service_status(const char* name, os_service_status_t* status) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_STATUS), "b"(name), "c"(status));
    return result;
}

/* Live Statut / Fichiers / Admin windows: the same syscalls as uptime,
 * mem, ps, ls and service-status (userspace/osui_panes.c). */
/* P2P / Collab / Prod / Support windows: the real shell command, its
 * printed output captured (same handlers as typed in the terminal). */
/* Lot 46: one capture path for every window run (panes, tool windows):
 * the shell's own text (g_cap_buf) and the programs it launches (kernel
 * capture), one bounded buffer, notes for every cut. */
static void shell_cap_open(char *out, int max) {
    g_cap_buf = out; g_cap_n = 0; g_cap_max = max;
    g_outcap_on = sys_out_capture(OS_OUTCAP_BEGIN, 0, 0) == 0;
}

static int shell_cap_close(char *out, int max) {
    int rc;
    if (g_outcap_on) {
        os_outcap_stat_t st;
        char note[OSUI_TOOL_COLS * 2];
        unsigned int t0 = sys_ticks();
        /* a spawned program runs on its own: wait for it a bounded time
         * (50 ticks), then what it prints later goes to the console */
        while (sys_out_capture(OS_OUTCAP_STAT, &st, sizeof(st)) == 0 && st.live > 0 && sys_ticks() - t0 < 50U) {
            shell_cap_drain();
            yield();
        }
        shell_cap_drain();
        if (sys_out_capture(OS_OUTCAP_STAT, &st, sizeof(st)) != 0) st.total = st.dropped = st.untracked = st.live = 0;
        (void)sys_out_capture(OS_OUTCAP_END, 0, 0);
        g_outcap_on = 0;
        if (osui_tool_spawn_note(note, (int)sizeof(note), &st) > 0) {
            int i;
            for (i = 0; note[i]; i++) putc(note[i]);
        }
    }
    out[g_cap_n] = 0;
    if (g_cap_n >= max - 1) {
        const char *trunc_msg = "\n[SORTIE TRONQUEE - Limite 64 Kio atteinte]\n";
        int tlen = strlen(trunc_msg);
        if (max > tlen + 1) strcpy(out + max - 1 - tlen, trunc_msg);
    }
    rc = strlen(out);
    g_cap_buf = 0;
    return rc;
}

static int shell_pane_run(const char *cmd, char *out, int max) {
    if (!cmd || !out || max <= 1 || g_cap_buf) return -1;
    shell_cap_open(out, max);
    if (cmd[0] == 'p' && cmd[1] == '2' && cmd[2] == 'p') (void)shell_p2p_line(cmd);
    else if (cmd[0] == 'c') (void)shell_collab_line(cmd);
    else (void)shell_prod_line(cmd);
    return shell_cap_close(out, max);
}

static const osui_pane_src_t k_pane_src = {
    sys_listdir, sys_ps, sys_meminfo, sys_ticks, sys_service_status, shell_pane_run
};

int sys_service_grant(const char* name, int target_pid) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_GRANT), "b"(name), "c"(target_pid));
    return result;
}

int sys_service_notify(const char* name) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_NOTIFY), "b"(name));
    return result;
}

int sys_service_backend_token(const char* name, uint32_t* out_token) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_BACKEND_TOKEN), "b"(name), "c"(out_token));
    return result;
}

int sys_task_identity_key_read(uint32_t* out_key) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_TASK_IDENTITY_KEY), "b"(out_key));
    return result;
}

int sys_ipc_spill_drops(os_ipc_spill_drops_t* out_drops) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_IPC_SPILL_DROPS), "b"(out_drops));
    return result;
}

int sys_service_right_token(const char* name, uint32_t* out_token) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_RIGHT_TOKEN), "b"(name), "c"(out_token));
    return result;
}

int sys_service_event_pull(os_service_event_pull_t* out) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_SERVICE_EVENT_PULL), "b"(out));
    return result;
}

int sys_mount_journal(uint32_t op, uint32_t arg1, uint32_t arg2) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_MOUNT_JOURNAL), "b"(op), "c"(arg1), "d"(arg2));
    return result;
}

int sys_vfs_backend_read(const char* path, char* buffer, uint32_t max) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_VFS_BACKEND_READ), "b"(path), "c"(buffer), "d"(max));
    return result;
}

int sys_vfs_backend_write(const char* path, const char* data, uint32_t size) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_VFS_BACKEND_WRITE), "b"(path), "c"(data), "d"(size));
    return result;
}

int sys_vfs_overlay_unlink(const char* path) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_VFS_OVERLAY_UNLINK), "b"(path));
    return result;
}

int sys_vfs_overlay_rename(const char* oldpath, const char* newpath) {
    int result;
    asm volatile("int $0x80" : "=a"(result) : "a"(SYS_VFS_OVERLAY_RENAME), "b"(oldpath), "c"(newpath));
    return result;
}

static uint32_t vfs_request_counter = 0U;
static os_ipc_deferred_t ipc_deferred;

static uint32_t next_vfs_request_id(void) {
    vfs_request_counter++;
    if (vfs_request_counter == 0U) vfs_request_counter++;
    return vfs_request_counter;
}

/* Routeur général Ring 3 des réponses IPC. Une corrélation comprend le PID
 * source, le type et l’identifiant : les messages discordants sont conservés
 * dans une file statique pour leur consommateur légitime. */
#define IPC_REPLY_WAIT_TURNS 8U
#define VFS_READ_REPLY_WAIT_TURNS 24U
static int wait_ipc_reply_turns(int expected_sender, uint32_t type, uint32_t request_id,
                                os_ipc_message_t* out, uint32_t turns) {
    int rc;
    uint32_t attempt;
    if (!out || expected_sender <= 0) return OS_IPC_BAD_MESSAGE;
    rc = os_ipc_deferred_take_matching_from(&ipc_deferred, expected_sender, type,
                                            request_id, out);
    for (attempt = 0U; attempt < turns && rc == OS_IPC_EMPTY; attempt++) {
        int saved;
        yield();
        rc = sys_ipc_receive(out);
        if (rc == 0) {
            if (out->sender_pid == expected_sender && out->type == type &&
                out->request_id == request_id) return 0;
            saved = os_ipc_deferred_push(&ipc_deferred, out);
            rc = saved == 0 ? OS_IPC_EMPTY : saved;
        }
    }
    return rc;
}

static int wait_ipc_reply(int expected_sender, uint32_t type, uint32_t request_id,
                          os_ipc_message_t* out) {
    return wait_ipc_reply_turns(expected_sender, type, request_id, out, IPC_REPLY_WAIT_TURNS);
}

static int wait_vfs_read_reply(int expected_sender, uint32_t request_id, os_ipc_message_t* out) {
    return wait_ipc_reply_turns(expected_sender, OS_IPC_VFS_READ_REPLY, request_id, out,
                                VFS_READ_REPLY_WAIT_TURNS);
}

void print_string(const char* str);
static void print_fs_err(const char* cmd, int rc);
/* The kernel VFS through the shared file library (userspace/fsops.c): the
 * desktop file explorer and text editor use the same functions. The
 * ramfs fallbacks below only cover paths the kernel VFS does not know. */
const fsops_io_t shell_fs_io = {
    sys_stat, sys_listdir, sys_readfile, sys_writefile, sys_mkdir, sys_unlink, sys_rename, sys_copy
};

static void print_fs_ok(const char* cmd, const char* name) {
    print_string(cmd);
    print_string(" ok ");
    print_string(name);
    print_string("\n");
}


// ==============================================================================
// FONCTIONS UTILITAIRES MODERNES
// ==============================================================================

int strlen(const char* str) {
    int len = 0;
    while (str[len] != '\0') len++;
    return len;
}

int strcmp(const char* s1, const char* s2) {
    int i = 0;
    while (s1[i] != '\0' && s2[i] != '\0') {
        if (s1[i] != s2[i]) return s1[i] - s2[i];
        i++;
    }
    return s1[i] - s2[i];
}

void strcpy(char* dest, const char* src) {
    int i = 0;
    while (src[i] != '\0') {
        dest[i] = src[i];
        i++;
    }
    dest[i] = '\0';
}

int strncmp(const char* s1, const char* s2, int n) {
    for (int i = 0; i < n; i++) {
        if (s1[i] != s2[i]) return s1[i] - s2[i];
        if (s1[i] == '\0') break;
    }
    return 0;
}

char* strstr(const char* haystack, const char* needle) {
    if (*needle == '\0') return (char*)haystack;
    
    for (int i = 0; haystack[i] != '\0'; i++) {
        int j = 0;
        while (haystack[i + j] == needle[j] && needle[j] != '\0') j++;
        if (needle[j] == '\0') return (char*)&haystack[i];
    }
    return NULL;
}

void strcat(char* dest, const char* src) {
    int dest_len = strlen(dest);
    int i = 0;
    while (src[i] != '\0') {
        dest[dest_len + i] = src[i];
        i++;
    }
    dest[dest_len + i] = '\0';
}

// Fonctions d'affichage modernes
void print_string(const char* str) {
    for (int i = 0; str[i] != '\0'; i++) {
        putc(str[i]);
    }
}

void backspace() {
    putc('');
    putc(' ');
    putc('');
}

void print_colored(const char* str, const char* color) {
    print_string(color);
    print_string(str);
    print_string(COLOR_RESET);
}

void print_info(const char* str) {
    print_colored("[INFO] ", COLOR_BLUE);
    print_string(str);
    print_string("\n");
}

void print_success(const char* str) {
    print_colored("[OK] ", COLOR_GREEN);
    print_string(str);
    print_string("\n");
}

void print_warning(const char* str) {
    print_colored("[WARN] ", COLOR_YELLOW);
    print_string(str);
    print_string("\n");
}

void print_error(const char* str) {
    print_colored("[ERROR] ", COLOR_RED);
    print_string(str);
    print_string("\n");
}

static int parse_int(const char* s) {
    int n = 0;
    int sign = 1;
    int i = 0;
    if (!s || s[0] == '\0') return 0;
    if (s[0] == '-') { sign = -1; i++; }
    for (; s[i] != '\0'; i++) {
        if (s[i] < '0' || s[i] > '9') break;
        n = n * 10 + (s[i] - '0');
    }
    return sign * n;
}

static void print_uint(uint32_t v) {
    char buf[16];
    int i = 0;
    do {
        buf[i++] = (char)('0' + (v % 10U));
        v /= 10U;
    } while (v != 0U);
    while (i > 0) putc(buf[--i]);
}

static void print_int(int n) {
    char buf[16];
    int i = 0;
    unsigned int v;
    if (n < 0) {
        putc('-');
        v = (unsigned int)(-n);
    } else {
        v = (unsigned int)n;
    }
    if (v == 0) {
        putc('0');
        return;
    }
    while (v > 0 && i < 15) {
        buf[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i--) putc(buf[i]);
}

static char* find_char(const char* s, char c) {
    if (!s) return 0;
    while (*s) {
        if (*s == c) return (char*)s;
        s++;
    }
    return 0;
}

static void print_ramfs_err(const char* cmd, int err) {
    print_colored("[ERROR] ", COLOR_RED);
    print_string(cmd);
    print_string(": ");
    print_string(ramfs_strerror(err));
    print_string("\n");
}

static void resolve_arg(shell_context_t* ctx, const char* arg, char* out) {
    ramfs_resolve(ctx->current_dir, arg ? arg : ".", out, RAMFS_PATH_MAX);
}

// ==============================================================================
// GESTION DE L'HISTORIQUE ET DE L'ENVIRONNEMENT
// ==============================================================================

/* Lot 49: the desktop explorer lists the kernel VFS (fsops), while `ls`
 * also lists the shell ramfs. /docs, /home and /home/user (HOME) exist in
 * the ramfs from boot. They are copied into the kernel VFS only when the
 * desktop starts, so a text boot leaves the overlay empty. */
static void shell_share_home_docs(void) {
    static const char *const dirs[] = {"/docs", "/home", "/home/user"};
    static const char readme[] = "Documentation MOHHDY (VFS RAM pedagogique).\n";
    os_dirent_t st;
    int i;
    for (i = 0; i < 3; i++)
        if (sys_stat(dirs[i], &st) != 0) (void)sys_mkdir(dirs[i]);
    if (sys_stat("/docs/readme.txt", &st) != 0)
        (void)sys_writefile("/docs/readme.txt", readme, (uint32_t)(sizeof(readme) - 1U));
}

void init_shell_context(shell_context_t* ctx) {
    strcpy(ctx->current_dir, "/");
    strcpy(ctx->prompt, "MOHHDY>");
    ctx->history.count = 0;
    ctx->history.current = 0;
    ctx->env_count = 0;
    ctx->alias_count = 0;
    ctx->show_colors = 1;
    ctx->ai_mode = 1;
    ctx->ai_provider = AI_PROVIDER_LOCAL;
    strcpy(ctx->ai_model, AI_DEFAULT_MODEL);
    ctx->debug_mode = 0;
    ctx->ai_query_count = 0;
    ctx->cmd_ticks = 0;
    ctx->last_rc = 0;
    os_ipc_deferred_init(&ipc_deferred);
    
    // Initialiser quelques variables d'environnement par défaut
    strcpy(ctx->env_vars[0].name, "PATH");
    strcpy(ctx->env_vars[0].value, "/bin:/usr/bin");
    strcpy(ctx->env_vars[1].name, "HOME");
    strcpy(ctx->env_vars[1].value, "/home/user");
    strcpy(ctx->env_vars[2].name, "SHELL");
    strcpy(ctx->env_vars[2].value, "ai-shell");
    strcpy(ctx->env_vars[3].name, "MOHHDY_VERSION");
    strcpy(ctx->env_vars[3].value, "6.0");
    strcpy(ctx->env_vars[4].name, "USER");
    strcpy(ctx->env_vars[4].value, "root");
    ctx->env_count = 5;

    ramfs_init();
    /* /docs and /home stay in the shell ramfs until the desktop starts.
     * Creating them here would put them in the kernel overlay, and the
     * vfs-service contract requires overlay/ to list count 0 at boot. */
    procsim_init();
    osui_runtime_init();
}

void add_to_history(shell_context_t* ctx, const char* command) {
    if (strlen(command) == 0) return;
    
    int idx = ctx->history.count % MAX_HISTORY;
    strcpy(ctx->history.commands[idx], command);
    ctx->history.count++;
    if (ctx->history.count > MAX_HISTORY) {
        ctx->history.count = MAX_HISTORY;
    }
}

char* get_env_var(shell_context_t* ctx, const char* name) {
    for (int i = 0; i < ctx->env_count; i++) {
        if (strcmp(ctx->env_vars[i].name, name) == 0) {
            return ctx->env_vars[i].value;
        }
    }
    return NULL;
}

void set_env_var(shell_context_t* ctx, const char* name, const char* value) {
    // Chercher si elle existe déjà
    for (int i = 0; i < ctx->env_count; i++) {
        if (strcmp(ctx->env_vars[i].name, name) == 0) {
            strcpy(ctx->env_vars[i].value, value);
            return;
        }
    }
    
    // Ajouter une nouvelle variable
    if (ctx->env_count < MAX_ENV_VARS) {
        strcpy(ctx->env_vars[ctx->env_count].name, name);
        strcpy(ctx->env_vars[ctx->env_count].value, value);
        ctx->env_count++;
    }
}

/* Lot 157: unset NAME (the table keeps its order) */
void unset_env_var(shell_context_t* ctx, const char* name) {
    int i, j;
    for (i = 0; i < ctx->env_count; i++) {
        if (strcmp(ctx->env_vars[i].name, name) == 0) {
            for (j = i; j < ctx->env_count - 1; j++) ctx->env_vars[j] = ctx->env_vars[j + 1];
            ctx->env_count--;
            return;
        }
    }
}

// ==============================================================================
// PARSEUR DE COMMANDES AVANCÉ
// ==============================================================================

/* What the last parse_command call lost (SHELL_PARSE_* bits, 0 if none). */
static int g_parse_truncated = 0;
/* Whole-answer GGUF latency: the kernel only records the last 109/110
 * step, so the shell times the full ai / ai-continue answer itself. */
static unsigned int g_gguf_answer_ticks = 0;
static unsigned int g_gguf_answer_steps = 0;


int parse_command(const char* input, char* command, char args[MAX_ARGS][128], int* arg_count) {
    /* Bounded parser (shell_util.c): the old loop could write past a
     * 128-byte argument and dropped words beyond MAX_ARGS without notice. */
    return shell_parse_line(input, command, 128, args, MAX_ARGS, arg_count, &g_parse_truncated);
}

// ==============================================================================
// COMMANDES SHELL MODERNES
// ==============================================================================

void cmd_help(shell_context_t* ctx, char args[][128], int arg_count) {
    print_colored("\n=== MOHHDY Shell v6.0 - Aide Complète ===\n", COLOR_CYAN);
    
    print_colored("COMMANDES SYSTÈME :\n", COLOR_YELLOW);
    print_string("  ls [path]          - Lister initrd + overlay noyau\n");
    print_string("  cat <file>         - Afficher un fichier (overlay puis initrd)\n");
    print_string("  stat <path>        - Type et taille (syscall SYS_STAT)\n");
    print_string("  test f|d|e <path>  - Tester fichier/dossier (SYS_STAT)\n");
    print_string("  [ f|d|e <path> ]   - Alias de test\n");
    print_string("  cd <path>          - Changer de répertoire\n");
    print_string("  pwd                - Afficher le répertoire courant\n");
    print_string("  mkdir <dir>        - Créer un répertoire (overlay noyau)\n");
    print_string("  rmdir <dir>        - Supprimer un répertoire vide\n");
    print_string("  cp <src> <dest>    - Copier fichier ou dossier overlay\n");
    print_string("  mv <src> <dest>    - Deplacer fichier ou dossier overlay\n");
    print_string("  rm <file>          - Supprimer un fichier\n");
    
    print_colored("\nCOMMANDES PROCESSUS :\n", COLOR_YELLOW);
    print_string("  ps                 - Afficher les processus\n");
    print_string("  spawn <prog>       - Lancer un programme (cede le CPU une fois)\n");
    print_string("  yield              - Ceder le CPU (SYS_YIELD, cooperatif)\n");
    print_string("  ipc-send <pid> <txt> - Envoyer un message IPC borne\n");
    print_string("  ipc-recv           - Lire un message IPC non bloquant\n");
    print_string("  service-publish <nom> - Publier un nom de service detenue par ce shell\n");
    print_string("  service-grant <nom> <pid> - Transferer un nom possede a une tache utilisateur\n");
    print_string("  service-find <nom> - Resoudre un service nomme\n");
    print_string("  service-status <nom> - Afficher la capacite IPC d'un service\n");
    print_string("  service-watch <nom> - S'abonner aux changements de proprietaire\n");
    print_string("  service-event-pull - Retirer le plus vieil evenement non acquitte\n");
    print_string("  cap-token - Lire le jeton backend vfs du shell\n");
    print_string("  id-key - Lire la cle d'identite de cette tache\n");
    print_string("  spill-drops - Lire les copies IPC perdues, service et supervision\n");
    print_string("  right-token <nom> - Lire le droit du nom dont ce shell est titulaire\n");
    print_string("  mount-journal-add <prefixe/> <source> - Journaliser un montage disque\n");
    print_string("  mount-journal - Lister les montages du journal\n");
    print_string("  vfs-backend-probe <fichier> - Verifier le backend VFS reserve\n");
    print_string("  vfs-backend-write-probe <fichier> <texte> - Verifier l'ecriture backend reservee\n");
    print_string("  vfs-backend-remove-probe <fichier> - Verifier la suppression backend reservee\n");
    print_string("  vfs-backend-rename-probe <src> <dst> - Verifier le renommage backend reserve\n");
    print_string("  vfs-grant <pid>      - Demander au serveur VFS de transferer son nom\n");
    print_string("  vfs-backend-grant <pid> - Deleguer sans transfert un acces backend VFS\n");
    print_string("  vfs-backend-grant-read <pid> - Deleguer lecture backend VFS seulement\n");
    print_string("  vfs-backend-grant-mutate <pid> - Deleguer mutation backend VFS seulement\n");
    print_string("  vfs-backend-revoke <pid> - Retirer explicitement un acces backend VFS\n");
    print_string("  vfs-backend-status <pid> - Consulter le profil backend VFS d'un PID\n");
    print_string("  vfs-backend-list      - Lister les profils backend VFS actifs\n");
    print_string("  vfs-backend-observe <generation> - Observer un inventaire backend VFS\n");
    print_string("  vfs-read <fichier>   - Lire un fichier via le service VFS nomme\n");
    print_string("  vfs-stat <fichier>   - Lire les metadonnees via le service VFS nomme\n");
    print_string("  vfs-list <repertoire/> - Lister un repertoire monte via le service VFS\n");
    print_string("  vfs-mkdir <chemin> - Creer un repertoire via un montage overlay VFS\n");
    print_string("  vfs-rmdir <chemin> - Supprimer un repertoire vide via un montage overlay VFS\n");
    print_string("  vfs-list-page <repertoire/> <depart> - Lire une page VFS mediee\n");
    print_string("  vfs-list-observe <repertoire/> <depart> <generation> - Lire une page coherente\n");
    print_string("  vfs-stats            - Afficher les compteurs volatils du serveur VFS\n");
    print_string("  vfs-mount-add <prefixe/> <initrd|overlay> - Ajouter un alias VFS\n");
    print_string("  vfs-mount-remove <prefixe/> - Retirer un alias VFS dynamique\n");
    print_string("  vfs-write <chemin> <texte> - Ecrire via le montage VFS overlay/\n");
    print_string("  vfs-remove <chemin>  - Supprimer via le montage VFS overlay/\n");
    print_string("  vfs-rename <src> <dst> - Renommer via le montage VFS overlay/\n");
    print_string("  kill <pid>         - Terminer un processus\n");
    print_string("  jobs               - Afficher les tâches\n");
    print_string("  top                - Moniteur système\n");
    print_string("  getpid             - PID du shell (syscall SYS_GETPID)\n");
    
    print_colored("\nCOMMANDES SYSTÈME :\n", COLOR_YELLOW);
    print_string("  sysinfo            - Informations système\n");
    print_string("  task-metrics <pid> - Télémétrie d’une tâche\n");
    print_string("  task-priority <pid> <1|2|3> - Politique CPU locale\n");
    print_string("  task-name <pid> <nom> - Renommer soi ou un enfant direct\n");
    print_string("  task-capacity       - Capacité globale volatile des tâches\n");
    print_string("  task-suspend <pid> - Suspendre un enfant direct prêt\n");
    print_string("  task-resume <pid>  - Reprendre un enfant direct suspendu\n");
    print_string("  kill-children      - Terminer tous les enfants directs\n");
    print_string("  children           - Instantané des enfants directs actifs\n");
    print_string("  wait-any-result    - Attendre la prochaine sortie enfant\n");
    print_string("  child-exit-count   - Total local des sorties enfants\n");
    print_string("  task-delegate <enfant> <pid> - Déléguer la supervision directe\n");
    print_string("  task-events        - Journal borné de supervision locale\n");
    print_string("  task-events-observe <gen> - Lire le journal à une génération\n");
    print_string("  task-events-clear  - Acquitter le journal de supervision\n");
    print_string("  task-event <seq>   - Consulter une transition retenue\n");
    print_string("  task-events-forget <seq> - Oublier une transition retenue\n");
    print_string("  task-summary       - Instantané consolidé de supervision\n");
    print_string("  task-events-notify <on|off> - Notifications IPC locales de supervision\n");
    print_string("  task-events-filter <all|exit|suspend|resume|delegate-out|delegate-in|none> - Filtrer les notifications\n");
    print_string("  task-events-notify-status - Etat local de souscription et filtre\n");
    print_string("  task-events-watch <pid> - Cibler un enfant direct pour les notifications\n");
    print_string("  task-events-unwatch <pid> - Retirer un enfant de la watchlist\n");
    print_string("  task-events-watch-clear - Désactiver et vider la watchlist\n");
    print_string("  task-events-watch-status - Etat local de la watchlist\n");
    print_string("  task-events-notify-stats - Compteurs locaux de livraison detaillee\n");
    print_string("  task-events-notify-stats-clear - Acquitter les compteurs de livraison\n");
    print_string("  task-event-replay <seq> - Rediffuser une transition retenue\n");
    print_string("  task-priority-child <pid|off> - Choisir l’enfant supervise prioritaire\n");
    print_string("  task-priority-child-status - Lire la priorite de supervision\n");
    print_string("  task-events-budget <n|off> - Limiter les notifications detaillees\n");
    print_string("  task-events-budget-status - Lire le budget de notifications\n");
    print_string("  child-result <pid> - Dernier résultat local d’un enfant terminé\n");
    print_string("  child-results      - Historique borné de résultats enfants\n");
    print_string("  child-results-clear - Acquitter l’historique enfant local\n");
    print_string("  child-results-observe <gen> - Observer l’historique à une génération\n");
    print_string("  child-result-any <pid> - Chercher un résultat enfant retenu\n");
    print_string("  child-results-forget <pid> - Acquitter un résultat enfant\n");
    print_string("  wait <pid>         - Attendre la sortie d’un enfant direct\n");
    print_string("  wait-result <pid>  - Attendre puis afficher le résultat enfant\n");
    print_string("  mem                - Utilisation mémoire\n");
    print_string("  uptime             - Temps de fonctionnement\n");
    print_string("  date               - Date et heure\n");
    print_string("  whoami             - Utilisateur courant\n");
    
    print_colored("\nCOMMANDES SHELL :\n", COLOR_YELLOW);
    print_string("  history            - Historique des commandes\n");
    print_string("  term-dump          - Grille console visible sur la ligne serie\n");
    print_string("  alias <name>=<cmd> - Créer un alias\n");
    print_string("  unalias <name>     - Supprimer un alias\n");
    print_string("  env                - Variables d'environnement\n");
    print_string("  export <var>=<val> - Définir une variable\n");
    print_string("  which <cmd>        - Trouver l'emplacement d'une commande\n");
    print_string("  rc                 - Dernier code retour ($?)\n");
    
    print_colored("\nCOMMANDES INTELLIGENCE ARTIFICIELLE :\n", COLOR_YELLOW);
    print_string("  ai <question>      - Poser une question à l'IA\n");
    print_string("  ai-mode [on|off]   - Activer/désactiver le mode IA\n");
    print_string("  ai-help            - Aide sur l'utilisation de l'IA\n");
    print_string("  ai-stats           - Statistiques de l'IA\n");
    print_string("  ai-provider [nom]  - Choisir local ou openai\n");
    print_string("  ai-model [action]  - Lister ou choisir le modele local\n");
    print_string("  ai-runtime         - Etat du moteur IA et des prerequis\n");
    print_string("  ai-continue        - Poursuivre la phrase de la session GGUF locale\n");
    print_string("  ai-acquire <hote> [port] - Demarrer DHCP, DNS et TCP LLM sans secret\n");
    print_string("  ai-peer-listen [port] - Ecoute TCP passive guest (apres bail DHCP)\n");
    print_string("  ai-peer-accept [attempts] [established] - SYN-ACK guest ou ESTABLISHED\n");
    print_string("  ai-peer-tls-poll - Role serveur TLS 1.2 guest (SH..Finished)\n");
    print_string("  ai-tls-poll         - Piloter SYN-ACK/TLS avec les materiaux noyau\n");
    print_string("  ai-request <f> <m> <p> <q> - Emettre POST LLM apres TLS authentifie\n");
    print_string("  ai-stream-request <f> <m> <p> <q> - Emettre POST LLM SSE chiffre\n");
    print_string("  ai-text-poll       - Lire le texte LLM extrait par le noyau\n");
    print_string("  ai-sse-poll        - Lire un delta SSE LLM extrait par le noyau\n");
    print_string("  ai-next            - Rearmer une session LLM apres sa reponse\n");
    print_string("  ai-close           - Annuler la session LLM et purger ses secrets\n");
    print_string("  net-if [static IP MASQUE PASSERELLE | dhcp] - Configuration de l'interface\n");
    print_string("  fetch [-v] [-I] [-raw] [-n N] URL - GET HTTP/HTTPS reel (TLS verifie, alias http-get)\n");
    print_string("  net-status         - Etat reel de la pile reseau bare-metal\n");
    
    print_colored("\nCOMMANDES UTILITAIRES :\n", COLOR_YELLOW);
    print_string("  clear              - Effacer l'écran\n");
    print_string("  echo <text>        - Afficher du texte\n");
    print_string("  write <file> <txt> - Ecrire un fichier overlay (sans >)\n");
    print_string("  append <file> <txt> - Ajouter du texte (SYS_APPEND)\n");
    print_string("  touch <file>       - Creer un fichier overlay vide\n");
    print_string("  fat16-list         - Lister la racine du volume FAT16\n");
    print_string("  fat16-cat <8.3>    - Lire un fichier du volume FAT16\n");
    print_string("  grep <pattern>     - Rechercher dans un texte\n");
    print_string("  wc <file>          - Compter lignes/mots/caractères\n");
    print_string("  sort <file>        - Trier les lignes (sort ok N fichier)\n");
    print_string("  head <file>        - Debut du fichier (head ok N fichier)\n");
    print_string("  tail <file>        - Fin du fichier (tail ok N fichier)\n");
    
    print_colored("\nAFFICHAGE :\n", COLOR_YELLOW);
    print_string("  Page Up / Page Down - Defiler l'historique d'ecran\n");
    print_string("  Haut / Bas         - Rappeler les lignes deja tapees\n");
    print_string("  Tab                - Completer la commande (2 fois: liste)\n");
    print_string("  Gauche Droite Debut Fin Suppr - Editer la ligne\n");
    
    print_colored("\nCONTRÔLE :\n", COLOR_YELLOW);
    print_string("  exit [code]        - Quitter le shell\n");
    print_string("  logout             - Se déconnecter\n");
    print_string("  reboot             - Redémarrer le système\n");
    print_string("  shutdown           - Arrêter le système\n");
    
    print_colored("\nCOMMANDES OS-UI (Ring 3; chat simple = stub_echo, chat ai = GPT-2 local) :\n", COLOR_YELLOW);
    print_string("  /help /browser /shell /admin /support /status /fs /center\n");
    print_string("  gui | graphics | desktop  - Entrer le bureau graphique QEMU (VBE)\n");
    print_string("  gui-status          - Instantane etat + canvas (nographic OK)\n");
    print_string("  console | gui-exit  - Quitter le bureau, retour MOHHDY>\n");
    print_string("  prompt <texte>     - Chat + scene VGA structuree\n");
    print_string("  session-new/list/use/status  grant/revoke  escalate  takeover\n");
    print_string("  origin-check  browser-click  mcp-invoice  mcp-invoke  fs-list/read\n");
    print_string("  stage  stage-prompt  guest-status  os-status\n");
    print_string("  Pas un bash Linux. Bureau QEMU VBE, cerveau C. Pas Chromium. Pas US-031.\n");

    print_colored("\nTIP: ls/cat/mkdir/rm/cp/mv/write/append parlent au noyau (initrd + overlay RAM).\n", COLOR_GREEN);
    print_colored("    Si le mode IA est activé, posez des questions sans 'ai'.\n\n", COLOR_GREEN);
}

void cmd_ls(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t kents[32];
    ramfs_dirent_t rents[RAMFS_MAX_LIST];
    int kn, rn;
    int shown = 0;

    if (arg_count > 0) resolve_arg(ctx, args[0], path);
    else resolve_arg(ctx, ".", path);

    print_colored("\n=== Initrd / VFS ===\n", COLOR_CYAN);
    print_string("chemin: ");
    print_string(path);
    print_string("\n");

    kn = sys_listdir(path, kents, 32);
    if (kn > 0) {
        for (int i = 0; i < kn; i++) {
            if (kents[i].flags == OS_DIRENT_DIR) {
                print_colored("drwxr-xr-x  ", COLOR_BLUE);
                print_colored(kents[i].name, COLOR_BLUE);
                print_string("/\n");
            } else {
                print_string("-rw-r--r--  ");
                print_int((int)kents[i].size);
                print_string("  ");
                print_string(kents[i].name);
                print_string("\n");
            }
            shown++;
        }
    }

    rn = ramfs_list(path, rents, RAMFS_MAX_LIST);
    if (rn > 0) {
        for (int i = 0; i < rn; i++) {
            int dup = 0;
            if (kn > 0) {
                for (int k = 0; k < kn; k++) {
                    if (strcmp(rents[i].name, kents[k].name) == 0) {
                        dup = 1;
                        break;
                    }
                }
            }
            if (dup) continue;
            if (rents[i].is_dir) {
                print_colored("drwxr-xr-x  ", COLOR_BLUE);
                print_colored(rents[i].name, COLOR_BLUE);
                print_string("/\n");
            } else {
                print_string("-rw-r--r--  ");
                print_int(rents[i].size);
                print_string("  ");
                print_string(rents[i].name);
                print_string("\n");
            }
            shown++;
        }
    }

    if (shown == 0 && kn < 0 && rn < 0) {
        print_error("ls: repertoire introuvable");
        return;
    }
    print_string("Total: ");
    print_int(shown);
    print_string(" elements\n\n");
}

static const char* proc_state_str(int st) {
    if (st == OS_TASK_RUNNING) return "R";
    if (st == OS_TASK_READY) return "S";
    if (st == OS_TASK_SUSPENDED) return "P";
    if (st == OS_TASK_TERMINATED) return "Z";
    return "W";
}

void cmd_ps(shell_context_t* ctx, char args[][128], int arg_count) {
    os_proc_t procs[16];
    int n;
    (void)ctx; (void)args; (void)arg_count;
    n = sys_ps(procs, 16);
    print_colored("\n=== Processus (noyau) ===\n", COLOR_CYAN);
    print_colored("  PID  PPID  STAT  TYPE  COMMAND\n", COLOR_YELLOW);
    if (n < 0) n = 0;
    for (int i = 0; i < n; i++) {
        print_string("  ");
        print_int(procs[i].pid);
        print_string("    ");
        print_int(procs[i].parent_pid);
        print_string("    ");
        print_string(proc_state_str(procs[i].state));
        print_string("     ");
        print_string(procs[i].type == OS_TASK_USER ? "user  " : "kern  ");
        print_string(procs[i].name);
        if (procs[i].identity_visible) {
            print_string(" id ");
            print_int((int)procs[i].sequence);
            print_string(" ");
            print_int((int)procs[i].generation);
            print_string(" ");
            print_int((int)procs[i].identity_key);
        }
        print_string("\n");
    }
    print_string("Total: ");
    print_int(n);
    print_string("\n\n");
}

void cmd_task_metrics(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_metrics_t metrics;
    os_meminfo_t mem;
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: task-metrics <pid>");
        return;
    }
    rc = sys_task_metrics(pid, &metrics);
    if (rc != 0) {
        print_error("task-metrics: PID absent ou indisponible");
        return;
    }
    print_colored("\n=== Télémétrie tâche ===\n", COLOR_CYAN);
    print_string("PID : "); print_int(metrics.pid);
    print_string("\nParent : "); print_int(metrics.parent_pid);
    print_string("\nÉtat : "); print_string(proc_state_str(metrics.state));
    print_string("\nType : "); print_string(metrics.type == OS_TASK_USER ? "user" : "kernel");
    print_string("\nPriorité CPU : "); print_int((int)metrics.priority);
    print_string("\nÂge : "); print_int((int)metrics.age_ticks); print_string(" ticks");
    print_string("\nExécution cumulée : "); print_int((int)metrics.run_ticks); print_string(" ticks");
    print_string("\nCommutations : "); print_int((int)metrics.switch_count);
    print_string("\nEnfants directs : "); print_int((int)metrics.direct_children); print_string("\n");
    if (metrics.identity_visible) {
        print_string("task-metrics id ");
        print_int((int)metrics.sequence);
        print_string(" ");
        print_int((int)metrics.generation);
        print_string(" ");
        print_int((int)metrics.identity_key);
        print_string("\n");
    }
    if (sys_meminfo(&mem) == 0) {
        print_string("PMM pages total/utilisées/libres : "); print_int((int)mem.total_pages);
        print_string("/"); print_int((int)mem.used_pages); print_string("/"); print_int((int)mem.free_pages); print_string("\n");
    }
    print_string("task-metrics ok "); print_int(metrics.pid); print_string(" "); print_int((int)metrics.priority); print_string(" "); print_int((int)metrics.run_ticks); print_string(" "); print_int((int)metrics.switch_count); print_string("\n");
}

void cmd_task_priority(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int priority;
    int rc;
    (void)ctx;
    if (arg_count != 2 || (pid = parse_int(args[0])) < 0 ||
        (priority = parse_int(args[1])) < (int)OS_TASK_PRIORITY_LOW ||
        priority > (int)OS_TASK_PRIORITY_HIGH) {
        print_error("Usage: task-priority <pid> <1|2|3>");
        return;
    }
    rc = sys_task_set_priority(pid, (unsigned int)priority);
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("task-priority: PID absent");
        return;
    }
    if (rc == OS_TASK_BAD_PRIORITY) {
        print_error("task-priority: priorité hors plage");
        return;
    }
    if (rc == OS_TASK_CONTROL_DENIED) {
        print_error("task-priority: autorité limitée à soi ou enfant direct");
        return;
    }
    if (rc != 0) {
        print_error("task-priority: syscall indisponible");
        return;
    }
    print_string("task-priority ok "); print_int(pid); print_string(" "); print_int(priority); print_string("\n");
}

void cmd_task_suspend(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: task-suspend <pid>");
        return;
    }
    rc = sys_task_suspend(pid);
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("task-suspend: PID absent");
        return;
    }
    if (rc == OS_TASK_CONTROL_DENIED) {
        print_error("task-suspend: autorité limitée à un enfant direct");
        return;
    }
    if (rc == OS_TASK_BAD_STATE) {
        print_error("task-suspend: enfant non prêt");
        return;
    }
    if (rc != 0) {
        print_error("task-suspend: syscall indisponible");
        return;
    }
    print_string("task-suspend ok "); print_int(pid); print_string("\n");
}

void cmd_task_resume(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: task-resume <pid>");
        return;
    }
    rc = sys_task_resume(pid);
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("task-resume: PID absent");
        return;
    }
    if (rc == OS_TASK_CONTROL_DENIED) {
        print_error("task-resume: autorité limitée à un enfant direct");
        return;
    }
    if (rc == OS_TASK_BAD_STATE) {
        print_error("task-resume: enfant non suspendu");
        return;
    }
    if (rc != 0) {
        print_error("task-resume: syscall indisponible");
        return;
    }
    print_string("task-resume ok "); print_int(pid); print_string("\n");
}

void cmd_kill_children(shell_context_t* ctx, char args[][128], int arg_count) {
    int count;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: kill-children");
        return;
    }
    count = sys_task_kill_children();
    if (count < 0) {
        print_error("kill-children: syscall indisponible");
        return;
    }
    print_string("kill-children ok "); print_int(count); print_string("\n");
}

void cmd_children(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_children_t children;
    int rc;
    uint32_t i;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: children");
        return;
    }
    rc = sys_task_children(&children);
    if (rc != 0) {
        print_error("children: syscall indisponible");
        return;
    }
    for (i = 0U; i < children.count; i++) {
        print_string("child-entry "); print_int(children.entries[i].pid); print_string(" ");
        print_string(proc_state_str(children.entries[i].state)); print_string(" ");
        print_string(children.entries[i].name);
        if (children.entries[i].identity_visible) {
            print_string(" id ");
            print_int((int)children.entries[i].sequence);
            print_string(" ");
            print_int((int)children.entries[i].generation);
            print_string(" ");
            print_int((int)children.entries[i].identity_key);
        }
        print_string("\n");
    }
    print_string("children ok "); print_int((int)children.count); print_string("\n");
}

void cmd_wait_any_result(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_history_t history;
    os_task_exit_result_t result;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: wait-any-result");
        return;
    }
    rc = sys_task_wait_any();
    if (rc == OS_TASK_NO_DIRECT_CHILD) {
        print_error("wait-any-result: aucun enfant direct");
        return;
    }
    if (rc != 0) {
        print_error("wait-any-result: syscall d’attente indisponible");
        return;
    }
    rc = sys_task_child_result_list(&history);
    if (rc != 0 || history.count == 0U) {
        print_error("wait-any-result: résultat enfant indisponible");
        return;
    }
    result = history.entries[history.count - 1U];
    print_string("wait-any-result ok "); print_int(result.child_pid); print_string(" ");
    print_int(result.exit_code); print_string(" "); print_int((int)result.reason); print_string("\n");
}

void cmd_child_exit_count(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_child_exit_count_t snapshot;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: child-exit-count");
        return;
    }
    rc = sys_task_child_exit_count(&snapshot);
    if (rc != 0) {
        print_error("child-exit-count: syscall indisponible");
        return;
    }
    print_string("child-exit-count ok "); print_uint(snapshot.count); print_string("\n");
}

void cmd_task_delegate(shell_context_t* ctx, char args[][128], int arg_count) {
    int child_pid;
    int supervisor_pid;
    int rc;
    (void)ctx;
    if (arg_count != 2 || (child_pid = parse_int(args[0])) < 0 ||
        (supervisor_pid = parse_int(args[1])) < 0) {
        print_error("Usage: task-delegate <pid_enfant> <pid_superviseur>");
        return;
    }
    rc = sys_task_delegate_child(child_pid, supervisor_pid);
    if (rc == OS_TASK_NOT_CHILD) {
        print_error("task-delegate: cible non enfant direct");
        return;
    }
    if (rc == OS_TASK_BAD_DELEGATE) {
        print_error("task-delegate: superviseur invalide ou filiation cyclique");
        return;
    }
    if (rc == OS_TASK_BAD_STATE) {
        print_error("task-delegate: enfant déjà attendu");
        return;
    }
    if (rc == OS_TASK_CHILD_LIMIT) {
        print_error("task-delegate: capacité du superviseur atteinte");
        return;
    }
    if (rc != 0) {
        print_error("task-delegate: syscall indisponible");
        return;
    }
    print_string("task-delegate ok "); print_int(child_pid); print_string(" ");
    print_int(supervisor_pid); print_string("\n");
}

static const char* supervision_action_name(uint32_t action) {
    if (action == OS_TASK_SUPERVISION_EXIT) return "exit";
    if (action == OS_TASK_SUPERVISION_SUSPEND) return "suspend";
    if (action == OS_TASK_SUPERVISION_RESUME) return "resume";
    if (action == OS_TASK_SUPERVISION_DELEGATE_OUT) return "delegate-out";
    if (action == OS_TASK_SUPERVISION_DELEGATE_IN) return "delegate-in";
    return "unknown";
}

static void print_task_event_detail(const os_task_supervision_event_t* event, int with_ok) {
    if (with_ok) print_string("task-event ok ");
    else print_string("task-event ");
    print_uint(event->sequence);
    print_string(" ");
    print_string(supervision_action_name(event->action));
    print_string(" ");
    print_int(event->child_pid);
    print_string(" ");
    print_int(event->related_pid);
    print_string(" ");
    print_uint(event->detail);
    print_string(" ");
    print_uint(event->ticks);
    print_string(" id ");
    print_uint(event->child_sequence);
    print_string(" ");
    print_uint(event->child_generation);
    print_string(" ");
    print_uint(event->identity_key);
    print_string("\n");
}

void cmd_task_events(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_events_t events;
    uint32_t i;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events");
        return;
    }
    rc = sys_task_supervision_events(&events);
    if (rc != 0) {
        print_error("task-events: syscall indisponible");
        return;
    }
    print_string("task-events ok "); print_uint(events.generation); print_string(" ");
    print_uint(events.count); print_string("\n");
    for (i = 0U; i < events.count; i++) {
        print_task_event_detail(&events.entries[i], 0);
    }
}

void cmd_task_events_clear(shell_context_t* ctx, char args[][128], int arg_count) {
    int generation;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-clear");
        return;
    }
    generation = sys_task_supervision_events_ack();
    if (generation < 0) {
        print_error("task-events-clear: syscall indisponible");
        return;
    }
    print_string("task-events-clear ok "); print_uint((uint32_t)generation); print_string("\n");
}

void cmd_task_events_observe(shell_context_t* ctx, char args[][128], int arg_count) {
    int expected;
    int rc;
    uint32_t i;
    os_task_supervision_events_observation_t observation;
    (void)ctx;
    if (arg_count != 1 || (expected = parse_int(args[0])) < 0) {
        print_error("Usage: task-events-observe <generation>");
        return;
    }
    rc = sys_task_supervision_events_observe((uint32_t)expected, &observation);
    if (rc == OS_TASK_HISTORY_STALE) {
        print_string("task-events-observe stale "); print_uint(observation.generation);
        print_string("\n");
        return;
    }
    if (rc != 0) {
        print_error("task-events-observe: syscall indisponible");
        return;
    }
    print_string("task-events-observe ok "); print_uint(observation.generation);
    print_string(" "); print_uint(observation.events.count); print_string("\n");
    for (i = 0U; i < observation.events.count; i++) {
        print_task_event_detail(&observation.events.entries[i], 0);
    }
}

void cmd_task_event(shell_context_t* ctx, char args[][128], int arg_count) {
    int sequence;
    int rc;
    os_task_supervision_event_t event;
    (void)ctx;
    if (arg_count != 1 || (sequence = parse_int(args[0])) <= 0) {
        print_error("Usage: task-event <sequence>");
        return;
    }
    rc = sys_task_supervision_event_find((uint32_t)sequence, &event);
    if (rc == OS_TASK_NO_SUPERVISION_EVENT) {
        print_error("task-event: transition absente");
        return;
    }
    if (rc != 0) {
        print_error("task-event: syscall indisponible");
        return;
    }
    print_task_event_detail(&event, 1);
}

void cmd_task_events_forget(shell_context_t* ctx, char args[][128], int arg_count) {
    int sequence;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (sequence = parse_int(args[0])) <= 0) {
        print_error("Usage: task-events-forget <sequence>");
        return;
    }
    rc = sys_task_supervision_event_forget((uint32_t)sequence);
    if (rc == OS_TASK_NO_SUPERVISION_EVENT) {
        print_error("task-events-forget: transition absente");
        return;
    }
    if (rc < 0) {
        print_error("task-events-forget: syscall indisponible");
        return;
    }
    print_string("task-events-forget ok "); print_uint((uint32_t)sequence);
    print_string(" "); print_uint((uint32_t)rc); print_string("\n");
}

void cmd_task_events_notify(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t enabled;
    int rc;
    (void)ctx;
    if (arg_count != 1 ||
        (strcmp(args[0], "on") != 0 && strcmp(args[0], "off") != 0)) {
        print_error("Usage: task-events-notify <on|off>");
        return;
    }
    enabled = strcmp(args[0], "on") == 0 ? 1U : 0U;
    rc = sys_task_supervision_notify(enabled);
    if (rc == OS_TASK_BAD_NOTIFY) {
        print_error("task-events-notify: valeur invalide");
        return;
    }
    if (rc < 0) {
        print_error("task-events-notify: syscall indisponible");
        return;
    }
    print_string("task-events-notify ok ");
    print_string(rc == 0 ? "off" : "on");
    print_string("\n");
}

void cmd_task_events_filter(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t mask;
    int rc;
    (void)ctx;
    if (arg_count != 1) {
        print_error("Usage: task-events-filter <all|exit|suspend|resume|delegate-out|delegate-in|none>");
        return;
    }
    if (strcmp(args[0], "all") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_ALL;
    else if (strcmp(args[0], "exit") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_EXIT;
    else if (strcmp(args[0], "suspend") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_SUSPEND;
    else if (strcmp(args[0], "resume") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_RESUME;
    else if (strcmp(args[0], "delegate-out") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_DELEGATE_OUT;
    else if (strcmp(args[0], "delegate-in") == 0) mask = OS_TASK_SUPERVISION_NOTIFY_DELEGATE_IN;
    else if (strcmp(args[0], "none") == 0) mask = 0U;
    else {
        print_error("task-events-filter: filtre invalide");
        return;
    }
    rc = sys_task_supervision_notify_filter(mask);
    if (rc == OS_TASK_BAD_NOTIFY_FILTER) {
        print_error("task-events-filter: masque invalide");
        return;
    }
    if (rc != 0) {
        print_error("task-events-filter: syscall indisponible");
        return;
    }
    print_string("task-events-filter ok "); print_string(args[0]); print_string(" ");
    print_uint(mask); print_string("\n");
}

void cmd_task_events_notify_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_notify_status_t status;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-notify-status");
        return;
    }
    rc = sys_task_supervision_notify_status(&status);
    if (rc != 0) {
        print_error("task-events-notify-status: syscall indisponible");
        return;
    }
    print_string("task-events-notify-status ok "); print_uint(status.enabled); print_string(" ");
    print_uint(status.mask); print_string("\n");
}

void cmd_task_events_watch_update(shell_context_t* ctx, char args[][128], int arg_count,
                                  uint32_t enabled) {
    int child_pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (child_pid = parse_int(args[0])) <= 0) {
        print_error(enabled != 0U ? "Usage: task-events-watch <pid>" :
                                  "Usage: task-events-unwatch <pid>");
        return;
    }
    rc = sys_task_supervision_watch(child_pid, enabled);
    if (rc == OS_TASK_NOT_CHILD) {
        print_error("task-events-watch: enfant direct requis");
        return;
    }
    if (rc == OS_TASK_WATCH_FULL) {
        print_error("task-events-watch: capacite atteinte");
        return;
    }
    if (rc == OS_TASK_NO_SUPERVISION_WATCH) {
        print_error("task-events-unwatch: enfant absent");
        return;
    }
    if (rc < 0) {
        print_error("task-events-watch: syscall indisponible");
        return;
    }
    print_string(enabled != 0U ? "task-events-watch ok " : "task-events-unwatch ok ");
    print_uint((uint32_t)child_pid); print_string(" "); print_uint((uint32_t)rc); print_string("\n");
}

void cmd_task_events_watch_clear(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-watch-clear");
        return;
    }
    rc = sys_task_supervision_watch(0, 0U);
    if (rc != 0) {
        print_error("task-events-watch-clear: syscall indisponible");
        return;
    }
    print_string("task-events-watch-clear ok\n");
}

void cmd_task_events_watch_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_watch_status_t status;
    uint32_t i;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-watch-status");
        return;
    }
    rc = sys_task_supervision_watch_status(&status);
    if (rc != 0) {
        print_error("task-events-watch-status: syscall indisponible");
        return;
    }
    print_string("task-events-watch-status ok "); print_uint(status.enabled); print_string(" ");
    print_uint(status.count);
    for (i = 0U; i < status.count; i++) {
        print_string(" "); print_uint((uint32_t)status.pids[i]);
    }
    print_string("\n");
}

void cmd_task_events_notify_stats(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_delivery_stats_t stats;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-notify-stats");
        return;
    }
    rc = sys_task_supervision_delivery_stats(&stats);
    if (rc != 0) {
        print_error("task-events-notify-stats: syscall indisponible");
        return;
    }
    print_string("task-events-notify-stats ok "); print_uint(stats.attempted); print_string(" ");
    print_uint(stats.delivered); print_string(" "); print_uint(stats.dropped); print_string("\n");
}

void cmd_task_events_notify_stats_clear(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-events-notify-stats-clear");
        return;
    }
    rc = sys_task_supervision_delivery_stats_ack();
    if (rc != 0) {
        print_error("task-events-notify-stats-clear: syscall indisponible");
        return;
    }
    print_string("task-events-notify-stats-clear ok\n");
}

void cmd_task_event_replay(shell_context_t* ctx, char args[][128], int arg_count) {
    int sequence;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (sequence = parse_int(args[0])) <= 0) {
        print_error("Usage: task-event-replay <sequence>");
        return;
    }
    rc = sys_task_supervision_event_replay((uint32_t)sequence);
    if (rc == OS_TASK_NO_SUPERVISION_EVENT) {
        print_error("task-event-replay: transition absente");
        return;
    }
    if (rc == OS_IPC_FULL) {
        print_error("task-event-replay: boite IPC pleine");
        return;
    }
    if (rc < 0) {
        print_error("task-event-replay: syscall indisponible");
        return;
    }
    print_string("task-event-replay ok "); print_uint((uint32_t)sequence); print_string("\n");
}

void cmd_task_priority_child(shell_context_t* ctx, char args[][128], int arg_count) {
    int child_pid;
    int rc;
    (void)ctx;
    if (arg_count != 1) {
        print_error("Usage: task-priority-child <pid|off>");
        return;
    }
    child_pid = strcmp(args[0], "off") == 0 ? 0 : parse_int(args[0]);
    if (child_pid < 0) {
        print_error("task-priority-child: PID invalide");
        return;
    }
    rc = sys_task_supervision_priority(child_pid);
    if (rc == OS_TASK_NOT_CHILD) {
        print_error("task-priority-child: enfant direct requis");
        return;
    }
    if (rc < 0) {
        print_error("task-priority-child: syscall indisponible");
        return;
    }
    print_string("task-priority-child ok ");
    print_string(child_pid == 0 ? "off" : args[0]); print_string("\n");
}

void cmd_task_priority_child_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_priority_status_t status;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-priority-child-status");
        return;
    }
    rc = sys_task_supervision_priority_status(&status);
    if (rc != 0) {
        print_error("task-priority-child-status: syscall indisponible");
        return;
    }
    print_string("task-priority-child-status ok ");
    if (status.child_pid < 0) print_string("off");
    else print_uint((uint32_t)status.child_pid);
    print_string("\n");
}

void cmd_task_events_budget(shell_context_t* ctx, char args[][128], int arg_count) {
    int value;
    int rc;
    (void)ctx;
    if (arg_count != 1) { print_error("Usage: task-events-budget <n|off>"); return; }
    value = strcmp(args[0], "off") == 0 ? 0 : parse_int(args[0]);
    if (value < 0) { print_error("task-events-budget: valeur invalide"); return; }
    rc = sys_task_supervision_notify_budget((uint32_t)value);
    if (rc != 0) { print_error("task-events-budget: syscall indisponible"); return; }
    print_string("task-events-budget ok ");
    if (value == 0) print_string("off"); else print_uint((uint32_t)value);
    print_string("\n");
}

/* Les commandes FAT héritées passent par vfs : les syscalls FAT bruts sont
 * désormais backend-protégés et ne doivent pas devenir une voie de contournement. */
static void cmd_vfs_read(shell_context_t* ctx, char args[][128], int arg_count);
static void cmd_vfs_list(shell_context_t* ctx, char args[][128], int arg_count);

/* Les commandes FAT restent utilisables dans une image qui lance seulement le
 * shell. Elles démarrent un couple VFS uniquement pour la requête de lecture,
 * attendent une publication bornée, puis libèrent leurs enfants transitoires. */
static int start_transient_vfs(int* worker_out, int* server_out) {
    int worker_pid;
    int server_pid;
    uint32_t turns;
    if (sys_service_lookup("vfs") > 0) return 0;
    worker_pid = spawn("vfsvirtual", 0);
    if (worker_pid < 0) return -1;
    server_pid = spawn("vfsserver", 0);
    if (server_pid < 0) { (void)sys_kill_pid(worker_pid); return -2; }
    for (turns = 0U; turns < 24U; turns++) {
        if (sys_service_lookup("vfs") > 0) {
            if (worker_out) *worker_out = worker_pid;
            if (server_out) *server_out = server_pid;
            return 1;
        }
        yield();
    }
    (void)sys_kill_pid(server_pid);
    (void)sys_kill_pid(worker_pid);
    return -3;
}

static void stop_transient_vfs(int started, int worker_pid, int server_pid) {
    if (!started) return;
    (void)sys_kill_pid(server_pid);
    (void)sys_kill_pid(worker_pid);
    yield();
    yield();
}

static void cmd_fat16_list(shell_context_t* ctx, char args[][128], int arg_count) {
    char vfs_args[1][128] = { "fat16/" };
    int worker_pid = 0;
    int server_pid = 0;
    int started;
    if (arg_count != 0) { print_error("Usage: fat16-list"); return; }
    started = start_transient_vfs(&worker_pid, &server_pid);
    if (started < 0) { print_error("fat16-list: mediatrice VFS indisponible"); return; }
    cmd_vfs_list(ctx, vfs_args, 1);
    stop_transient_vfs(started, worker_pid, server_pid);
}

static void cmd_fat16_cat(shell_context_t* ctx, char args[][128], int arg_count) {
    char vfs_args[1][128];
    int worker_pid = 0;
    int server_pid = 0;
    int started;
    uint32_t i = 0U;
    if (arg_count != 1) { print_error("Usage: fat16-cat <8.3>"); return; }
    vfs_args[0][i++] = 'f'; vfs_args[0][i++] = 'a'; vfs_args[0][i++] = 't';
    vfs_args[0][i++] = '1'; vfs_args[0][i++] = '6'; vfs_args[0][i++] = '/';
    while (args[0][i - 6U] != '\0' && i + 1U < OS_VFS_PATH_MAX) {
        vfs_args[0][i] = args[0][i - 6U];
        i++;
    }
    if (args[0][i - 6U] != '\0') { print_error("fat16-cat: chemin trop long"); return; }
    vfs_args[0][i] = '\0';
    started = start_transient_vfs(&worker_pid, &server_pid);
    if (started < 0) { print_error("fat16-cat: mediatrice VFS indisponible"); return; }
    cmd_vfs_read(ctx, vfs_args, 1);
    stop_transient_vfs(started, worker_pid, server_pid);
}

void cmd_task_events_budget_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_supervision_notify_budget_status_t status;
    int rc;
    (void)ctx;
    if (arg_count != 0) { print_error("Usage: task-events-budget-status"); return; }
    rc = sys_task_supervision_notify_budget_status(&status);
    if (rc != 0) { print_error("task-events-budget-status: syscall indisponible"); return; }
    print_string("task-events-budget-status ok "); print_uint(status.limit);
    print_string(" "); print_uint(status.used); print_string("\n");
}

void cmd_task_summary(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    os_task_supervision_summary_t summary;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-summary");
        return;
    }
    rc = sys_task_supervision_summary(&summary);
    if (rc != 0) {
        print_error("task-summary: syscall indisponible");
        return;
    }
    print_string("task-summary ok "); print_uint(summary.generation); print_string(" ");
    print_uint(summary.active_children); print_string(" ");
    print_uint(summary.suspended_children); print_string(" ");
    print_uint(summary.child_exit_count); print_string(" ");
    print_uint(summary.retained_events); print_string("\n");
}

void cmd_task_wait(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: wait <pid>");
        return;
    }
    rc = sys_task_wait(pid);
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("wait: PID absent");
        return;
    }
    if (rc == OS_TASK_NOT_CHILD) {
        print_error("wait: cible non enfant direct");
        return;
    }
    if (rc != 0) {
        print_error("wait: syscall indisponible");
        return;
    }
    print_string("wait ok "); print_int(pid); print_string("\n");
}

void cmd_wait_result(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_result_t result;
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: wait-result <pid>");
        return;
    }
    rc = sys_task_wait(pid);
    if (rc == OS_TASK_NOT_FOUND) {
        rc = sys_task_child_result_find(pid, &result);
        if (rc == 0) {
            print_string("wait-result ok "); print_int(result.child_pid); print_string(" ");
            print_int(result.exit_code); print_string(" "); print_int((int)result.reason); print_string("\n");
            return;
        }
        print_error("wait-result: ni enfant actif ni résultat retenu");
        return;
    }
    if (rc == OS_TASK_NOT_CHILD) {
        print_error("wait-result: cible non enfant direct");
        return;
    }
    if (rc != 0) {
        print_error("wait-result: syscall d’attente indisponible");
        return;
    }
    rc = sys_task_child_result(pid, &result);
    if (rc != 0) {
        print_error("wait-result: résultat enfant indisponible");
        return;
    }
    print_string("wait-result ok "); print_int(result.child_pid); print_string(" ");
    print_int(result.exit_code); print_string(" "); print_int((int)result.reason); print_string("\n");
}

void cmd_task_name(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 2 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: task-name <pid> <nom>");
        return;
    }
    rc = sys_task_set_name(pid, args[1]);
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("task-name: PID absent");
        return;
    }
    if (rc == OS_TASK_BAD_NAME) {
        print_error("task-name: nom invalide");
        return;
    }
    if (rc == OS_TASK_CONTROL_DENIED) {
        print_error("task-name: autorité limitée à soi ou enfant direct");
        return;
    }
    if (rc != 0) {
        print_error("task-name: syscall indisponible");
        return;
    }
    print_string("task-name ok "); print_int(pid); print_string(" "); print_string(args[1]); print_string("\n");
}

void cmd_task_capacity(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_capacity_t capacity;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: task-capacity");
        return;
    }
    rc = sys_task_capacity(&capacity);
    if (rc != 0) {
        print_error("task-capacity: syscall indisponible");
        return;
    }
    print_string("Tâches actives/capacité/disponibles : ");
    print_int((int)capacity.active); print_string("/");
    print_int((int)capacity.capacity); print_string("/");
    print_int((int)capacity.available); print_string("\n");
    print_string("task-capacity ok "); print_int((int)capacity.active); print_string(" ");
    print_int((int)capacity.capacity); print_string(" "); print_int((int)capacity.available); print_string("\n");
}

void cmd_child_result(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_result_t result;
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: child-result <pid>");
        return;
    }
    rc = sys_task_child_result(pid, &result);
    if (rc == OS_TASK_NO_CHILD_RESULT) {
        print_error("child-result: aucun résultat local pour cet enfant");
        return;
    }
    if (rc == OS_TASK_NOT_FOUND) {
        print_error("child-result: parent indisponible");
        return;
    }
    if (rc != 0) {
        print_error("child-result: syscall indisponible");
        return;
    }
    print_string("Résultat enfant : PID "); print_int(result.child_pid);
    print_string(" code "); print_int(result.exit_code);
    print_string(" raison "); print_string(result.reason == OS_TASK_EVENT_EXITED ? "exited" : "killed");
    print_string(" tick "); print_int((int)result.finished_ticks); print_string("\n");
    print_string("child-result ok "); print_int(result.child_pid); print_string(" ");
    print_int(result.exit_code); print_string(" "); print_int((int)result.reason); print_string("\n");
}

void cmd_child_result_any(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_result_t result;
    int pid;
    int rc;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: child-result-any <pid>");
        return;
    }
    rc = sys_task_child_result_find(pid, &result);
    if (rc == OS_TASK_NO_CHILD_RESULT) {
        print_error("child-result-any: aucun résultat retenu pour cet enfant");
        return;
    }
    if (rc != 0) {
        print_error("child-result-any: syscall indisponible");
        return;
    }
    print_string("child-result-any ok "); print_int(result.child_pid); print_string(" ");
    print_int(result.exit_code); print_string(" "); print_int((int)result.reason); print_string("\n");
}

void cmd_child_results_forget(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int generation;
    (void)ctx;
    if (arg_count != 1 || (pid = parse_int(args[0])) < 0) {
        print_error("Usage: child-results-forget <pid>");
        return;
    }
    generation = sys_task_child_result_forget(pid);
    if (generation == OS_TASK_NO_CHILD_RESULT) {
        print_error("child-results-forget: aucun résultat retenu pour cet enfant");
        return;
    }
    if (generation < 0) {
        print_error("child-results-forget: syscall indisponible");
        return;
    }
    print_string("child-results-forget ok "); print_int(pid); print_string(" ");
    print_int(generation); print_string("\n");
}

void cmd_child_results(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_history_t history;
    uint32_t i;
    int rc;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: child-results");
        return;
    }
    rc = sys_task_child_result_list(&history);
    if (rc != 0) {
        print_error("child-results: syscall indisponible");
        return;
    }
    print_string("Historique résultats enfants : "); print_int((int)history.count); print_string("\n");
    for (i = 0U; i < history.count; i++) {
        print_string("  PID "); print_int(history.entries[i].child_pid);
        print_string(" code "); print_int(history.entries[i].exit_code);
        print_string(" raison "); print_string(history.entries[i].reason == OS_TASK_EVENT_EXITED ? "exited" : "killed");
        print_string(" tick "); print_int((int)history.entries[i].finished_ticks); print_string("\n");
        print_string("child-result-entry "); print_int(history.entries[i].child_pid); print_string(" ");
        print_int(history.entries[i].exit_code); print_string(" "); print_int((int)history.entries[i].reason); print_string("\n");
    }
    print_string("child-results ok "); print_int((int)history.count); print_string("\n");
}

void cmd_child_results_clear(shell_context_t* ctx, char args[][128], int arg_count) {
    int generation;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: child-results-clear");
        return;
    }
    generation = sys_task_child_result_ack();
    if (generation < 0) {
        print_error("child-results-clear: syscall indisponible");
        return;
    }
    print_string("child-results-clear ok "); print_int(generation); print_string("\n");
}

void cmd_child_results_observe(shell_context_t* ctx, char args[][128], int arg_count) {
    os_task_exit_history_observation_t observation;
    int expected;
    int rc;
    uint32_t i;
    (void)ctx;
    if (arg_count != 1 || (expected = parse_int(args[0])) < 0) {
        print_error("Usage: child-results-observe <generation>");
        return;
    }
    rc = sys_task_child_result_observe((uint32_t)expected, &observation);
    if (rc == OS_TASK_HISTORY_STALE) {
        print_string("child-results-observe stale "); print_int((int)observation.generation); print_string("\n");
        return;
    }
    if (rc != 0) {
        print_error("child-results-observe: syscall indisponible");
        return;
    }
    for (i = 0U; i < observation.history.count; i++) {
        print_string("child-result-entry "); print_int(observation.history.entries[i].child_pid); print_string(" ");
        print_int(observation.history.entries[i].exit_code); print_string(" "); print_int((int)observation.history.entries[i].reason); print_string("\n");
    }
    print_string("child-results-observe ok "); print_int((int)observation.generation); print_string(" ");
    print_int((int)observation.history.count); print_string("\n");
}

void cmd_sysinfo(shell_context_t* ctx, char args[][128], int arg_count) {
    print_colored("\n=== Informations Système MOHHDY ===\n", COLOR_CYAN);
    
    print_colored("Système d'exploitation : ", COLOR_YELLOW);
    print_string("MOHHDY v6.0\n");
    
    print_colored("Architecture : ", COLOR_YELLOW);
    print_string("i386 (32-bit)\n");
    
    print_colored("Processeur : ", COLOR_YELLOW);
    print_string("Intel compatible x86\n");
    
    print_colored("Mémoire totale : ", COLOR_YELLOW);
    {
        os_meminfo_t mi;
        if (sys_meminfo(&mi) == 0) {
            print_int((int)((mi.total_pages * 4) / 1024));
            print_string(" MB (PMM)\n");
        } else {
            print_string("inconnue\n");
        }
    }

    print_colored("Mémoire utilisée : ", COLOR_YELLOW);
    {
        os_meminfo_t mi;
        if (sys_meminfo(&mi) == 0) {
            print_int((int)((mi.used_pages * 4) / 1024));
            print_string(" MB\n");
        } else {
            print_string("inconnue\n");
        }
    }
    
    print_colored("Noyau : ", COLOR_YELLOW);
    print_string("MOHHDY Kernel v6.0 (Multitâche préemptif)\n");
    
    print_colored("Shell : ", COLOR_YELLOW);
    print_string("AI-Shell v6.0 (IA intégrée)\n");
    
    print_colored("Système de fichiers : ", COLOR_YELLOW);
    print_string("Initrd TAR + overlay RAM\n");
    
    print_colored("Fonctionnalités : ", COLOR_YELLOW);
    print_string("PMM, VMM, Multitâche, IA, Ring 0/3\n");
    
    print_colored("Uptime : ", COLOR_YELLOW);
    {
        unsigned int ticks = sys_ticks();
        print_int((int)(ticks / 100));
        print_string(" s (PIT)\n\n");
    }
}

void cmd_mem(shell_context_t* ctx, char args[][128], int arg_count) {
    os_meminfo_t mi;
    (void)ctx; (void)args; (void)arg_count;
    print_colored("\n=== Utilisation Mémoire (PMM) ===\n", COLOR_CYAN);
    if (sys_meminfo(&mi) != 0) {
        print_error("mem: syscall indisponible");
        return;
    }
    print_colored("Pages physiques :\n", COLOR_YELLOW);
    print_string("  Total : ");
    print_int((int)mi.total_pages);
    print_string("\n  Utilisees : ");
    print_int((int)mi.used_pages);
    print_string("\n  Libres : ");
    print_int((int)mi.free_pages);
    print_string("\n  Taille page : 4 KB\n");
    print_string("mem ok ");
    print_int((int)mi.total_pages);
    print_string(" ");
    print_int((int)mi.used_pages);
    print_string(" ");
    print_int((int)mi.free_pages);
    print_string("\n");
}

void cmd_history(shell_context_t* ctx, char args[][128], int arg_count) {
    print_colored("\n=== Historique des Commandes ===\n", COLOR_CYAN);
    
    if (ctx->history.count == 0) {
        print_string("Aucune commande dans l'historique.\n");
        print_string("history ok 0\n");
        return;
    }
    
    int start = (ctx->history.count > MAX_HISTORY) ? 
        ctx->history.count - MAX_HISTORY : 0;
    
    for (int i = 0; i < ctx->history.count && i < MAX_HISTORY; i++) {
        print_colored("  ", COLOR_YELLOW);
        
        // Afficher le numéro
        char num_str[16];
        int num = start + i + 1;
        int pos = 0;
        if (num == 0) {
            num_str[pos++] = '0';
        } else {
            while (num > 0) {
                num_str[pos++] = '0' + (num % 10);
                num /= 10;
            }
        }
        
        // Inverser la chaîne
        for (int j = 0; j < pos / 2; j++) {
            char tmp = num_str[j];
            num_str[j] = num_str[pos - 1 - j];
            num_str[pos - 1 - j] = tmp;
        }
        num_str[pos] = '\0';
        
        print_string(num_str);
        print_string("  ");
        print_string(ctx->history.commands[i]);
        print_string("\n");
    }
    print_string("history ok ");
    print_int(ctx->history.count);
    print_string("\n");
}

void cmd_env(shell_context_t* ctx, char args[][128], int arg_count) {
    print_colored("\n=== Variables d'Environnement ===\n", COLOR_CYAN);
    
    for (int i = 0; i < ctx->env_count; i++) {
        print_colored(ctx->env_vars[i].name, COLOR_YELLOW);
        print_string("=");
        print_string(ctx->env_vars[i].value);
        print_string("\n");
    }
    print_string("env ok ");
    print_int(ctx->env_count);
    print_string("\n");
}

void cmd_echo(shell_context_t* ctx, char args[][128], int arg_count) {
    int redir = -1;
    for (int i = 0; i < arg_count; i++) {
        if (strcmp(args[i], ">") == 0) {
            redir = i;
            break;
        }
    }
    if (redir >= 0) {
        char path[RAMFS_PATH_MAX];
        char buf[RAMFS_CONTENT_MAX];
        int pos = 0;
        int rc;
        if (redir + 1 >= arg_count) {
            print_error("echo: fichier manquant apres >");
            return;
        }
        for (int i = 0; i < redir; i++) {
            int j = 0;
            if (i > 0 && pos < RAMFS_CONTENT_MAX - 2) buf[pos++] = ' ';
            while (args[i][j] && pos < RAMFS_CONTENT_MAX - 2) buf[pos++] = args[i][j++];
        }
        buf[pos++] = '\n';
        buf[pos] = '\0';
        resolve_arg(ctx, args[redir + 1], path);
        rc = sys_writefile(path, buf, pos);
        if (rc < 0) print_fs_err("echo", rc);
        return;
    }
    for (int i = 0; i < arg_count; i++) {
        if (strcmp(args[i], "$?") == 0) print_int(ctx->last_rc);
        else print_string(args[i]);
        if (i < arg_count - 1) print_string(" ");
    }
    print_string("\n");
    print_string("echo ok\n");
}

void cmd_write(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    char buf[256];
    int pos = 0;
    int rc;
    if (arg_count == 0) {
        print_error("write: fichier manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    for (int i = 1; i < arg_count; i++) {
        int j = 0;
        if (i > 1 && pos < 254) buf[pos++] = ' ';
        while (args[i][j] && pos < 254) buf[pos++] = args[i][j++];
    }
    buf[pos++] = '\n';
    buf[pos] = '\0';
    rc = sys_writefile(path, buf, pos);
    if (rc < 0) {
        print_fs_err("write", rc);
        return;
    }
    print_string("write ok ");
    print_string(args[0]);
    print_string("\n");
}

static void cmd_append(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    char buf[256];
    int pos = 0;
    int rc;
    if (arg_count < 2) {
        print_error("append: fichier ou texte manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    for (int i = 1; i < arg_count; i++) {
        int j = 0;
        if (i > 1 && pos < 254) buf[pos++] = ' ';
        while (args[i][j] && pos < 254) buf[pos++] = args[i][j++];
    }
    buf[pos++] = '\n';
    buf[pos] = '\0';
    rc = sys_append(path, buf, pos);
    if (rc < 0) {
        print_fs_err("append", rc);
        return;
    }
    print_string("append ok ");
    print_string(args[0]);
    print_string("\n");
}

static void cmd_touch(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    int rc;
    if (arg_count == 0) {
        print_error("touch: fichier manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    rc = fsops_touch(&shell_fs_io, path);
    if (rc == FSOPS_ERR_ISDIR) {
        print_error("touch: est un repertoire");
        return;
    }
    if (rc < 0) {
        print_fs_err("touch", rc);
        return;
    }
    print_fs_ok("touch", args[0]);
}

static void cmd_stat(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t st;
    int size = 0;
    int is_dir = 0;
    if (arg_count == 0) {
        print_error("stat: chemin manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    if (sys_stat(path, &st) == 0) {
        is_dir = (st.flags == OS_DIRENT_DIR);
        size = (int)st.size;
    } else if (ramfs_is_dir(path)) {
        is_dir = 1;
        size = 0;
    } else if (ramfs_is_file(path)) {
        if (!ramfs_read(path, &size)) size = 0;
        is_dir = 0;
    } else {
        print_error("stat: introuvable");
        return;
    }
    print_string(is_dir ? "stat dir " : "stat file ");
    print_string(args[0]);
    print_string(" ");
    print_int(size);
    print_string("\n");
}

static int lookup_path_kind(shell_context_t* ctx, const char* arg, int* is_dir) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t st;
    resolve_arg(ctx, arg, path);
    if (sys_stat(path, &st) == 0) {
        *is_dir = (st.flags == OS_DIRENT_DIR);
        return 1;
    }
    if (ramfs_is_dir(path)) {
        *is_dir = 1;
        return 1;
    }
    if (ramfs_is_file(path)) {
        *is_dir = 0;
        return 1;
    }
    return 0;
}

static void cmd_test(shell_context_t* ctx, char args[][128], int arg_count) {
    int is_dir = 0;
    int found;
    int ok = 0;
    const char* flag;
    const char* name;
    if (arg_count < 2) {
        print_error("test: usage test f|d|e <chemin>");
        ctx->last_rc = 1;
        return;
    }
    flag = args[0];
    name = args[1];
    found = lookup_path_kind(ctx, name, &is_dir);
    if (strcmp(flag, "-f") == 0 || strcmp(flag, "f") == 0) ok = found && !is_dir;
    else if (strcmp(flag, "-d") == 0 || strcmp(flag, "d") == 0) ok = found && is_dir;
    else if (strcmp(flag, "-e") == 0 || strcmp(flag, "e") == 0) ok = found;
    else {
        print_error("test: flag inconnu");
        ctx->last_rc = 1;
        return;
    }
    if (ok) {
        if (strcmp(flag, "-f") == 0 || strcmp(flag, "f") == 0) print_string("test ok file ");
        else if (strcmp(flag, "-d") == 0 || strcmp(flag, "d") == 0) print_string("test ok dir ");
        else print_string("test ok ");
        print_string(name);
        print_string("\n");
        ctx->last_rc = 0;
    } else {
        print_string("test no ");
        print_string(name);
        print_string("\n");
        ctx->last_rc = 1;
    }
}

void cmd_clear(shell_context_t* ctx, char args[][128], int arg_count) {
    // Séquence ANSI pour effacer l'écran
    print_string("\x1b[2J\x1b[H");
    
    // Banner de bienvenue moderne
    print_colored("===========================================================\n", COLOR_CYAN);
    print_colored("    [MOHHDY] v6.0 - Intelligence artificielle intégrée    \n", COLOR_BRIGHT);
    print_colored("===========================================================\n", COLOR_CYAN);
    print_colored("[shell] Shell avancé", COLOR_GREEN);
    print_string(" | ");
    print_colored("[IA] IA intégrée", COLOR_MAGENTA);
    print_string(" | ");
    print_colored("[perf] Haute performance\n", COLOR_YELLOW);
    print_string("\n");
    print_info("Tapez 'help' pour voir toutes les commandes disponibles");
    print_info("Mode IA activé - Posez vos questions directement !");
    print_string("\n");
}

// === Builtins de navigation et de lecture de fichiers ===
static void cmd_pwd(shell_context_t* ctx) {
    print_string(ctx->current_dir);
    print_string("\n");
}

static void cmd_cd(shell_context_t* ctx, char args[][128], int arg_count) {
    char newdir[RAMFS_PATH_MAX];
    if (arg_count == 0) {
        const char* home = get_env_var(ctx, "HOME");
        if (!home) home = "/";
        ramfs_resolve("/", home, newdir, RAMFS_PATH_MAX);
    } else {
        ramfs_resolve(ctx->current_dir, args[0], newdir, RAMFS_PATH_MAX);
    }
    if (!ramfs_is_dir(newdir)) {
        os_dirent_t st;
        if (sys_stat(newdir, &st) != 0 || st.flags != OS_DIRENT_DIR) {
            print_error("cd: repertoire introuvable");
            return;
        }
    }
    strcpy(ctx->current_dir, newdir);
    print_string("cd ok ");
    if (arg_count == 0) print_string(ctx->current_dir);
    else print_string(args[0]);
    print_string("\n");
}

static void cmd_cat(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    char kbuf[1024];
    const char* data;
    int size = 0;
    int kn;
    if (arg_count == 0) {
        if (g_pipe_in_len > 0) {
            for (int i = 0; i < g_pipe_in_len; i++) putc(g_pipe_in[i]);
            return;
        }
        print_error("cat: fichier manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    kn = sys_readfile(path, kbuf, sizeof(kbuf));
    if (kn >= 0) {
        for (int i = 0; i < kn; i++) putc(kbuf[i]);
        if (kn == 0 || kbuf[kn - 1] != '\n') print_string("\n");
        return;
    }
    if (ramfs_is_dir(path)) {
        print_error("cat: est un repertoire");
        return;
    }
    data = ramfs_read(path, &size);
    if (!data) {
        print_error("cat: fichier introuvable");
        return;
    }
    for (int i = 0; i < size; i++) putc(data[i]);
    if (size == 0 || data[size - 1] != '\n') print_string("\n");
}

// ==============================================================================
// PHASE 4 - PromptMessage (userspace/promptmessage.c) dans le shell guest
// ==============================================================================
static shell_context_t* g_pm_ctx;
static pm_program_t g_pm_prog;      /* last program loaded by pm-run / pm-exec */
static int g_pm_loaded;
static pm_program_t g_pm_tmp;
static pm_vm_t g_pm_vm;
static char g_pm_src[PM_SRC_MAX];
static unsigned char g_pm_img[PM_IMAGE_MAX];
static char g_pm_text[2048];

static int pm_host_read(void* c, const char* p, char* buf, int cap) {
    char path[RAMFS_PATH_MAX];
    const char* data;
    int n, size = 0;
    (void)c;
    resolve_arg(g_pm_ctx, p, path);
    n = sys_readfile(path, buf, cap);
    if (n >= 0) return n;
    if (ramfs_is_dir(path)) return -1;
    data = ramfs_read(path, &size);
    if (!data) return -1;
    if (size > cap) size = cap;
    for (n = 0; n < size; n++) buf[n] = data[n];
    return size;
}
static int pm_host_write(void* c, const char* p, const char* d, int len, int append) {
    char path[RAMFS_PATH_MAX];
    (void)c;
    resolve_arg(g_pm_ctx, p, path);
    return append ? sys_append(path, d, len) : sys_writefile(path, d, len);
}
static int pm_host_mem(void* c) {
    os_meminfo_t mi;
    (void)c;
    if (sys_meminfo(&mi) != 0 || mi.total_pages == 0) return 0;
    return (int)((mi.used_pages * 100U) / mi.total_pages);
}
static void pm_host_out(void* c, const char* s) { (void)c; print_string(s); print_string("\n"); }
static const pm_host_t g_pm_host = {0, pm_host_read, pm_host_write, pm_host_mem, pm_host_out};
/* US-050: pm-ide run sends the program output to the editor output pane
 * (and to the console, so the serial log keeps it). */
static void pm_ide_host_out(void* c, const char* s) { pm_host_out(c, s); osui_gui_ide_output(s); }
static const pm_host_t g_pm_ide_host = {0, pm_host_read, pm_host_write, pm_host_mem, pm_ide_host_out};

static void pm_print_hex(unsigned int v) {
    const char* h = "0123456789abcdef";
    char b[9]; int i;
    for (i = 7; i >= 0; i--) { b[i] = h[v & 15U]; v >>= 4; }
    b[8] = 0;
    print_string(b);
}
static int pm_load_source(const char* who, const char* file, int* len) {
    *len = pm_host_read(0, file, g_pm_src, PM_SRC_MAX);
    if (*len < 0) { print_string(who); print_string(" error file not found "); print_string(file); print_string("\n"); return -1; }
    return 0;
}
static int pm_compile_report(const char* who, int len, pm_program_t* prog) {
    int st = pm_compile(g_pm_src, len, prog, &g_pm_host);
    if (st == PM_OK) return 0;
    print_string(who);
    print_string(" error line "); print_int(prog->err_line);
    print_string(" col "); print_int(prog->err_col);
    print_string(": "); print_string(prog->err); print_string("\n");
    return -1;
}
/* US-050: file and VM operations behind the full-screen OS-UI pm-ide
 * (userspace/osui_ide.c, userspace/osui_gui.c). Same store and VM as
 * pm-edit; the verdict is one status line on the IDE frame. */
static void ide_msg_add(char* msg, int max, int* n, const char* s) {
    while (s && *s && *n < max - 1) msg[(*n)++] = *s++;
    msg[*n] = 0;
}
static void ide_msg_int(char* msg, int max, int* n, int v) {
    char b[12]; int k = 0;
    unsigned u = v < 0 ? (unsigned)(-v) : (unsigned)v;
    if (v < 0) ide_msg_add(msg, max, n, "-");
    do { b[k++] = (char)('0' + u % 10U); u /= 10U; } while (u && k < 11);
    while (k--) { char c[2]; c[0] = b[k]; c[1] = 0; ide_msg_add(msg, max, n, c); }
}
static int shell_ide_load(const char* file, char* buf, int max) {
    return pm_host_read(0, file, buf, max);
}
static int shell_ide_save(const char* file, const char* buf, int len) {
    return pm_host_write(0, file, buf, len, 0) < 0 ? -1 : 0;
}
static int shell_ide_exec(int action, const char* file, const char* src, int len, char* msg, int max) {
    int i, st, n = 0;
    (void)file;
    if (len > PM_SRC_MAX - 1) { ide_msg_add(msg, max, &n, "error source too large"); return -1; }
    for (i = 0; i < len; i++) g_pm_src[i] = src[i];
    g_pm_src[len] = 0;
    st = pm_compile(g_pm_src, len, &g_pm_tmp, &g_pm_host);
    if (st != PM_OK) {
        ide_msg_add(msg, max, &n, "error line "); ide_msg_int(msg, max, &n, g_pm_tmp.err_line);
        ide_msg_add(msg, max, &n, " col "); ide_msg_int(msg, max, &n, g_pm_tmp.err_col);
        ide_msg_add(msg, max, &n, ": "); ide_msg_add(msg, max, &n, g_pm_tmp.err);
        return -1;
    }
    if (action == OSUI_IDE_CHECK) {
        ide_msg_add(msg, max, &n, "ok statements "); ide_msg_int(msg, max, &n, g_pm_tmp.statements);
        return 0;
    }
    pm_vm_reset(&g_pm_vm);
    st = pm_run(&g_pm_tmp, &g_pm_vm, &g_pm_ide_host);
    ide_msg_add(msg, max, &n, st == PM_OK ? "ok" : (st == PM_ERR_EXPECT ? "fail" : "error"));
    ide_msg_add(msg, max, &n, " line "); ide_msg_int(msg, max, &n, g_pm_vm.line);
    ide_msg_add(msg, max, &n, " prints "); ide_msg_int(msg, max, &n, (int)g_pm_vm.prints);
    ide_msg_add(msg, max, &n, " expects "); ide_msg_int(msg, max, &n, (int)g_pm_vm.expects);
    ide_msg_add(msg, max, &n, " failed "); ide_msg_int(msg, max, &n, (int)g_pm_vm.expect_failed);
    return st == PM_OK ? 0 : -1;
}

static void pm_vm_report(const char* who, int st) {
    print_string(who);
    if (st == PM_OK) print_string(" ok");
    else if (st == PM_BREAK) print_string(" break");
    else if (st == PM_ERR_EXPECT) print_string(" fail");
    else { print_string(" error "); print_string(g_pm_vm.err); }
    print_string(" line "); print_int(g_pm_vm.line);
    print_string(" steps "); print_int((int)g_pm_vm.steps);
    print_string(" prints "); print_int((int)g_pm_vm.prints);
    print_string(" writes "); print_int((int)g_pm_vm.writes);
    print_string(" expects "); print_int((int)g_pm_vm.expects);
    print_string(" failed "); print_int((int)g_pm_vm.expect_failed);
    print_string("\n");
}
static void pm_copy_prog(pm_program_t* d, const pm_program_t* s) {
    const char* a = (const char*)s; char* b = (char*)d; unsigned int i;
    for (i = 0; i < sizeof(*d); i++) b[i] = a[i];
}

/* pm-check FILE | pm-run FILE | pm-test FILE | pm-doc FILE | pm-disasm FILE
 * pm-debug FILE [LINE] | pm-compile SRC OUT | pm-exec IMG | pm-say PHRASE...
 * pm-version FILE | pm-versions FILE | pm-edit FILE | pm STATEMENT (raw line) */
/* US-067 partial: one unary gRPC call encoded as real HTTP/2 frames (HPACK
 * subset, Length-Prefixed-Message, protobuf field 1), served and parsed in
 * memory. No TCP HTTP/2 connection. */
static int grpc_wire_handler(const char* path, const char* payload, char* reply, int cap) {
    int k = 0;
    const char* h;
    reply[0] = 0;
    if (strcmp(path, "/echo.EchoService/SayHello") == 0) {
        h = "Hello "; while (*h && k < cap - 1) reply[k++] = *h++;
        while (*payload && k < cap - 1) reply[k++] = *payload++;
        reply[k] = 0;
        return 0;
    }
    if (strcmp(path, "/status.StatusService/GetStatus") == 0) {
        h = "p2p_node_active"; while (*h && k < cap - 1) reply[k++] = *h++;
        reply[k] = 0;
        return 0;
    }
    h = "unimplemented"; while (*h && k < cap - 1) reply[k++] = *h++;
    reply[k] = 0;
    return 12;
}
/* Lot 6 (US-031, US-043, US-045): guest web engine from the text console.
 *   web-render FILE        parse + style + layout, summary and display list
 *   web-dom FILE           DOM tree with computed display (inspector)
 *   web-inspect FILE ID    computed style and box of the element #ID
 *   web-console FILE       parse/CSS diagnostics (no JavaScript console)
 *   web-perf FILE [N]      ticks per phase over N renders (100 Hz PIT) */
extern we_doc_t* osui_gui_web_doc(void);
static void web_out(void* c, const char* s) { (void)c; print_string(s); }
static void cmd_web(shell_context_t* ctx, const char* command, char args[][128], int arg_count) {
    char status[320];
    we_doc_t* d = osui_gui_web_doc();
    uint32_t i;
    if (arg_count < 1 || (strcmp(command, "web-inspect") == 0 && arg_count < 2)) {
        print_string("usage: "); print_string(command);
        print_string(strcmp(command, "web-inspect") == 0 ? " FICHIER ID\n" : " FICHIER\n");
        return;
    }
    if (strcmp(command, "web-perf") == 0) {
        static char src[OSUI_WEB_SRC_MAX];
        int n = pm_host_read(0, args[0], src, OSUI_WEB_SRC_MAX - 1), runs = 20, r;
        unsigned int t0, tp = 0, ts = 0, tl = 0, t;
        if (arg_count >= 2) { const char* q = args[1]; runs = 0; while (*q >= '0' && *q <= '9') runs = runs * 10 + (*q++ - '0'); if (runs < 1) runs = 1; if (runs > 500) runs = 500; }
        if (n < 0) { print_string("web-perf error not found "); print_string(args[0]); print_string("\n"); return; }
        for (r = 0; r < runs; r++) {
            t0 = sys_ticks();
            if (we_parse(d, src, n) != 0) { print_string("web-perf error parse\n"); return; }
            t = sys_ticks(); tp += t - t0; t0 = t;
            (void)we_style(d);
            t = sys_ticks(); ts += t - t0; t0 = t;
            (void)we_layout_viewport(d, OSUI_WEB_VIEWPORT, OSUI_WEB_VIEWPORT_H);
            t = sys_ticks(); tl += t - t0;
        }
        print_string("web-perf runs "); print_int(runs);
        print_string(" parse_ticks "); print_int((int)tp);
        print_string(" style_ticks "); print_int((int)ts);
        print_string(" layout_ticks "); print_int((int)tl);
        print_string(" ms_per_render "); print_int((int)(((tp + ts + tl) * 10U) / (unsigned)runs));
        print_string(" nodes "); print_int((int)d->perf.nodes);
        print_string(" rules "); print_int((int)d->perf.rules);
        print_string(" decls "); print_int((int)d->perf.decls_applied);
        print_string(" boxes "); print_int((int)d->perf.boxes);
        print_string(" items "); print_int((int)d->perf.items);
        print_string(((tp + ts + tl) * 10U) / (unsigned)runs <= 100U ? " budget ok\n" : " budget over\n");
        ctx->last_rc = 0;
        return;
    }
    if (osui_gui_web_load(args[0], status, (int)sizeof(status)) != 0) {
        print_string(status); print_string("\n");
        return;
    }
    if (strcmp(command, "web-render") == 0) {
        print_string(status); print_string("\n");
        if (d->title[0]) {
            static char tu[sizeof(d->title) * 3 + 1];
            print_string("web title "); print_string(d->title); print_string("\n");
            /* Lot 72: a title with glyph page selectors, also as UTF-8 */
            if (os_display_cells(d->title, (int)sizeof(d->title)) != (int)strlen(d->title)) {
                os_display_str_to_utf8(d->title, (int)sizeof(d->title), tu, (int)sizeof(tu));
                print_string("web title utf8 "); print_string(tu); print_string("\n");
            }
        }
        for (i = 0; i < d->nitems; i++) {
            const os_fb_web_item_t* it = &d->items[i];
            print_string(it->kind == OS_FB_WEB_RECT ? "web item rect " : it->kind == OS_FB_WEB_BORDER ? "web item border " : "web item text ");
            print_int(it->x); print_string(" "); print_int(it->y); print_string(" ");
            print_int(it->w); print_string("x"); print_int(it->h);
            print_string(" #"); pm_print_hex(it->color & 0xFFFFFFU);
            if (it->kind == OS_FB_WEB_TEXT) { print_string(it->bold ? " bold \"" : " \""); print_string(it->text); print_string("\""); }
            if (it->kind == OS_FB_WEB_TEXT && ((it->pad >> 8) & 7u)) {
                /* Lot 72: glyph page of the item, and its text as UTF-8 */
                static char u8[OS_FB_WEB_TEXT_LEN * 3 + 1];
                int k, o = 0, pg = (int)((it->pad >> 8) & 7u);
                for (k = 0; k < OS_FB_WEB_TEXT_LEN && it->text[k]; k++) {
                    int m = os_display_to_utf8_page((unsigned)pg, (unsigned char)it->text[k], u8 + o, (int)sizeof(u8) - 1 - o);
                    if (m <= 0) break;
                    o += m;
                }
                u8[o] = 0;
                print_string(" page "); print_int(pg);
                print_string(" utf8 \""); print_string(u8); print_string("\"");
            }
            print_string("\n");
        }
        print_string("web-render ok\n");
    } else if (strcmp(command, "web-dom") == 0) {
        we_dump_dom(d, web_out, 0);
        print_string("web-dom ok nodes "); print_int((int)d->nnodes); print_string("\n");
    } else if (strcmp(command, "web-inspect") == 0) {
        int idx = we_find_id(d, args[1]);
        if (idx < 0) { print_string("web-inspect error no element #"); print_string(args[1]); print_string("\n"); return; }
        we_inspect(d, idx, web_out, 0);
    } else {
        for (i = 0; i < d->ndiag; i++) { print_string("web-console "); print_string(d->diag[i]); print_string("\n"); }
        print_string("web-console ok diag "); print_int((int)d->ndiag);
        print_string(" dropped "); print_int((int)d->diag_dropped);
        print_string(" unknown_props "); print_int((int)d->perf.unknown_props);
        print_string(" scripts_skipped "); print_int((int)d->perf.scripts_skipped);
        print_string(" sanitized "); print_int(osui_gui_web_sanitized()); print_string("\n");
        {   /* US-044: accessibility audit of the same source */
            static char src[OSUI_WEB_SRC_MAX];
            webrt_a11y_t a;
            int n = pm_host_read(0, args[0], src, OSUI_WEB_SRC_MAX - 1);
            if (n >= 0) {
                src[n] = 0;
                (void)webrt_a11y_audit(src, &a);
                print_string("web-console a11y issues "); print_int(a.issues);
                print_string(" img_no_alt "); print_int(a.img_no_alt);
                print_string(" heading_skips "); print_int(a.heading_skips);
                print_string(" lang_missing "); print_int(a.lang_missing); print_string("\n");
            }
        }
    }
    ctx->last_rc = 0;
}

static void cmd_grpc_wire(shell_context_t* ctx, char args[][128], int arg_count) {
    static unsigned char req[512], resp[512];
    char path[64], msg[160];
    int n, m, hs = 0, gs = 0, frames = 0, pre;
    ctx->last_rc = 1;
    if (arg_count < 2) { print_string("usage: grpc-wire SERVICE METHOD [PAYLOAD]\n"); return; }
    pre = gw_h2_preface(req, (int)sizeof(req));
    n = gw_build_request(req, (int)sizeof(req), args[0], args[1], arg_count > 2 ? args[2] : "");
    if (pre < 0 || n < 0) { print_string("grpc-wire error encode\n"); return; }
    m = gw_serve(req, n, grpc_wire_handler, resp, (int)sizeof(resp), path, (int)sizeof(path));
    if (m < 0) { print_string("grpc-wire error serve "); print_int(m); print_string("\n"); return; }
    if (gw_parse_response(resp, m, &hs, &gs, msg, (int)sizeof(msg), &frames) != GW_OK) {
        print_string("grpc-wire error parse\n"); return;
    }
    print_string("grpc-wire ok path "); print_string(path);
    print_string(" http "); print_int(hs);
    print_string(" grpc-status "); print_int(gs);
    print_string(" frames "); print_int(frames);
    print_string(" request_bytes "); print_int(n);
    print_string(" response_bytes "); print_int(m);
    print_string(" message "); print_string(msg);
    print_string(" transport=memory\n");
    ctx->last_rc = gs == 0 ? 0 : 2;
}

static int pm_crl_revoked(const uint8_t d[32]) {
    static char crl[400];
    int n = pm_host_read(0, "/etc/pm_ca.crl", crl, (int)sizeof(crl));
    return n > 0 && pm_crl_has(crl, n, d);
}
/* 0 verified, -1 no CA pub, -2 no FILE.ca record, -3 bad signature. */
/* Lot 6 (US-059/060): kernel sealing of the CA private key. */
static int pm_seal_op(uint32_t op, const void* in, int in_len, void* out, int cap) {
    int rc;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_KEY_SEAL), "b"(op), "c"(in), "d"(in_len), "S"(out), "D"(cap) : "memory");
    return rc;
}
static int pm_ca_check(const char* file, const uint8_t d[32]) {
    uint8_t pk[CSIG_PK], sig[CSIG_SIG];
    char pbuf[288], sbuf[160], path_ca[RAMFS_PATH_MAX];
    int n, m, k = 0;
    n = pm_host_read(0, "/etc/pm_ca.pub", pbuf, (int)sizeof(pbuf) - 1);
    if (n < 10 + 2 * CSIG_PK || strncmp(pbuf, "pmca1 pub=", 10) != 0) return -1;
    pbuf[n] = 0;
    if (pm_hex_load(pbuf + 10, CSIG_PK, pk) != 0) return -1;
    while (file[k] && k < RAMFS_PATH_MAX - 4) { path_ca[k] = file[k]; k++; }
    path_ca[k++] = '.'; path_ca[k++] = 'c'; path_ca[k++] = 'a'; path_ca[k] = 0;
    m = pm_host_read(0, path_ca, sbuf, (int)sizeof(sbuf) - 1);
    if (m < 13 + 2 * CSIG_SIG || strncmp(sbuf, "pmca1sig sig=", 13) != 0) return -2;
    sbuf[m] = 0;
    if (pm_hex_load(sbuf + 13, CSIG_SIG, sig) != 0) return -3;
    if (!csig_pk_valid(pk) || !csig_verify(pk, d, 32, sig)) return -3;
    return 0;
}

static void cmd_pm(shell_context_t* ctx, const char* command, char args[][128], int arg_count) {
    int len = 0, st;
    g_pm_ctx = ctx;
    ctx->last_rc = 1;
    if (strcmp(command, "pm-say") == 0) {
        char phrase[256]; int p = 0, i, j;
        if (!g_pm_loaded) { print_string("pm-say error no program loaded\n"); return; }
        for (i = 0; i < arg_count; i++) {
            if (i && p < 254) phrase[p++] = ' ';
            for (j = 0; args[i][j] && p < 254; j++) phrase[p++] = args[i][j];
        }
        phrase[p] = 0;
        st = pm_say(&g_pm_prog, &g_pm_vm, &g_pm_host, phrase);
        pm_vm_report("pm-say", st);
        ctx->last_rc = st == PM_OK ? 0 : 1;
        return;
    }
    if (strcmp(command, "pm-catalog") == 0 || strcmp(command, "pm-catalog-search") == 0) {
        static os_dirent_t ents[16];
        char path[RAMFS_PATH_MAX]; int n = sys_listdir("/pm", ents, 16), i, shown = 0;
        const char* qfilter = (arg_count > 0) ? args[0] : 0;
        for (i = 0; i < n; i++) {
            int k = 0, j = 0, m, l;
            char desc[80]; desc[0] = 0;
            if (ents[i].flags == OS_DIRENT_DIR) continue;
            l = (int)strlen(ents[i].name);
            if (l < 4 || strcmp(ents[i].name + l - 3, ".pm") != 0) continue;
            { const char* pre = "/pm/"; while (pre[k]) { path[k] = pre[k]; k++; } }
            while (ents[i].name[j] && k < RAMFS_PATH_MAX - 1) path[k++] = ents[i].name[j++];
            path[k] = 0;
            m = pm_host_read(0, path, g_pm_src, PM_SRC_MAX - 1);
            if (m > 3 && g_pm_src[0] == '#' && g_pm_src[1] == '#') {
                int e = 2, q = 0;
                while (e < m && g_pm_src[e] != '\n' && q < 79) desc[q++] = g_pm_src[e++];
                desc[q] = 0;
            }
            if (qfilter && !strstr(ents[i].name, qfilter) && !strstr(desc, qfilter)) continue;
            print_string("pm-catalog "); print_string(ents[i].name); print_string(" -");
            if (desc[0]) print_string(desc);
            print_string("\n");
            shown++;
        }
        print_string("pm-catalog ok "); print_int(shown); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-ca-seal") == 0) {
        /* Lot 6: kernel sealing state and the key file format. */
        os_seal_status_t st;
        char kbuf[16];
        int n;
        if (pm_seal_op(OS_SEAL_OP_STATUS, 0, 0, &st, 0) != 0) { print_string("pm-ca-seal error status\n"); return; }
        n = pm_host_read(0, "/etc/pm_ca.key", kbuf, (int)sizeof(kbuf) - 1);
        print_string("pm-ca-seal ready "); print_int((int)st.ready);
        print_string(" seals "); print_int((int)st.seals);
        print_string(" unseals "); print_int((int)st.unseals);
        print_string(" failures "); print_int((int)st.failures);
        print_string(" key ");
        if (n >= 13 && strncmp(kbuf, "pmca2 sealed=", 13) == 0) print_string("sealed");
        else if (n >= 10 && strncmp(kbuf, "pmca1 key=", 10) == 0) print_string("clear");
        else print_string("none");
        print_string(" end\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-ca-init") == 0) {
        /* Local CA (US-060): Schnorr key pair on the collab group. Lot 6:
         * the private key is sealed by the kernel (SYS_KEY_SEAL, AES-GCM
         * bound to this task name, per-boot key: no TPM, simule) and only
         * the sealed blob reaches /etc/pm_ca.key. Not a public authority. */
        uint8_t seed[32], sk[CSIG_SK], pk[CSIG_PK], blob[CSIG_SK + OS_SEAL_OVERHEAD];
        char rec[384];
        const char* h;
        int q, i, bn;
        uint32_t t = (uint32_t)sys_ticks();
        for (i = 0; i < 32; i++) seed[i] = (uint8_t)(i * 13 + (int)t);
        if (csig_keypair(seed, sk, pk) != 0) { print_string("pm-ca-init error keygen failed\n"); return; }
        bn = pm_seal_op(OS_SEAL_OP_SEAL, sk, CSIG_SK, blob, (int)sizeof(blob));
        for (i = 0; i < CSIG_SK; i++) ((volatile uint8_t*)sk)[i] = 0;
        for (i = 0; i < 32; i++) ((volatile uint8_t*)seed)[i] = 0;
        if (bn != CSIG_SK + (int)OS_SEAL_OVERHEAD) { print_string("pm-ca-init error seal failed\n"); return; }
        (void)sys_mkdir("/etc");
        q = 0; h = "pmca1 pub="; while (*h) rec[q++] = *h++;
        for (i = 0; i < CSIG_PK; i++) { rec[q++] = "0123456789abcdef"[pk[i] >> 4]; rec[q++] = "0123456789abcdef"[pk[i] & 15]; }
        rec[q++] = '\n';
        if (pm_host_write(0, "/etc/pm_ca.pub", rec, q, 0) < 0) { print_string("pm-ca-init error write pub failed\n"); return; }
        q = 0; h = "pmca2 sealed="; while (*h) rec[q++] = *h++;
        for (i = 0; i < bn; i++) { rec[q++] = "0123456789abcdef"[blob[i] >> 4]; rec[q++] = "0123456789abcdef"[blob[i] & 15]; }
        rec[q++] = '\n';
        if (pm_host_write(0, "/etc/pm_ca.key", rec, q, 0) < 0) { print_string("pm-ca-init error write key failed\n"); return; }
        print_string("pm-ca-init sealed key /etc/pm_ca.key\n");
        print_string("pm-ca-init ok /etc/pm_ca.pub\n");
        ctx->last_rc = 0;
        return;
    }
    if (arg_count < 1) { print_string("usage: "); print_string(command); print_string(" FICHIER\n"); return; }
    if (strcmp(command, "pm-exec") == 0) {
        len = pm_host_read(0, args[0], (char*)g_pm_img, PM_IMAGE_MAX);
        if (len < 0 || pm_image_read(g_pm_img, len, &g_pm_tmp) != PM_OK) {
            print_string("pm-exec error image rejected "); print_string(args[0]); print_string("\n");
            return;
        }
        pm_copy_prog(&g_pm_prog, &g_pm_tmp);
        g_pm_loaded = 1;
        pm_vm_reset(&g_pm_vm);
        st = pm_run(&g_pm_prog, &g_pm_vm, &g_pm_host);
        pm_vm_report("pm-exec", st);
        ctx->last_rc = st == PM_OK ? 0 : 1;
        return;
    }
    if (strcmp(command, "pm-versions") == 0) {
        char path[RAMFS_PATH_MAX]; int v, n, found = 0;
        for (v = 1; v <= 9; v++) {
            int k = 0;
            while (args[0][k] && k < RAMFS_PATH_MAX - 4) { path[k] = args[0][k]; k++; }
            path[k++] = '.'; path[k++] = 'v'; path[k++] = (char)('0' + v); path[k] = 0;
            n = pm_host_read(0, path, g_pm_src, PM_SRC_MAX);
            if (n < 0) continue;
            found++;
            print_string("pm-versions "); print_string(path);
            print_string(" bytes "); print_int(n);
            print_string(" checksum "); pm_print_hex(pm_checksum((const unsigned char*)g_pm_src, n));
            print_string("\n");
        }
        print_string("pm-versions ok "); print_int(found); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-edit") == 0 || strcmp(command, "pm-ide") == 0) {
        /* US-050 stays a line editor. pm-ide is the same editor as pm-edit:
         * line numbers (.l), syntax check (.c), VM run (.r), save (.), quit (.q).
         * Not a full-screen IDE and not an OS-UI surface. */
        char line[MAX_COMMAND_LENGTH];
        const char* tag = strcmp(command, "pm-ide") == 0 ? "pm-ide" : "pm-edit";
        int n = pm_host_read(0, args[0], g_pm_src, PM_SRC_MAX - 1);
        if (n < 0) n = 0;
        print_string(tag); print_string(" "); print_string(args[0]); print_string(" ['.' save, '.l' list, '.c' check, '.r' run, '.q' quit]\n");
        while (1) {
            int k = 0;
            print_string(tag); print_string("> ");
            line[0] = 0;
            gets(line, (int)sizeof(line));
            if (strcmp(line, ".q") == 0) { print_string(tag); print_string(" quit unsaved\n"); return; }
            if (strcmp(line, ".c") == 0) {
                g_pm_src[n] = 0;
                if (pm_compile_report(tag, n, &g_pm_tmp) == 0) {
                    print_string(tag); print_string(" check ok statements "); print_int(g_pm_tmp.statements); print_string("\n");
                }
                continue;
            }
            if (strcmp(line, ".r") == 0) {
                pm_vm_t vm;
                int rst;
                g_pm_src[n] = 0;
                if (pm_compile_report(tag, n, &g_pm_tmp) == 0) {
                    pm_vm_reset(&vm);
                    rst = pm_run(&g_pm_tmp, &vm, &g_pm_host);
                    print_string(tag);
                    print_string(rst == PM_OK ? " run ok\n" : " run fail\n");
                }
                continue;
            }
            if (strcmp(line, ".l") == 0) {
                int line_num = 1, idx = 0;
                g_pm_src[n] = 0;
                print_string("1: ");
                while (idx < n) {
                    char c_buf[2];
                    c_buf[0] = g_pm_src[idx]; c_buf[1] = 0;
                    print_string(c_buf);
                    if (g_pm_src[idx] == '\n' && idx + 1 < n) {
                        line_num++;
                        print_int(line_num);
                        print_string(": ");
                    }
                    idx++;
                }
                if (n && g_pm_src[n - 1] != '\n') print_string("\n");
                continue;
            }
            if (strcmp(line, ".") == 0) break;
            while (line[k] && n < PM_SRC_MAX - 2) g_pm_src[n++] = line[k++];
            if (n < PM_SRC_MAX - 1) g_pm_src[n++] = '\n';
        }
        if (pm_host_write(0, args[0], g_pm_src, n, 0) < 0) { print_string(tag); print_string(" error write failed\n"); return; }
        print_string(tag); print_string(" saved "); print_string(args[0]); print_string(" bytes "); print_int(n); print_string("\n");
        if (pm_compile_report(tag, n, &g_pm_tmp) == 0) {
            print_string(tag); print_string(" check ok statements "); print_int(g_pm_tmp.statements); print_string("\n");
            ctx->last_rc = 0;
        }
        return;
    }
    if (strcmp(command, "pm-install") == 0 || strcmp(command, "pm-catalog-fetch") == 0) {
        /* PromptProgram catalog installer (US-059): /pm/NAME -> NAME,
         * validates program syntax and writes local package file. */
        const char* tag = strcmp(command, "pm-catalog-fetch") == 0 ? "pm-catalog-fetch" : "pm-install";
        char src[RAMFS_PATH_MAX]; int k = 0, j = 0;
        const char* pre = "/pm/";
        while (pre[k]) { src[k] = pre[k]; k++; }
        while (args[0][j] && k < RAMFS_PATH_MAX - 1) src[k++] = args[0][j++];
        src[k] = 0;
        const char* ca = "unsigned";
        if (pm_load_source(tag, src, &len) != 0) return;
        if (pm_compile_report(tag, len, &g_pm_tmp) != 0) return;
        {
            /* US-060 partial: a revoked source is refused; a local CA record
             * NAME.ca, when present, must verify against /etc/pm_ca.pub. */
            uint8_t d[32];
            int rc;
            pm_sig_digest(g_pm_src, len, d);
            if (pm_crl_revoked(d)) { print_string(tag); print_string(" refused "); print_string(args[0]); print_string(" revoked\n"); return; }
            rc = pm_ca_check(args[0], d);
            if (rc == -3) { print_string(tag); print_string(" refused "); print_string(args[0]); print_string(" signature invalid\n"); return; }
            if (rc == 0) ca = "verified";
        }
        if (pm_host_write(0, args[0], g_pm_src, len, 0) < 0) { print_string(tag); print_string(" error write failed\n"); return; }
        print_string(tag); print_string(" ok "); print_string(args[0]);
        print_string(" bytes "); print_int(len);
        print_string(" checksum "); pm_print_hex(pm_checksum((const unsigned char*)g_pm_src, len));
        print_string(" ca="); print_string(ca);
        print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-verify") == 0) {
        char cert[RAMFS_PATH_MAX], rec[96], want[9]; int k = 0, n, i;
        unsigned int sum;
        if (pm_load_source("pm-verify", args[0], &len) != 0) return;
        sum = pm_checksum((const unsigned char*)g_pm_src, len);
        while (args[0][k] && k < RAMFS_PATH_MAX - 6) { cert[k] = args[0][k]; k++; }
        cert[k++] = '.'; cert[k++] = 'c'; cert[k++] = 'e'; cert[k++] = 'r'; cert[k++] = 't'; cert[k] = 0;
        n = pm_host_read(0, cert, rec, (int)sizeof(rec) - 1);
        if (n < 0) { print_string("pm-verify error no certificate record\n"); return; }
        rec[n] = 0;
        for (i = 0; i < 8; i++) { want[7 - i] = "0123456789abcdef"[sum & 15U]; sum >>= 4; }
        want[8] = 0;
        for (i = 0; rec[i] && !(rec[i] == 's' && rec[i + 1] == 'u' && rec[i + 2] == 'm' && rec[i + 3] == '='); i++) {}
        if (!rec[i] || strncmp(rec + i + 4, want, 8) != 0) {
            print_string("pm-verify mismatch "); print_string(args[0]); print_string(" sum="); print_string(want); print_string("\n");
            return;
        }
        {
            char path[RAMFS_PATH_MAX]; int m, j;
            pm_sig_path(args[0], path);
            m = pm_host_read(0, path, g_pm_sigrec, (int)sizeof(g_pm_sigrec) - 1);
            if (m >= 0) {
                uint8_t pk[CSIG_PK], sig[CSIG_SIG], d[32]; char fpr[17]; int bad = 0;
                g_pm_sigrec[m] = 0;
                if (m < 10 + 2 * CSIG_PK + 5 + 2 * CSIG_SIG || strncmp(g_pm_sigrec, "pmsig1 pk=", 10) != 0) bad = 1;
                for (j = 0; !bad && j < CSIG_PK; j++) { int a = pm_hexval(g_pm_sigrec[10 + 2 * j]), b = pm_hexval(g_pm_sigrec[11 + 2 * j]); if (a < 0 || b < 0) bad = 1; else pk[j] = (uint8_t)(a * 16 + b); }
                for (j = 0; !bad && j < CSIG_SIG; j++) { int o = 10 + 2 * CSIG_PK + 5, a = pm_hexval(g_pm_sigrec[o + 2 * j]), b = pm_hexval(g_pm_sigrec[o + 1 + 2 * j]); if (a < 0 || b < 0) bad = 1; else sig[j] = (uint8_t)(a * 16 + b); }
                pm_sig_digest(g_pm_src, len, d);
                if (bad || !csig_pk_valid(pk) || !csig_verify(pk, d, 32, sig)) {
                    print_string("pm-verify signature bad "); print_string(path); print_string("\n");
                    return;
                }
                collab_key_fpr(pk, fpr);
                print_string("pm-verify signature ok author "); print_string(fpr); print_string("\n");
            }
        }
        print_string("pm-verify ok "); print_string(args[0]); print_string(" sum="); print_string(want); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (pm_load_source(command, args[0], &len) != 0) return;
    if (strcmp(command, "pm-assist") == 0) {
        /* US-058 (partial): rule based assistant, no language model. */
        static char abuf[1024];
        int hints = 0;
        st = pm_assist(g_pm_src, len, &g_pm_host, abuf, (int)sizeof(abuf), &hints);
        print_string(abuf);
        ctx->last_rc = st == PM_OK ? 0 : 1;
        return;
    }
    if (strcmp(command, "pm-version") == 0) {
        char path[RAMFS_PATH_MAX]; int v, k;
        for (v = 1; v <= 9; v++) {
            char probe[4];
            k = 0;
            while (args[0][k] && k < RAMFS_PATH_MAX - 4) { path[k] = args[0][k]; k++; }
            path[k++] = '.'; path[k++] = 'v'; path[k++] = (char)('0' + v); path[k] = 0;
            if (pm_host_read(0, path, probe, (int)sizeof(probe)) < 0) break;
        }
        if (v > 9) { print_string("pm-version error 9 versions max\n"); return; }
        if (pm_host_write(0, path, g_pm_src, len, 0) < 0) { print_string("pm-version error write failed\n"); return; }
        print_string("pm-version ok "); print_string(path);
        print_string(" checksum "); pm_print_hex(pm_checksum((const unsigned char*)g_pm_src, len));
        print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (pm_compile_report(command, len, &g_pm_tmp) != 0) return;
    if (strcmp(command, "pm-cross") == 0) {
        /* US-055 (partial): PMC1 to C99 (`pm-cross FILE`) or Python 3
         * (`pm-cross FILE py`). The text goes to the console between
         * markers (the file store caps a file at 1 KB); the host run of
         * it is checked by unit tests. No native code generator. */
        static char cbuf[16384];
        int py = 0, instr = 0, n;
        if (arg_count > 1) {
            if (strcmp(args[1], "py") != 0) { print_string("pm-cross error target (c99 or py)\n"); return; }
            py = 1;
        }
        n = py ? pm_cross_py(&g_pm_tmp, cbuf, (int)sizeof(cbuf), &instr)
               : pm_cross_c(&g_pm_tmp, cbuf, (int)sizeof(cbuf), &instr);
        if (n < 0) {
            print_string(py ? "pm-cross error program too large for the Python target\n"
                            : "pm-cross error program too large for the C target\n");
            return;
        }
        print_string("pm-cross begin\n");
        print_string(cbuf);
        print_string("pm-cross end\n");
        print_string(py ? "pm-cross ok target=py3 bytes=" : "pm-cross ok target=c99 bytes=");
        print_int(n);
        print_string(" instructions="); print_int(instr); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-check") == 0) {
        print_string("pm-check ok "); print_string(args[0]);
        print_string(" statements "); print_int(g_pm_tmp.statements);
        print_string(" triggers "); print_int(g_pm_tmp.ntrig);
        print_string(" bytecode "); print_int(g_pm_tmp.code_len);
        print_string(" folded "); print_int(g_pm_tmp.folded);
        print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-ca-sign") == 0) {
        uint8_t sk[CSIG_SK], sig[CSIG_SIG], d[32], blob[CSIG_SK + OS_SEAL_OVERHEAD];
        char kbuf[128], path_ca[RAMFS_PATH_MAX], rec[160];
        const char* h;
        int n, i, q = 0, k = 0, rc;
        if (pm_load_source("pm-ca-sign", args[0], &len) != 0) return;
        n = pm_host_read(0, "/etc/pm_ca.key", kbuf, (int)sizeof(kbuf) - 1);
        if (n >= 10 && strncmp(kbuf, "pmca1 key=", 10) == 0) {
            /* Lot 6: a clear private key is refused (rerun pm-ca-init). */
            print_string("pm-ca-sign error clear CA key refused (run pm-ca-init)\n");
            return;
        }
        if (n < 13 + 2 * (int)sizeof(blob) || strncmp(kbuf, "pmca2 sealed=", 13) != 0) { print_string("pm-ca-sign error no CA key (run pm-ca-init)\n"); return; }
        kbuf[n] = 0;
        if (pm_hex_load(kbuf + 13, (int)sizeof(blob), blob) != 0) { print_string("pm-ca-sign error bad CA key\n"); return; }
        rc = pm_seal_op(OS_SEAL_OP_UNSEAL, blob, (int)sizeof(blob), sk, CSIG_SK);
        if (rc != CSIG_SK) {
            print_string("pm-ca-sign error unseal refused rc "); print_int(rc); print_string("\n");
            return;
        }
        pm_sig_digest(g_pm_src, len, d);
        rc = csig_sign(sk, d, 32, sig);
        for (i = 0; i < CSIG_SK; i++) ((volatile uint8_t*)sk)[i] = 0;
        if (rc != 0) { print_string("pm-ca-sign error sign failed\n"); return; }
        while (args[0][k] && k < RAMFS_PATH_MAX - 4) { path_ca[k] = args[0][k]; k++; }
        path_ca[k++] = '.'; path_ca[k++] = 'c'; path_ca[k++] = 'a'; path_ca[k] = 0;
        h = "pmca1sig sig="; while (*h) rec[q++] = *h++;
        for (i = 0; i < CSIG_SIG; i++) { rec[q++] = "0123456789abcdef"[sig[i] >> 4]; rec[q++] = "0123456789abcdef"[sig[i] & 15]; }
        rec[q++] = '\n';
        if (pm_host_write(0, path_ca, rec, q, 0) < 0) { print_string("pm-ca-sign error write failed\n"); return; }
        print_string("pm-ca-sign ok "); print_string(path_ca); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-ca-verify") == 0) {
        uint8_t d[32];
        int rc;
        if (pm_load_source("pm-ca-verify", args[0], &len) != 0) return;
        pm_sig_digest(g_pm_src, len, d);
        if (pm_crl_revoked(d)) { print_string("pm-ca-verify error revoked "); print_string(args[0]); print_string("\n"); return; }
        rc = pm_ca_check(args[0], d);
        if (rc == -1) { print_string("pm-ca-verify error no CA pub (run pm-ca-init)\n"); return; }
        if (rc == -2) { print_string("pm-ca-verify error no CA cert record\n"); return; }
        if (rc != 0) { print_string("pm-ca-verify error signature invalid\n"); return; }
        print_string("pm-ca-verify ok trust_chain verified "); print_string(args[0]); print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-ca-revoke") == 0) {
        /* US-060 partial: local revocation list /etc/pm_ca.crl. */
        static char crl[400];
        uint8_t d[32];
        int n;
        if (pm_load_source("pm-ca-revoke", args[0], &len) != 0) return;
        pm_sig_digest(g_pm_src, len, d);
        n = pm_host_read(0, "/etc/pm_ca.crl", crl, (int)sizeof(crl));
        if (n < 0) n = 0;
        n = pm_crl_add(crl, n, 384, d);
        if (n < 0) { print_string("pm-ca-revoke error crl full\n"); return; }
        (void)sys_mkdir("/etc");
        if (pm_host_write(0, "/etc/pm_ca.crl", crl, n, 0) < 0) { print_string("pm-ca-revoke error write failed\n"); return; }
        print_string("pm-ca-revoke ok "); print_string(args[0]);
        print_string(" entries "); print_int(n / (8 + 2 * PM_CRL_DIGEST)); print_string(" /etc/pm_ca.crl\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-certify") == 0) {
        /* Local certification record (US-060, partial): the program must
         * validate and its expect tests must pass; the record keeps the
         * FNV-1a sum of the source. Not a signature. */
        char cert[RAMFS_PATH_MAX], rec[96]; int k = 0, r = 0, i;
        unsigned int sum = pm_checksum((const unsigned char*)g_pm_src, len);
        pm_copy_prog(&g_pm_prog, &g_pm_tmp);
        pm_vm_reset(&g_pm_vm);
        st = pm_run(&g_pm_prog, &g_pm_vm, &g_pm_host);
        if (st != PM_OK || g_pm_vm.expects == 0) {
            print_string("pm-certify refused "); print_string(args[0]);
            print_string(g_pm_vm.expects == 0 ? " no expect\n" : " tests failed\n");
            return;
        }
        while (args[0][k] && k < RAMFS_PATH_MAX - 6) { cert[k] = args[0][k]; k++; }
        cert[k++] = '.'; cert[k++] = 'c'; cert[k++] = 'e'; cert[k++] = 'r'; cert[k++] = 't'; cert[k] = 0;
        { const char* h = "pmcert1 sum="; while (*h) rec[r++] = *h++; }
        for (i = 7; i >= 0; i--) rec[r++] = "0123456789abcdef"[(sum >> (i * 4)) & 15U];
        { const char* h = " expects="; while (*h) rec[r++] = *h++; }
        rec[r++] = (char)('0' + (g_pm_vm.expects % 10U));
        rec[r++] = '\n';
        if (pm_host_write(0, cert, rec, r, 0) < 0) { print_string("pm-certify error write failed\n"); return; }
        rec[r - 1] = 0;
        print_string("pm-certify ok "); print_string(cert); print_string(" "); print_string(rec); print_string("\n");
        {
            uint8_t d[32], sig[CSIG_SIG], pk[CSIG_PK]; char path[RAMFS_PATH_MAX], fpr[17]; int q = 0;
            pm_sig_digest(g_pm_src, len, d);
            if (shell_collab_sign(d, 32, sig, pk) != 0) { print_string("pm-certify unsigned (no node key: collab-join first)\n"); }
            else {
                const char* h = "pmsig1 pk=";
                while (*h) g_pm_sigrec[q++] = *h++;
                for (i = 0; i < CSIG_PK; i++) { g_pm_sigrec[q++] = "0123456789abcdef"[pk[i] >> 4]; g_pm_sigrec[q++] = "0123456789abcdef"[pk[i] & 15]; }
                h = " sig="; while (*h) g_pm_sigrec[q++] = *h++;
                for (i = 0; i < CSIG_SIG; i++) { g_pm_sigrec[q++] = "0123456789abcdef"[sig[i] >> 4]; g_pm_sigrec[q++] = "0123456789abcdef"[sig[i] & 15]; }
                g_pm_sigrec[q++] = '\n';
                pm_sig_path(args[0], path);
                if (pm_host_write(0, path, g_pm_sigrec, q, 0) < 0) { print_string("pm-certify error signature write failed\n"); return; }
                collab_key_fpr(pk, fpr);
                print_string("pm-certify signed "); print_string(path); print_string(" author "); print_string(fpr); print_string("\n");
            }
        }
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-doc") == 0) {
        pm_doc(g_pm_src, len, &g_pm_tmp, g_pm_text, (int)sizeof(g_pm_text));
        print_string(g_pm_text);
        print_string("pm-doc ok\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-disasm") == 0) {
        if (pm_disasm(&g_pm_tmp, g_pm_text, (int)sizeof(g_pm_text)) < 0) { print_string("pm-disasm error too long\n"); return; }
        print_string(g_pm_text);
        print_string("pm-disasm ok\n");
        ctx->last_rc = 0;
        return;
    }
    if (strcmp(command, "pm-compile") == 0) {
        int n;
        if (arg_count < 2) { print_string("usage: pm-compile SOURCE SORTIE\n"); return; }
        n = pm_image_write(&g_pm_tmp, g_pm_img, PM_IMAGE_MAX);
        if (n < 0 || pm_host_write(0, args[1], (const char*)g_pm_img, n, 0) < 0) { print_string("pm-compile error write failed\n"); return; }
        print_string("pm-compile ok "); print_string(args[1]);
        print_string(" bytes "); print_int(n);
        print_string(" checksum "); pm_print_hex(pm_checksum(g_pm_img, n - 4));
        print_string(" folded "); print_int(g_pm_tmp.folded);
        print_string("\n");
        ctx->last_rc = 0;
        return;
    }
    /* pm-run, pm-test, pm-debug */
    pm_copy_prog(&g_pm_prog, &g_pm_tmp);
    g_pm_loaded = 1;
    pm_vm_reset(&g_pm_vm);
    if (strcmp(command, "pm-debug") == 0) {
        int line = 0, k;
        for (k = 0; arg_count > 1 && args[1][k] >= '0' && args[1][k] <= '9'; k++) line = line * 10 + (args[1][k] - '0');
        if (line > 0) g_pm_vm.break_line = line; else g_pm_vm.trace = 1;
    }
    st = pm_run(&g_pm_prog, &g_pm_vm, &g_pm_host);
    if (strcmp(command, "pm-test") == 0) {
        print_string(st == PM_OK ? "pm-test ok " : "pm-test fail ");
        print_string(args[0]);
        print_string(" expects "); print_int((int)g_pm_vm.expects);
        print_string(" failed "); print_int((int)g_pm_vm.expect_failed);
        if (st != PM_OK && st != PM_ERR_EXPECT) { print_string(" error "); print_string(g_pm_vm.err); }
        print_string("\n");
        ctx->last_rc = (st == PM_OK && g_pm_vm.expects > 0) ? 0 : 1;
        return;
    }
    pm_vm_report(command, st);
    ctx->last_rc = (st == PM_OK || st == PM_BREAK) ? 0 : 1;
}

/* `pm STATEMENT` keeps the raw line (quotes included) and runs it once. */
static void cmd_pm_inline(shell_context_t* ctx, const char* stmt) {
    int n = 0, st;
    g_pm_ctx = ctx;
    while (stmt[n] && n < PM_SRC_MAX - 2) { g_pm_src[n] = stmt[n]; n++; }
    g_pm_src[n++] = '\n';
    if (pm_compile_report("pm", n, &g_pm_tmp) != 0) { ctx->last_rc = 1; return; }
    pm_vm_reset(&g_pm_vm);
    st = pm_run(&g_pm_tmp, &g_pm_vm, &g_pm_host);
    pm_vm_report("pm", st);
    ctx->last_rc = st == PM_OK ? 0 : 1;
}

static int is_builtin(const char* cmd) {
    static const char* names[] = {
        "help", "ls", "dir", "ps", "task-metrics", "task-priority", "task-name", "task-capacity", "task-suspend", "task-resume", "kill-children", "children", "wait-any-result", "child-exit-count", "task-delegate", "task-events", "task-events-observe", "task-events-clear", "task-event", "task-events-forget", "task-summary", "task-events-notify", "task-events-filter", "task-events-notify-status", "task-events-watch", "task-events-unwatch", "task-events-watch-clear", "task-events-watch-status", "task-events-notify-stats", "task-events-notify-stats-clear", "task-event-replay", "task-priority-child", "task-priority-child-status", "task-events-budget", "task-events-budget-status", "fat16-list", "fat16-cat", "ata-status", "ata-debug-crash", "net-relay-status", "net-wire-status", "net-if", "lspci", "pci-rescan", "devices", "child-result", "child-result-any", "child-results", "child-results-clear", "child-results-observe", "child-results-forget", "wait", "wait-result", "sysinfo", "info", "mem", "memory",
        "history", "env", "echo", "write", "append", "touch", "clear", "cls", "exit", "quit",
        "ai", "ai-mode", "ai-help", "ai-test", "ai-stats", "ai-provider", "ai-model", "ai-runtime", "ai-continue", "ai-peer-listen", "ai-peer-accept", "ai-peer-tls-poll", "ai-peer-tls-poll", "ai-metier", "net-status",
        "pm", "pm-check", "pm-run", "pm-test", "pm-doc", "pm-disasm", "pm-debug", "pm-compile", "pm-exec", "pm-say", "pm-version", "pm-versions", "pm-edit", "pm-ide", "pm-catalog", "pm-catalog-search", "pm-catalog-fetch", "pm-install", "pm-certify", "pm-verify", "pm-ca-init", "pm-ca-sign", "pm-ca-verify", "pm-cross", "pm-assist", "pm-ca-revoke", "pm-ca-seal", "grpc-wire", "grpc-serve", "grpc-call", "grpc-calls", "grpc-tls-serve", "grpc-tls-call", "fetch", "http-get", "search", "search-open", "search-engine", "search-config", "cookies", "bookmark", "web-history", "web-back", "web-forward", "web-tab", "autofill", "settings", "web-open", "web-load", "web-forms", "web-read", "web-section", "web-input", "web-submit", "web-preview", "web-fill", "web-css", "web-find", "web-fclick", "web-fkey", "web-ftype", "web-fstate", "web-scroll", "web-bscroll", "web-links", "web-follow", "web-images", "web-anim", "http-cache", "http-keepalive", "tls-suite", "web-render", "web-dom", "web-inspect", "web-console", "web-perf", "js", "web-js",
        "prod-sample", "prod-inject", "prod-metrics", "prod-predict", "prod-alert-add", "prod-alert-del", "prod-alerts",
        "prod-log-append", "prod-log-analyze", "prod-backup", "prod-backups", "prod-backup-verify", "prod-backup-corrupt",
        "prod-restore", "prod-manifest", "prod-deploy", "prod-rollback", "prod-scale-sim", "prod-scale-run", "prod-scale-status", "prod-scale-stop", "persist-save", "persist-load", "persist-status", "persist-auto", "persist-passphrase", "persist-unlock", "prod-integrity", "prod-bench", "prod-diag",
        "prod-tutorial", "prod-feedback", "prod-usage", "prod-roadmap", "gui-help", "img-info",
        "cd", "pwd", "cat", "stat", "test", "[", "mkdir", "rmdir", "cp", "mv", "rm",
        "kill", "spawn", "yield", "ipc-send", "ipc-recv", "service-publish", "service-grant", "service-find", "service-status", "service-watch", "service-event-pull", "cap-token", "id-key", "spill-drops", "right-token", "mount-journal", "mount-journal-add", "vfs-backend-probe", "vfs-backend-write-probe", "vfs-backend-remove-probe", "vfs-backend-rename-probe", "vfs-grant", "vfs-read", "vfs-stat", "vfs-stats", "vfs-mount-add", "vfs-mount-remove", "vfs-write", "vfs-remove", "vfs-rename", "vfs-mkdir", "vfs-rmdir", "jobs", "top", "getpid", "uptime", "date", "rtc-check", "whoami",
        "alias", "unalias", "export", "which", "rc",
        "grep", "wc", "sort", "head", "tail", "gzip", "gunzip", "zcat", "tar", "zip", "unzip",
        "uniq", "cut", "tr", "nl", "tac", "rev", "seq", "diff", "cmp", "sha256sum", "crc32", "base64", "xxd", "fold", "paste", "comm",
        "find", "du", "tree", "basename", "dirname", "realpath",
        "expr", "calc", "factor", "sed",
        "printf", "od", "strings", "cal", "column", "join", "numfmt", "awk", "split", "tsort", "md5sum", "sha1sum", "cksum", "expand", "unexpand", "base32", "sha512sum", "sha384sum", "b2sum", "tee", "bc", "xargs", "unset", "true", "false", "fmt", "shuf", "sum", "hexdump", "basenc", "look", "truncate", "dd", "yes", "ed", "patch", "pr", "csplit", "jq", "csv", "envsubst", "colrm", "sponge", "semver", "ini", "diff3", "diffstat", "cronexpr", "urlparse",
        "logout", "reboot", "shutdown",
        "aistats", "aimode", "aihelp", "aitest",
        "session-new", "session-use", "session-status", "session-list", "session-end",
        "session-ttl", "session-restore", "session-cleanup", "confirm", "deny", "mcp-invoice-void",
        "agent-run", "api", "api-token", "api-revoke", "web-serve",
        "p2p-up", "p2p-down", "p2p-peers", "p2p-health", "p2p-stats", "p2p-analyze", "p2p-qos", "p2p-bwe", "p2p-probe", "p2p-pace", "p2p-flow", "p2p-shape", "ui-scale", "text-size", "ui-font", "ui-layout", "form-factor", "display-info", "power-apply", "power-sim", "power-dim", "p2p-burst", "p2p-flood", "p2p-kv", "p2p-poll",
        "p2p-send", "p2p-put", "p2p-get", "p2p-sync", "p2p-propose", "p2p-block", "p2p-unblock", "p2p-limit",
        "p2p-raft", "p2p-raft-compact", "p2p-raft-put", "p2p-grpc", "p2p-stun", "p2p-punch", "p2p-cache", "p2p-route",
        "collab-join", "collab-pay", "collab-offer", "collab-reserve", "collab-task", "collab-claim", "collab-work",
        "collab-review", "collab-rate", "collab-propose", "collab-vote", "collab-profile", "collab-forget",
        "collab-export", "collab-ticket", "collab-answer", "collab-sync", "collab-balances", "collab-audit",
        "collab-tasks", "collab-offers", "collab-votes", "collab-tickets", "collab-keys", "collab-forge",
        "collab-escrow-create", "collab-contract-deploy", "collab-signoff", "collab-escrow-release", "collab-escrow-refund", "collab-dispute-open", "collab-dispute-vote",
        "collab-auction", "collab-market-bid", "collab-auction-close", "collab-escrows", "collab-auctions",
        "hal-info", "hal-port", "screen-adapt", "gesture", "power-profile", "power-status", "dev-list",
        "mobile-ui", "devsync-set", "devsync-del", "devsync-sync", "devsync-show",
        "compat-check", "compat-scan", "notify-push", "notify-list", "notify-ack", "migrate-export",
        "migrate-import", "migrate-verify", "deploy-make", "deploy-apply", "deploy-verify", "admin-all",
        "chat", "prompt", "grant", "revoke", "escalate", "takeover", "admin-status",
        "origin-check", "origin-status", "browser-click", "browser-type", "browser-pointer", "browser-status", "browser-origin-status", "browser-pm-run",
        "browser-tab-new", "browser-tab-use", "browser-tab-list", "browser-tab-close", "browser-tab-rename", "browser-tab-pin", "browser-tab-duplicate", "browser-tab-next", "browser-tab-prev", "browser-tabs",
        "browser-fs-save", "browser-fs-load", "browser-fs-sync",
        "browser-navigate", "browser-back", "browser-forward", "browser-dom-tree", "browser-eval",
        "browser-html-render", "browser-render", "browser-css-demo",
        "web-cache", "web-csp", "web-sanitize", "web-responsive", "web-theme", "web-components", "web-a11y",
        "browser-form-fill", "browser-dom-act", "browser-fetch", "fetch-sim",
        "browser-storage-set", "browser-storage-get", "tab-storage",
        "browser-telemetry", "osui-telemetry", "pwa-manifest", "pwa-install", "pwa-list", "pwa-run",
        "browser-media", "media-status", "media-play", "media-pause", "media-stop", "media-stream",
        "mcp-invoice", "mcp-invoke", "mcp-list", "mcp-status", "mcp-auth", "mcp-credentials", "fs-list", "fs-read", "fs-write",
        "stage", "stage-prompt", "os-help", "os-status", "os-browser", "os-shell",
        "os-admin", "os-support", "os-fs", "os-p2p", "os-collab", "os-prod", "os-center", "os-close", "osui-model", "osui-provider", "osui-audit",
        "guest-status", "attach", "detach", "open",
        "gui", "graphics", "desktop", "console", "gui-status", "gui-exit", "gui-move",
        0
    };
    for (int i = 0; names[i]; i++) {
        if (strcmp(cmd, names[i]) == 0) return 1;
    }
    return 0;
}

static void cmd_which(shell_context_t* ctx, const char* cmd) {
    (void)ctx;
    if (is_builtin(cmd)) {
        print_string("which ok builtin ");
        print_string(cmd);
        print_string("\n");
        return;
    }
    print_string("which ok bin/");
    print_string(cmd);
    print_string("\n");
}

static void print_fs_err(const char* cmd, int rc) {
    print_string(cmd);
    print_string(": ");
    print_string(fsops_strerror(rc));
    print_string("\n");
}

static void cmd_mkdir(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    int rc;
    if (arg_count == 0) {
        print_error("mkdir: repertoire manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    rc = fsops_mkdir(&shell_fs_io, path);
    if (rc != 0) {
        print_fs_err("mkdir", rc);
        return;
    }
    print_fs_ok("mkdir", args[0]);
}

static void cmd_rmdir(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t st;
    int rc;
    if (arg_count == 0) {
        print_error("rmdir: repertoire manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    if (sys_stat(path, &st) == 0) {
        rc = fsops_rmdir(&shell_fs_io, path);
        if (rc != 0) {
            print_fs_err("rmdir", rc);
            return;
        }
        print_fs_ok("rmdir", args[0]);
        return;
    }
    rc = ramfs_rmdir(path);
    if (rc != RAMFS_OK) print_ramfs_err("rmdir", rc);
}

static void cmd_rm(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t st;
    int rc;
    if (arg_count == 0) {
        print_error("rm: fichier manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    if (sys_stat(path, &st) == 0) {
        rc = fsops_rm(&shell_fs_io, path);
        if (rc != 0) {
            print_fs_err("rm", rc);
            return;
        }
        print_fs_ok("rm", args[0]);
        return;
    }
    rc = ramfs_rm(path);
    if (rc != RAMFS_OK) print_ramfs_err("rm", rc);
}

static void cmd_cp(shell_context_t* ctx, char args[][128], int arg_count) {
    char src[RAMFS_PATH_MAX];
    char dst[RAMFS_PATH_MAX];
    char fin[RAMFS_PATH_MAX];
    os_dirent_t st;
    int rc;
    if (arg_count < 2) {
        print_error("cp: usage cp <src> <dest>");
        return;
    }
    resolve_arg(ctx, args[0], src);
    resolve_arg(ctx, args[1], dst);
    if (sys_stat(src, &st) == 0) {
        rc = fsops_cp(&shell_fs_io, src, dst, fin, RAMFS_PATH_MAX);
        if (rc != 0) {
            print_fs_err("cp", rc);
            return;
        }
        print_fs_ok("cp", fsops_basename(fin));
        return;
    }
    rc = ramfs_cp(src, dst);
    if (rc != RAMFS_OK) print_ramfs_err("cp", rc);
}

static void cmd_mv(shell_context_t* ctx, char args[][128], int arg_count) {
    char src[RAMFS_PATH_MAX];
    char dst[RAMFS_PATH_MAX];
    char fin[RAMFS_PATH_MAX];
    os_dirent_t st;
    int rc;
    if (arg_count < 2) {
        print_error("mv: usage mv <src> <dest>");
        return;
    }
    resolve_arg(ctx, args[0], src);
    resolve_arg(ctx, args[1], dst);
    if (sys_stat(src, &st) == 0) {
        rc = fsops_mv(&shell_fs_io, src, dst, fin, RAMFS_PATH_MAX);
        if (rc != 0) {
            print_fs_err("mv", rc);
            return;
        }
        print_fs_ok("mv", fsops_basename(fin));
        return;
    }
    rc = ramfs_mv(src, dst);
    if (rc != RAMFS_OK) print_ramfs_err("mv", rc);
}

static void cmd_kill(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    (void)ctx;
    if (arg_count == 0) {
        print_error("kill: pid manquant");
        return;
    }
    pid = parse_int(args[0]);
    rc = sys_kill_pid(pid);
    if (rc == -2) print_error("kill: processus protege (kernel)");
    else if (rc == -3) print_error("kill: impossible de tuer le shell courant (exit)");
    else if (rc != 0) print_error("kill: pid introuvable");
    else {
        print_string("Processus ");
        print_int(pid);
        print_string(" termine\n");
    }
}

static void cmd_spawn(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    (void)ctx;
    if (arg_count == 0) {
        print_error("spawn: programme manquant");
        return;
    }
    /* The kernel already started networker when a NIC is present. A second
     * task would fail to register net-driver. Report the live PID. */
    if (strcmp(args[0], "networker") == 0) {
        int live = sys_service_lookup("net-driver");
        if (live > 0) {
            print_string("spawn ok pid ");
            print_int(live);
            print_string(" networker\n");
            return;
        }
    }
    /* Lot 157: the program gets its words as argv (kernel/exec_args.c) */
    {
        static char* sargv[18];
        int sargc = shell_spawn_argv(args[0], &args[1], arg_count - 1, sargv, 18);
        if (sargc < 0) {
            print_error("spawn: arguments trop longs (16 mots, 1024 octets)");
            return;
        }
        pid = spawn(args[0], sargv);
        if (pid < 0 && pid != OS_TASK_CHILD_LIMIT) {
            static char alt0[80];
            int i = 0;
            alt0[0] = 'b'; alt0[1] = 'i'; alt0[2] = 'n'; alt0[3] = '/';
            while (args[0][i] && i < 70) { alt0[4 + i] = args[0][i]; i++; }
            alt0[4 + i] = 0;
            pid = spawn(alt0, sargv);
        }
    }
    if (pid == OS_TASK_CHILD_LIMIT) {
        print_error("spawn: capacité de quatre enfants atteinte");
        return;
    }
    if (pid < 0) {
        print_error("spawn: programme introuvable");
        return;
    }
    print_string("spawn ok pid ");
    print_int(pid);
    print_string(" ");
    print_string(args[0]);
    print_string("\n");
}

static void cmd_ipc_send(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t payload;
    int pid;
    int rc;
    uint32_t i = 0U;
    if (arg_count != 2) {
        print_error("Usage: ipc-send <pid> <texte_sans_espace>");
        return;
    }
    pid = parse_int(args[0]);
    if (pid <= 0) {
        print_error("ipc-send: pid invalide");
        return;
    }
    payload.type = 0U;
    payload.request_id = 0U;
    while (args[1][i] != '\0' && i < OS_IPC_MAX_DATA) {
        payload.data[i] = (uint8_t)args[1][i];
        i++;
    }
    if (args[1][i] != '\0') {
        print_error("ipc-send: texte trop long");
        return;
    }
    payload.size = i;
    while (i < OS_IPC_MAX_DATA) payload.data[i++] = 0U;
    rc = sys_ipc_send(pid, &payload);
    ctx->last_rc = rc;
    if (rc == OS_IPC_SERVICE_FULL) print_error("ipc-send: capacite du service atteinte");
    else if (rc == OS_IPC_FULL) print_error("ipc-send: boite aux lettres pleine");
    else if (rc == OS_IPC_BAD_TARGET) print_error("ipc-send: cible utilisateur introuvable");
    else if (rc != 0) print_error("ipc-send: message invalide");
    else {
        print_string("ipc-send ok ");
        print_int(pid);
        print_string(" ");
        print_int((int)payload.size);
        print_string("\n");
    }
}

static void cmd_ipc_recv(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_message_t message;
    os_service_event_t event;
    os_task_event_t task_event;
    os_task_supervision_event_t supervision_event;
    int rc;
    uint32_t i;
    (void)args;
    (void)arg_count;
    rc = os_ipc_deferred_take(&ipc_deferred, &message);
    if (rc == OS_IPC_EMPTY) rc = sys_ipc_receive(&message);
    ctx->last_rc = rc;
    if (rc == OS_IPC_EMPTY) {
        print_string("ipc-recv empty\n");
        return;
    }
    if (rc != 0) {
        print_error("ipc-recv: erreur");
        return;
    }
    if (os_service_parse_event(&message, &event) == 0) {
        print_string("service-event ");
        print_string(event.name);
        print_string(" old ");
        print_int(event.old_owner_pid);
        print_string(" new ");
        print_int(event.new_owner_pid);
        print_string(" reason ");
        print_int((int)event.reason);
        print_string("\n");
        return;
    }
    if (os_task_parse_event(&message, &task_event) == 0) {
        print_string("task-event child ");
        print_int(task_event.child_pid);
        print_string(" reason ");
        print_string(task_event.reason == OS_TASK_EVENT_EXITED ? "exited" : "killed");
        print_string("\n");
        return;
    }
    if (os_task_parse_supervision_event(&message, &supervision_event) == 0) {
        print_string("task-supervision-event ");
        print_uint(supervision_event.sequence);
        print_string(" ");
        print_string(supervision_action_name(supervision_event.action));
        print_string(" ");
        print_int(supervision_event.child_pid);
        print_string(" ");
        print_int(supervision_event.related_pid);
        print_string(" ");
        print_uint(supervision_event.detail);
        print_string(" ");
        print_uint(supervision_event.ticks);
        print_string("\n");
        return;
    }
    print_string("ipc-recv from ");
    print_int(message.sender_pid);
    print_string(" type ");
    print_int((int)message.type);
    print_string(" data ");
    for (i = 0U; i < message.size; i++) putc((char)message.data[i]);
    print_string("\n");
}

static void cmd_service_publish(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    if (arg_count != 1) {
        print_error("Usage: service-publish <nom>");
        return;
    }
    rc = sys_service_register(args[0]);
    ctx->last_rc = rc;
    if (rc == 0) {
        print_string("service-publish ok ");
        print_string(args[0]);
        print_string("\n");
    } else if (rc == OS_SERVICE_TAKEN) {
        print_error("service-publish: nom deja reserve");
    } else {
        print_error("service-publish: nom invalide ou registre plein");
    }
}

static void cmd_service_grant(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    int rc;
    if (arg_count != 2) {
        print_error("Usage: service-grant <nom> <pid>");
        return;
    }
    pid = parse_int(args[1]);
    if (pid <= 0) {
        print_error("service-grant: pid invalide");
        return;
    }
    rc = sys_service_grant(args[0], pid);
    ctx->last_rc = rc;
    if (rc == 0) {
        print_string("service-grant ok ");
        print_string(args[0]);
        print_string(" ");
        print_int(pid);
        print_string("\n");
    } else if (rc == OS_SERVICE_NOT_OWNER) {
        print_error("service-grant: nom non detenue par ce shell");
    } else if (rc == OS_SERVICE_BAD_GRANTEE) {
        print_error("service-grant: beneficiaire utilisateur introuvable");
    } else {
        print_error("service-grant: nom invalide ou indisponible");
    }
}

static void cmd_service_find(shell_context_t* ctx, char args[][128], int arg_count) {
    int pid;
    if (arg_count != 1) {
        print_error("Usage: service-find <nom>");
        return;
    }
    pid = sys_service_lookup(args[0]);
    ctx->last_rc = pid < 0 ? pid : 0;
    if (pid > 0) {
        print_string("service-find ok ");
        print_string(args[0]);
        print_string(" ");
        print_int(pid);
        print_string("\n");
    } else {
        print_error("service-find: service indisponible");
    }
}

static void cmd_service_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_service_status_t status;
    int rc;
    if (arg_count != 1) {
        print_error("Usage: service-status <nom>");
        return;
    }
    rc = sys_service_status(args[0], &status);
    ctx->last_rc = rc;
    if (rc == 0) {
        print_string("service-status ok ");
        print_string(args[0]);
        print_string(" pid ");
        print_int(status.owner_pid);
        print_string(" queued ");
        print_int((int)status.queued_messages);
        print_string(" client-capacity ");
        print_int((int)status.client_capacity);
        print_string(" endpoint-capacity ");
        print_int((int)status.endpoint_capacity);
        print_string("\n");
    } else if (rc == OS_SERVICE_NOT_FOUND) {
        print_error("service-status: service indisponible");
    } else {
        print_error("service-status: requete invalide");
    }
}

static void cmd_cap_token(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t token = 0U;
    int rc;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: cap-token");
        return;
    }
    rc = sys_service_backend_token("vfs", &token);
    ctx->last_rc = rc;
    if (rc != 0 || token == 0U) {
        print_error("cap-token: jeton absent");
        return;
    }
    print_string("cap-token ok ");
    print_int((int)token);
    print_string("\n");
}

static void cmd_id_key(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t key = 0U;
    int rc;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: id-key");
        return;
    }
    rc = sys_task_identity_key_read(&key);
    ctx->last_rc = rc;
    if (rc != 0 || key == 0U) {
        print_error("id-key: cle absente");
        return;
    }
    print_string("id-key ok ");
    print_int((int)key);
    print_string("\n");
}

static void cmd_spill_drops(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_spill_drops_t drops;
    int rc;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: spill-drops");
        return;
    }
    drops.service = 0U;
    drops.supervision = 0U;
    rc = sys_ipc_spill_drops(&drops);
    ctx->last_rc = rc;
    if (rc != 0) {
        print_error("spill-drops: lecture impossible");
        return;
    }
    print_string("spill-drops ok service ");
    print_int((int)drops.service);
    print_string(" supervision ");
    print_int((int)drops.supervision);
    print_string("\n");
}

static void cmd_right_token(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t token = 0U;
    int rc;
    if (arg_count != 1) {
        print_error("Usage: right-token <nom>");
        return;
    }
    rc = sys_service_right_token(args[0], &token);
    ctx->last_rc = rc;
    if (rc != 0 || token == 0U) {
        print_error("right-token: droit absent");
        return;
    }
    print_string("right-token ok ");
    print_string(args[0]);
    print_string(" ");
    print_int((int)token);
    print_string("\n");
}

static void cmd_service_event_pull(shell_context_t* ctx, char args[][128], int arg_count) {
    os_service_event_pull_t event;
    int rc;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: service-event-pull");
        return;
    }
    rc = sys_service_event_pull(&event);
    ctx->last_rc = rc;
    if (rc != 0) {
        print_error("service-event-pull: aucun evenement");
        return;
    }
    print_string("service-event-pull ok ");
    print_string(event.name);
    print_string(" ");
    print_int(event.old_pid);
    print_string(" ");
    print_int(event.new_pid);
    print_string(" ");
    print_int((int)event.reason);
    print_string(" ");
    print_int((int)event.sequence);
    print_string("\n");
}

static void cmd_mount_journal_add(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t source;
    int rc;
    if (arg_count != 2) {
        print_error("Usage: mount-journal-add <prefixe/> <initrd|overlay|fat16|fat32>");
        return;
    }
    if (strcmp(args[1], "initrd") == 0) source = OS_SERVICE_BACKEND_SOURCE_INITRD;
    else if (strcmp(args[1], "overlay") == 0) source = OS_SERVICE_BACKEND_SOURCE_OVERLAY;
    else if (strcmp(args[1], "fat16") == 0) source = OS_SERVICE_BACKEND_SOURCE_FAT16;
    else if (strcmp(args[1], "fat32") == 0) source = OS_SERVICE_BACKEND_SOURCE_FAT32;
    else {
        print_error("mount-journal-add: source invalide");
        ctx->last_rc = OS_SERVICE_BAD_NAME;
        return;
    }
    rc = sys_mount_journal(1U, (uint32_t)args[0], source);
    ctx->last_rc = rc;
    if (rc != 0) {
        print_error("mount-journal-add: montage refuse");
        return;
    }
    print_string("mount-journal-add ok ");
    print_string(args[0]);
    print_string("\n");
}

static void cmd_mount_journal(shell_context_t* ctx, char args[][128], int arg_count) {
    char line[256];
    int rc;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: mount-journal");
        return;
    }
    line[0] = '\0';
    rc = sys_mount_journal(2U, (uint32_t)line, sizeof(line));
    ctx->last_rc = rc;
    if (rc != 0) {
        print_error("mount-journal: lecture refusee");
        return;
    }
    print_string("mount-journal ok ");
    print_string(line);
    print_string("\n");
}

static void cmd_service_watch(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    if (arg_count != 1) {
        print_error("Usage: service-watch <nom>");
        return;
    }
    rc = sys_service_notify(args[0]);
    ctx->last_rc = rc;
    if (rc == 0) {
        print_string("service-watch ok ");
        print_string(args[0]);
        print_string("\n");
    } else if (rc == OS_SERVICE_WATCH_FULL) {
        print_error("service-watch: limite d'abonnements atteinte");
    } else {
        print_error("service-watch: nom invalide");
    }
}

static void cmd_vfs_backend_probe(shell_context_t* ctx, char args[][128], int arg_count) {
    char data[OS_VFS_READ_MAX];
    int rc;
    if (arg_count != 1) {
        print_error("Usage: vfs-backend-probe <fichier>");
        return;
    }
    rc = sys_vfs_backend_read(args[0], data, OS_VFS_READ_MAX);
    ctx->last_rc = rc;
    if (rc == OS_VFS_BACKEND_DENIED) {
        print_string("vfs-backend-probe denied\n");
    } else {
        print_error("vfs-backend-probe: acces inattendu ou erreur backend");
    }
}

static void cmd_vfs_backend_write_probe(shell_context_t* ctx, char args[][128], int arg_count) {
    uint32_t size = 0U;
    int rc;
    if (arg_count != 2) {
        print_error("Usage: vfs-backend-write-probe <fichier> <texte>");
        return;
    }
    while (args[1][size] != '\0') size++;
    rc = sys_vfs_backend_write(args[0], args[1], size);
    ctx->last_rc = rc;
    if (rc == OS_VFS_BACKEND_DENIED) {
        print_string("vfs-backend-write-probe denied\n");
    } else if (rc == 0) {
        print_string("vfs-backend-write-probe unexpectedly allowed\n");
    } else {
        print_error("vfs-backend-write-probe: erreur backend");
    }
}

static void cmd_vfs_backend_remove_probe(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    if (arg_count != 1) {
        print_error("Usage: vfs-backend-remove-probe <fichier>");
        return;
    }
    rc = sys_vfs_overlay_unlink(args[0]);
    ctx->last_rc = rc;
    if (rc == OS_VFS_BACKEND_DENIED) {
        print_string("vfs-backend-remove-probe denied\n");
    } else if (rc == 0) {
        print_string("vfs-backend-remove-probe unexpectedly allowed\n");
    } else {
        print_error("vfs-backend-remove-probe: erreur backend");
    }
}

static void cmd_vfs_backend_rename_probe(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    if (arg_count != 2) {
        print_error("Usage: vfs-backend-rename-probe <src> <dst>");
        return;
    }
    rc = sys_vfs_overlay_rename(args[0], args[1]);
    ctx->last_rc = rc;
    if (rc == OS_VFS_BACKEND_DENIED) {
        print_string("vfs-backend-rename-probe denied\n");
    } else if (rc == 0) {
        print_string("vfs-backend-rename-probe unexpectedly allowed\n");
    } else {
        print_error("vfs-backend-rename-probe: erreur backend");
    }
}

static void cmd_vfs_grant(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    int pid;
    int target_pid;
    int rc;
    if (arg_count != 1) {
        print_error("Usage: vfs-grant <pid>");
        return;
    }
    target_pid = parse_int(args[0]);
    if (target_pid <= 0) {
        print_error("vfs-grant: pid invalide");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-grant: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    rc = os_vfs_make_grant_request(&request, target_pid);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    ctx->last_rc = rc;
    if (rc == 0) {
        print_string("vfs-grant sent ");
        print_int(target_pid);
        print_string(" via ");
        print_int(pid);
        print_string("\n");
    } else {
        print_error("vfs-grant: demande refusee");
    }
}

static void cmd_vfs_backend_grant(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, target_pid, rc, status; uint32_t request_id;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) { print_error("Usage: vfs-backend-grant <pid>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-grant: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_grant_request(&request, target_pid, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-grant: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_GRANT_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_grant_reply(&message, &status, request_id);

    if (rc != 0 || status != 0) { print_error("vfs-backend-grant: delegation refusee"); ctx->last_rc = rc != 0 ? rc : status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-grant ok request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_grant_read(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, target_pid, rc, status; uint32_t request_id;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) { print_error("Usage: vfs-backend-grant-read <pid>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-grant-read: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_grant_scoped_request(&request, target_pid, OS_VFS_BACKEND_RIGHT_READ, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-grant-read: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_GRANT_SCOPED_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_grant_scoped_reply(&message, &status, request_id);

    if (rc != 0 || status != 0) { print_error("vfs-backend-grant-read: delegation refusee"); ctx->last_rc = rc != 0 ? rc : status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-grant-read ok request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_grant_mutate(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, target_pid, rc, status; uint32_t request_id;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) { print_error("Usage: vfs-backend-grant-mutate <pid>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-grant-mutate: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_grant_scoped_request(&request, target_pid, OS_VFS_BACKEND_RIGHT_MUTATE, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-grant-mutate: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_GRANT_SCOPED_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_grant_scoped_reply(&message, &status, request_id);

    if (rc != 0 || status != 0) { print_error("vfs-backend-grant-mutate: delegation refusee"); ctx->last_rc = rc != 0 ? rc : status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-grant-mutate ok request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_revoke(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, target_pid, rc, status; uint32_t request_id;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) { print_error("Usage: vfs-backend-revoke <pid>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-revoke: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_revoke_request(&request, target_pid, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-revoke: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_REVOKE_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_revoke_reply(&message, &status, request_id);

    if (rc != 0 || status != 0) { print_error("vfs-backend-revoke: revocation refusee"); ctx->last_rc = rc != 0 ? rc : status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-revoke ok request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, target_pid, rc, status; uint32_t request_id, rights;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) { print_error("Usage: vfs-backend-status <pid>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-status: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_status_request(&request, target_pid, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-status: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_STATUS_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_status_reply(&message, &status, &rights, request_id);

    if (rc != 0 || status != 0) { print_error("vfs-backend-status: capacite absente ou refusee"); ctx->last_rc = rc != 0 ? rc : status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-status ok rights ");
    if (rights == OS_VFS_BACKEND_RIGHT_READ) print_string("read");
    else if (rights == OS_VFS_BACKEND_RIGHT_MUTATE) print_string("mutate");
    else if (rights == OS_VFS_BACKEND_RIGHT_ALL) print_string("full");
    else { print_error("vfs-backend-status: masque invalide"); ctx->last_rc = OS_VFS_STATUS_INVALID; return; }
    print_string(" request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_scope(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_backend_scope_reply_t reply;
    int pid;
    int rc;
    int target_pid;
    uint32_t request_id;
    uint32_t emitted = 0U;
    if (arg_count != 1 || (target_pid = parse_int(args[0])) <= 0) {
        print_error("Usage: vfs-backend-scope <pid>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-scope: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_backend_scope_request(&request, target_pid, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-scope: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_SCOPE_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_scope_reply(&message, &reply, request_id);
    if (rc != 0 || reply.status != 0) {
        print_error("vfs-backend-scope: capacite absente ou refusee");
        ctx->last_rc = rc != 0 ? rc : reply.status;
        return;
    }
    ctx->last_rc = 0;
    print_string("vfs-backend-scope ok rights ");
    if (reply.rights == OS_VFS_BACKEND_RIGHT_READ) print_string("read");
    else if (reply.rights == OS_VFS_BACKEND_RIGHT_MUTATE) print_string("mutate");
    else if (reply.rights == OS_VFS_BACKEND_RIGHT_ALL) print_string("full");
    else { print_error("vfs-backend-scope: masque droits invalide"); ctx->last_rc = OS_VFS_STATUS_INVALID; return; }
    print_string(" sources ");
    if (reply.sources & OS_SERVICE_BACKEND_SOURCE_INITRD) {
        print_string("initrd"); emitted = 1U;
    }
    if (reply.sources & OS_SERVICE_BACKEND_SOURCE_OVERLAY) {
        if (emitted) print_string(","); print_string("overlay"); emitted = 1U;
    }
    if (reply.sources & OS_SERVICE_BACKEND_SOURCE_FAT16) {
        if (emitted) print_string(","); print_string("fat16"); emitted = 1U;
    }
    if (reply.sources & OS_SERVICE_BACKEND_SOURCE_FAT32) {
        if (emitted) print_string(","); print_string("fat32");
    }
    print_string(" request "); print_int((int)request_id); print_string("\n");
}

static void cmd_vfs_backend_list(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message; os_vfs_backend_list_reply_t reply;
    int pid, rc; uint32_t request_id, i;
    if (arg_count != 0) { print_error("Usage: vfs-backend-list"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-list: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_list_request(&request, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-list: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_LIST_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_list_reply(&message, &reply, request_id);

    if (rc != 0 || reply.status != 0) { print_error("vfs-backend-list: consultation refusee"); ctx->last_rc = rc != 0 ? rc : reply.status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-list ok count "); print_int((int)reply.count); print_string(" request "); print_int((int)request_id); print_string("\n");
    for (i = 0U; i < reply.count; i++) {
        print_string("vfs-backend-list pid "); print_int(reply.entries[i].pid); print_string(" rights ");
        if (reply.entries[i].rights == OS_VFS_BACKEND_RIGHT_READ) print_string("read");
        else if (reply.entries[i].rights == OS_VFS_BACKEND_RIGHT_MUTATE) print_string("mutate");
        else if (reply.entries[i].rights == OS_VFS_BACKEND_RIGHT_ALL) print_string("full");
        else { print_error("vfs-backend-list: masque invalide"); ctx->last_rc = OS_VFS_STATUS_INVALID; return; }
        print_string("\n");
    }
}

static void cmd_vfs_backend_observe(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message; os_vfs_backend_observe_reply_t reply;
    int pid, rc, expected; uint32_t request_id;
    if (arg_count != 1 || (expected = parse_int(args[0])) < 0) { print_error("Usage: vfs-backend-observe <generation>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-backend-observe: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_backend_observe_request(&request, (uint32_t)expected, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-backend-observe: demande refusee"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_BACKEND_OBSERVE_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_backend_observe_reply(&message, &reply, request_id);

    if (rc != 0) { print_error("vfs-backend-observe: reponse invalide"); ctx->last_rc = rc; return; }
    if (reply.status == OS_SERVICE_STALE) { ctx->last_rc = reply.status; print_string("vfs-backend-observe stale generation "); print_int((int)reply.generation); print_string("\n"); return; }
    if (reply.status != 0) { print_error("vfs-backend-observe: consultation refusee"); ctx->last_rc = reply.status; return; }
    ctx->last_rc = 0; print_string("vfs-backend-observe ok generation "); print_int((int)reply.generation); print_string(" count "); print_int((int)reply.count); print_string("\n");
}

static void cmd_vfs_write(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_write_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    uint32_t size = 0U;
    if (arg_count != 2) {
        print_error("Usage: vfs-write <chemin> <texte>");
        return;
    }
    while (args[1][size] != '\0') size++;
    if (size > OS_VFS_WRITE_MAX) {
        print_error("vfs-write: texte trop long");
        ctx->last_rc = OS_VFS_STATUS_INVALID;
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-write: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_write_request(&request, args[0], (const uint8_t*)args[1],
                                   size, request_id);
    if (rc != 0) {
        print_error("vfs-write: chemin invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-write: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_WRITE_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_write_reply(&message, &reply, request_id);

    if (rc != 0) {
        print_error("vfs-write: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-write: chemin hors montage ecriture");
        } else {
            print_error("vfs-write: ecriture refusee");
        }
        return;
    }
    print_string("vfs-write ok request ");
    print_int((int)request_id);
    print_string("\n");
}

static void cmd_vfs_remove(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_remove_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    if (arg_count != 1) {
        print_error("Usage: vfs-remove <chemin>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-remove: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_remove_request(&request, args[0], request_id);
    if (rc != 0) {
        print_error("vfs-remove: chemin invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-remove: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_REMOVE_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_remove_reply(&message, &reply, request_id);

    if (rc != 0) {
        print_error("vfs-remove: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-remove: chemin hors montage ecriture");
        } else {
            print_error("vfs-remove: suppression refusee ou fichier absent");
        }
        return;
    }
    print_string("vfs-remove ok request ");
    print_int((int)request_id);
    print_string("\n");
}

static void cmd_vfs_rename(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_rename_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    if (arg_count != 2) {
        print_error("Usage: vfs-rename <src> <dst>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-rename: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_rename_request(&request, args[0], args[1], request_id);
    if (rc != 0) {
        print_error("vfs-rename: chemin invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-rename: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_RENAME_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_rename_reply(&message, &reply, request_id);

    if (rc != 0) {
        print_error("vfs-rename: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-rename: chemins hors montage ecriture");
        } else {
            print_error("vfs-rename: renommage refuse ou fichier absent");
        }
        return;
    }
    print_string("vfs-rename ok request ");
    print_int((int)request_id);
    print_string("\n");
}

static int wait_vfs_mount_reply(int expected_sender, uint32_t type, uint32_t request_id,
                                os_vfs_mount_reply_t* reply) {
    os_ipc_message_t message;
    int rc = wait_ipc_reply(expected_sender, type, request_id, &message);
    if (rc != 0) return rc;
    return os_vfs_parse_mount_reply(&message, type, reply, request_id);
}

static void cmd_vfs_mount_add(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_vfs_mount_reply_t reply;
    uint32_t source;
    uint32_t request_id;
    int pid;
    int rc;
    if (arg_count != 2) {
        print_error("Usage: vfs-mount-add <prefixe/> <initrd|overlay|fat16|fat32>");
        return;
    }
    if (strcmp(args[1], "initrd") == 0) source = OS_VFS_MOUNT_SOURCE_INITRD;
    else if (strcmp(args[1], "overlay") == 0) source = OS_VFS_MOUNT_SOURCE_OVERLAY;
    else if (strcmp(args[1], "fat16") == 0) source = OS_VFS_MOUNT_SOURCE_FAT16;
    else if (strcmp(args[1], "fat32") == 0) source = OS_VFS_MOUNT_SOURCE_FAT32;
    else {
        print_error("vfs-mount-add: source invalide");
        ctx->last_rc = OS_VFS_STATUS_INVALID;
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-mount-add: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_mount_add_request(&request, args[0], source, request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-mount-add: prefixe invalide ou service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_vfs_mount_reply(pid, OS_IPC_VFS_MOUNT_ADD_REPLY, request_id, &reply);
    if (rc != 0) {
        print_error("vfs-mount-add: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_MOUNT_FULL) print_error("vfs-mount-add: table de montages pleine");
        else if (reply.status == OS_VFS_STATUS_MOUNT_EXISTS) print_error("vfs-mount-add: montage deja present");
        else print_error("vfs-mount-add: montage refuse");
        return;
    }
    print_string("vfs-mount-add ok request ");
    print_int((int)request_id);
    print_string("\n");
}

static void cmd_vfs_mount_remove(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_vfs_mount_reply_t reply;
    uint32_t request_id;
    int pid;
    int rc;
    if (arg_count != 1) {
        print_error("Usage: vfs-mount-remove <prefixe/>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-mount-remove: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_mount_remove_request(&request, args[0], request_id);
    if (rc == 0) rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-mount-remove: prefixe invalide ou service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_vfs_mount_reply(pid, OS_IPC_VFS_MOUNT_REMOVE_REPLY, request_id, &reply);
    if (rc != 0) {
        print_error("vfs-mount-remove: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) print_error("vfs-mount-remove: montage absent");
        else print_error("vfs-mount-remove: montage protege ou refuse");
        return;
    }
    print_string("vfs-mount-remove ok request ");
    print_int((int)request_id);
    print_string("\n");
}

static void cmd_vfs_read(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_read_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    uint32_t i;
    if (arg_count != 1) {
        print_error("Usage: vfs-read <chemin>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-read: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_read_request(&request, args[0], request_id);
    if (rc != 0) {
        print_error("vfs-read: chemin invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-read: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_vfs_read_reply(pid, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_read_reply(&message, &reply, request_id);
    if (rc != 0) {
        print_error("vfs-read: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-read: chemin hors montage");
        } else {
            print_error("vfs-read: lecture refusee ou fichier absent");
        }
        return;
    }
    print_string("vfs-read ok ");
    print_int((int)reply.size);
    print_string(" request ");
    print_int((int)request_id);
    print_string(" data ");
    for (i = 0U; i < reply.size; i++) putc((char)reply.data[i]);
    if (reply.size == 0U || reply.data[reply.size - 1U] != '\n') print_string("\n");
}

static void cmd_vfs_mkdir(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, rc, status; uint32_t request_id;
    if (arg_count != 1) { print_error("Usage: vfs-mkdir <chemin>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-mkdir: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_mkdir_request(&request, args[0], request_id);
    if (rc != 0) { print_error("vfs-mkdir: chemin invalide ou trop long"); ctx->last_rc = rc; return; }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-mkdir: service indisponible"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_MKDIR_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_mkdir_reply(&message, &status, request_id);

    if (rc != 0) { print_error("vfs-mkdir: reponse VFS absente ou invalide"); ctx->last_rc = rc; return; }
    ctx->last_rc = status;
    if (status == OS_VFS_STATUS_OK) { print_string("vfs-mkdir ok request "); print_int((int)request_id); print_string("\n"); }
    else if (status == OS_VFS_STATUS_NOT_MOUNTED) print_error("vfs-mkdir: chemin hors montage overlay");
    else print_error("vfs-mkdir: creation refusee");
}

static void cmd_vfs_rmdir(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message;
    int pid, rc, status; uint32_t request_id;
    if (arg_count != 1) { print_error("Usage: vfs-rmdir <chemin>"); return; }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-rmdir: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id(); rc = os_vfs_make_rmdir_request(&request, args[0], request_id);
    if (rc != 0) { print_error("vfs-rmdir: chemin invalide ou trop long"); ctx->last_rc = rc; return; }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-rmdir: service indisponible"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_RMDIR_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_rmdir_reply(&message, &status, request_id);

    if (rc != 0) { print_error("vfs-rmdir: reponse VFS absente ou invalide"); ctx->last_rc = rc; return; }
    ctx->last_rc = status;
    if (status == OS_VFS_STATUS_OK) { print_string("vfs-rmdir ok request "); print_int((int)request_id); print_string("\n"); }
    else if (status == OS_VFS_STATUS_NOT_MOUNTED) print_error("vfs-rmdir: chemin hors montage overlay");
    else if (status == OS_VFS_STATUS_NOT_EMPTY) print_error("vfs-rmdir: repertoire non vide");
    else print_error("vfs-rmdir: suppression refusee ou repertoire absent");
}

static void cmd_vfs_list(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_list_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    uint32_t i;
    if (arg_count != 1) {
        print_error("Usage: vfs-list <repertoire/>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-list: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_list_request(&request, args[0], request_id);
    if (rc != 0) {
        print_error("vfs-list: repertoire invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-list: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_LIST_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_list_reply(&message, &reply, request_id);

    if (rc != 0) {
        print_error("vfs-list: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK && reply.status != OS_VFS_STATUS_TRUNCATED) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-list: repertoire hors montage");
        } else {
            print_error("vfs-list: listage refuse");
        }
        return;
    }
    print_string("vfs-list ");
    print_string(reply.status == OS_VFS_STATUS_TRUNCATED ? "partiel" : "ok");
    print_string(" count ");
    print_int((int)reply.count);
    print_string(" request ");
    print_int((int)request_id);
    print_string("\n");
    for (i = 0U; i < OS_VFS_LIST_DATA_MAX && reply.data[i] != 0U; i++) {
        putc((char)reply.data[i]);
    }
    if (i == 0U || reply.data[i - 1U] != '\n') print_string("\n");
}

static void cmd_vfs_list_page(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_list_page_reply_t reply;
    int pid;
    int rc;
    int start;
    uint32_t request_id;
    uint32_t i;
    if (arg_count != 2 || (start = parse_int(args[1])) < 0) {
        print_error("Usage: vfs-list-page <repertoire/> <depart>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-list-page: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_list_page_request(&request, args[0], (uint32_t)start, request_id);
    if (rc != 0) { print_error("vfs-list-page: repertoire ou index invalide"); ctx->last_rc = rc; return; }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-list-page: service indisponible"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply_turns(pid, OS_IPC_VFS_LIST_PAGE_REPLY, request_id, &message,
                              VFS_READ_REPLY_WAIT_TURNS);
    if (rc == 0) rc = os_vfs_parse_list_page_reply(&message, &reply, request_id);

    if (rc != 0) { print_error("vfs-list-page: reponse VFS absente ou invalide"); ctx->last_rc = rc; return; }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK && reply.status != OS_VFS_STATUS_TRUNCATED) {
        print_error(reply.status == OS_VFS_STATUS_NOT_MOUNTED ?
                    "vfs-list-page: repertoire hors montage" : "vfs-list-page: listage refuse");
        return;
    }
    print_string("vfs-list-page ");
    print_string(reply.status == OS_VFS_STATUS_TRUNCATED ? "partiel" : "ok");
    print_string(" count "); print_int((int)reply.count);
    print_string(" next ");
    if (reply.next_start == OS_VFS_LIST_PAGE_END) print_string("end");
    else print_int((int)reply.next_start);
    print_string(" request "); print_int((int)request_id); print_string("\n");
    for (i = 0U; i < OS_VFS_LIST_PAGE_DATA_MAX && reply.data[i] != 0U; i++) putc((char)reply.data[i]);
    if (i == 0U || reply.data[i - 1U] != '\n') print_string("\n");
}

static void cmd_vfs_list_observe(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request; os_ipc_message_t message; os_vfs_list_observe_reply_t reply;
    int pid, rc, start, generation; uint32_t request_id, i;
    if (arg_count != 3 || (start = parse_int(args[1])) < 0 || (generation = parse_int(args[2])) < 0) {
        print_error("Usage: vfs-list-observe <repertoire/> <depart> <generation>"); return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) { print_error("vfs-list-observe: service vfs indisponible"); ctx->last_rc = pid; return; }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_list_observe_request(&request, args[0], (uint32_t)start, (uint32_t)generation, request_id);
    if (rc != 0) { print_error("vfs-list-observe: argument invalide"); ctx->last_rc = rc; return; }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) { print_error("vfs-list-observe: service indisponible"); ctx->last_rc = rc; return; }
    rc = wait_ipc_reply_turns(pid, OS_IPC_VFS_LIST_OBSERVE_REPLY, request_id, &message,
                              VFS_READ_REPLY_WAIT_TURNS);
    if (rc == 0) rc = os_vfs_parse_list_observe_reply(&message, &reply, request_id);

    if (rc != 0) { print_error("vfs-list-observe: reponse VFS absente ou invalide"); ctx->last_rc = rc; return; }
    ctx->last_rc = reply.status;
    if (reply.status == OS_VFS_STATUS_STALE) {
        print_string("vfs-list-observe obsolete generation "); print_int((int)reply.generation); print_string("\n"); return;
    }
    if (reply.status != OS_VFS_STATUS_OK && reply.status != OS_VFS_STATUS_TRUNCATED) {
        print_error("vfs-list-observe: listage refuse"); return;
    }
    print_string("vfs-list-observe "); print_string(reply.status == OS_VFS_STATUS_TRUNCATED ? "partiel" : "ok");
    print_string(" count "); print_int((int)reply.count); print_string(" next ");
    if (reply.next_start == OS_VFS_LIST_PAGE_END) print_string("end"); else print_int((int)reply.next_start);
    print_string(" generation "); print_int((int)reply.generation); print_string(" request "); print_int((int)request_id); print_string("\n");
    for (i = 0U; i < OS_VFS_LIST_OBSERVE_DATA_MAX && reply.data[i] != 0U; i++) putc((char)reply.data[i]);
    if (i == 0U || reply.data[i - 1U] != '\n') print_string("\n");
}

static void cmd_vfs_stat(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t request;
    os_ipc_message_t message;
    os_vfs_stat_reply_t reply;
    int pid;
    int rc;
    uint32_t request_id;
    if (arg_count != 1) {
        print_error("Usage: vfs-stat <chemin>");
        return;
    }
    pid = sys_service_lookup("vfs");
    if (pid <= 0) {
        print_error("vfs-stat: service vfs indisponible");
        ctx->last_rc = pid;
        return;
    }
    request_id = next_vfs_request_id();
    rc = os_vfs_make_stat_request(&request, args[0], request_id);
    if (rc != 0) {
        print_error("vfs-stat: chemin invalide ou trop long");
        ctx->last_rc = rc;
        return;
    }
    rc = sys_ipc_send(pid, &request);
    if (rc != 0) {
        print_error("vfs-stat: service indisponible");
        ctx->last_rc = rc;
        return;
    }
    rc = wait_ipc_reply(pid, OS_IPC_VFS_STAT_REPLY, request_id, &message);
    if (rc == 0) rc = os_vfs_parse_stat_reply(&message, &reply, request_id);

    if (rc != 0) {
        print_error("vfs-stat: reponse VFS absente ou invalide");
        ctx->last_rc = rc;
        return;
    }
    ctx->last_rc = reply.status;
    if (reply.status != OS_VFS_STATUS_OK) {
        if (reply.status == OS_VFS_STATUS_NOT_MOUNTED) {
            print_error("vfs-stat: chemin hors montage");
        } else {
            print_error("vfs-stat: metadonnees refusees ou fichier absent");
        }
        return;
    }
    print_string("vfs-stat ok size ");
    print_int((int)reply.size);
    print_string(" flags ");
    print_string(reply.flags == OS_DIRENT_DIR ? "dir" : "file");
    print_string(" request ");
    print_int((int)request_id);
    print_string("\n");
}

static void cmd_vfs_stats(shell_context_t* ctx, char args[][128], int arg_count) {
    char stats_args[1][128] = { "vfs-stats" };
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: vfs-stats");
        return;
    }
    cmd_vfs_read(ctx, stats_args, 1);
}

static void cmd_yield(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)args;
    (void)arg_count;
    yield();
    print_string("yield ok\n");
    ctx->last_rc = 0;
}

static void cmd_jobs(shell_context_t* ctx, char args[][128], int arg_count) {
    os_proc_t procs[16];
    int n;
    int shown = 0;
    (void)ctx; (void)args; (void)arg_count;
    n = sys_ps(procs, 16);
    print_colored("\n=== Jobs ===\n", COLOR_CYAN);
    for (int i = 0; i < n; i++) {
        if (procs[i].type != OS_TASK_USER) continue;
        print_string("[");
        print_int(procs[i].pid);
        print_string("]  ");
        print_string(proc_state_str(procs[i].state));
        print_string("  ");
        print_string(procs[i].name);
        print_string("\n");
        shown++;
    }
    if (shown == 0) print_string("Aucun job utilisateur.\n");
    print_string("jobs ok ");
    print_int(shown);
    print_string("\n");
}

static void cmd_top(shell_context_t* ctx, char args[][128], int arg_count) {
    os_proc_t procs[16];
    int n;
    (void)args; (void)arg_count;
    n = sys_ps(procs, 16);
    print_colored("\n=== top (noyau) ===\n", COLOR_CYAN);
    print_string("ticks: ");
    print_int((int)sys_ticks());
    print_string("  pid: ");
    print_int(sys_getpid());
    print_string("  tasks: ");
    print_int(n < 0 ? 0 : n);
    print_string("\n");
    print_colored("  PID  STAT  TYPE  COMMAND\n", COLOR_YELLOW);
    for (int i = 0; i < n; i++) {
        print_string("  ");
        print_int(procs[i].pid);
        print_string("    ");
        print_string(proc_state_str(procs[i].state));
        print_string("     ");
        print_string(procs[i].type == OS_TASK_USER ? "user  " : "kern  ");
        print_string(procs[i].name);
        print_string("\n");
    }
    print_string("top ok ");
    print_int(n < 0 ? 0 : n);
    print_string("\n");
}

static void cmd_getpid(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)ctx; (void)args; (void)arg_count;
    print_string("getpid ok ");
    print_int(sys_getpid());
    print_string("\n");
}

/* Tranche 4 slice 3: kernel view of the ATA driver path (SYS_ATA_STATUS). */
/* Tranche 4 test hook: arm a one-shot driver crash in its next FAT write
 * job (root shell only, SYS_ATA_DEBUG). */
static void cmd_ata_debug_crash(shell_context_t* ctx, char args[][128], int arg_count) {
    int rc;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: ata-debug-crash"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_ATA_DEBUG), "b"(OS_ATA_DEBUG_CRASH_FAT_WRITE) : "memory");
    if (rc != 0) { print_error("ata-debug-crash: refuse"); return; }
    print_string("ata-debug-crash ok armed\n");
}

static void cmd_ata_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ata_status_t st;
    int rc;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: ata-status"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_ATA_STATUS), "b"((uint32_t)&st) : "memory");
    if (rc != 0) { print_error("ata-status: indisponible"); return; }
    print_string("ata-status ok driver "); print_int(st.driver_pid);
    print_string(" boot "); print_int(st.boot_driver_pid);
    print_string(" fatrd "); print_uint(st.fat_driver_read_sectors);
    print_string(" fatwr "); print_uint(st.fat_driver_write_sectors);
    print_string(" fatkpio "); print_uint(st.fat_kernel_pio_sectors);
    print_string(" fatkpiolive "); print_uint(st.fat_kernel_pio_live);
    print_string(" jkread "); print_uint(st.journal_kernel_pio_reads);
    print_string(" jinst "); print_uint(st.journal_installs);
    print_string(" aborts "); print_uint(st.fat_rpc_aborts);
    print_string(" flushes "); print_uint(st.flush_done);
    print_string(" kpio "); print_uint(st.kernel_overlay_writes);
    print_string(" resets "); print_uint(st.channel_resets);
    /* Tranche 4 suite: FAT/overlay code served by the driver itself. */
    print_string(" store "); print_uint(st.fs_store_flags);
    print_string(" fsops "); print_uint(st.fs_ops);
    print_string(" fskernel "); print_uint(st.fs_kernel_live);
    print_string(" fsaborts "); print_uint(st.fs_aborts);
    print_string(" fsredo "); print_uint(st.fs_redone);
    print_string(" fsunavail "); print_uint(st.fs_unavailable);
    print_string(" publishes "); print_uint(st.fs_publishes);
    print_string(" handovers "); print_uint(st.fs_handovers);
    print_string(" restores "); print_uint(st.fs_restores);
    print_string(" respawns "); print_uint(st.supervised_respawns);
    print_string(" end\n");
}

/* Tranche 5 slice 2: kernel counters of the net IPC relay. */
static void cmd_net_relay_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_net_relay_status_t st;
    int rc;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: net-relay-status"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_NET_RELAY_STATUS), "b"((uint32_t)&st) : "memory");
    if (rc != 0) { print_error("net-relay-status: indisponible"); return; }
    print_string("net-relay ok worker "); print_int(st.worker_pid);
    print_string(" fwd "); print_uint(st.forwarded);
    print_string(" done "); print_uint(st.completed);
    print_string(" aborted "); print_uint(st.aborted);
    print_string(" timeouts "); print_uint(st.timeouts);
    print_string(" denied "); print_uint(st.denied);
    print_string(" stale "); print_uint(st.stale);
    print_string(" pending "); print_uint(st.pending);
    print_string(" end\n");
    /* Lot 155: relay ring (large sends in, large receives out). */
    print_string("net-relay ring sends "); print_uint(st.ring_sends);
    print_string(" recvs "); print_uint(st.ring_recvs);
    print_string(" in "); print_uint(st.ring_bytes_in);
    print_string(" out "); print_uint(st.ring_bytes_out);
    print_string("\n");
}

/* Lot 4 (US-001): PCI inventory enumerated by the Ring 3 pcidriver. */
static void cmd_lspci(shell_context_t* ctx, char args[][128], int arg_count) {
    static os_pci_record_t records[OS_PCI_MAX_RECORDS];
    os_pci_status_t st;
    int rc, i;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: lspci"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_PCI_SERVICE), "b"(OS_PCI_OP_LIST),
                 "c"((uint32_t)records), "d"(OS_PCI_MAX_RECORDS) : "memory");
    if (rc < 0) { print_string("lspci: inventaire indisponible rc "); print_int(rc); print_string("\n"); return; }
    for (i = 0; i < rc; i++) {
        print_string("  pci "); print_uint(records[i].bus); print_string(":");
        print_uint(records[i].slot); print_string("."); print_uint(records[i].function);
        print_string(" id "); pm_print_hex(((unsigned int)records[i].vendor_id << 16) | records[i].device_id);
        print_string(" classe "); print_uint(records[i].class_code); print_string(".");
        print_uint(records[i].subclass);
        print_string(" bar0 "); pm_print_hex(records[i].bar0); print_string("\n");
    }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_PCI_SERVICE), "b"(OS_PCI_OP_STATUS),
                 "c"((uint32_t)&st) : "memory");
    if (rc != 0) { print_error("lspci: statut indisponible"); return; }
    print_string("lspci ok functions "); print_uint(st.count);
    print_string(" owner "); print_int(st.owner_pid);
    print_string(" publisher "); print_int(st.publisher_pid);
    print_string(" gen "); print_uint(st.generation);
    print_string(" stale "); print_uint(st.stale);
    print_string(" respawns "); print_uint(st.respawns);
    print_string(" ring0denied "); print_uint(st.ring0_denied);
    print_string(" rejected "); print_uint(st.rejected_publish);
    print_string(" end\n");
}

/* Lot 5 (US-001): Ring 3 PS/2 and COM1 driver counters. */
static void cmd_devices(shell_context_t* ctx, char args[][128], int arg_count) {
    os_device_status_t st;
    int rc;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: devices"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_DEVICE_SERVICE), "b"(OS_DEV_OP_STATUS),
                 "c"((uint32_t)&st), "d"(0), "S"(0) : "memory");
    if (rc != 0) { print_string("devices: statut indisponible rc "); print_int(rc); print_string("\n"); return; }
    print_string("devices ok ps2 owner "); print_int(st.ps2_owner);
    print_string(" handed "); print_uint(st.ps2_handed_off);
    print_string(" irqs "); print_uint(st.ps2_irqs);
    print_string(" events "); print_uint(st.ps2_events);
    print_string(" ring0 "); print_uint(st.ps2_ring0_bytes);
    print_string(" stalls "); print_uint(st.ps2_stalls);
    print_string(" respawns "); print_uint(st.ps2_respawns);
    print_string(" serial owner "); print_int(st.serial_owner);
    print_string(" handed "); print_uint(st.serial_handed_off);
    print_string(" ring3 "); print_uint(st.serial_ring3_bytes);
    print_string(" ring0 "); print_uint(st.serial_ring0_bytes);
    print_string(" stalls "); print_uint(st.serial_stalls);
    print_string(" overflows "); print_uint(st.serial_overflows);
    print_string(" rx "); print_uint(st.serial_rx_bytes);
    print_string(" respawns "); print_uint(st.serial_respawns);
    print_string(" mouse packets "); print_uint(st.mouse_packets);
    print_string(" dx "); print_int(st.mouse_dx);
    print_string(" dy "); print_int(st.mouse_dy);
    print_string(" buttons "); print_uint(st.mouse_buttons);
    print_string(" mods "); print_uint(st.kbd_mods);
    print_string(" end\n");
    print_string("devices vga owner "); print_int(st.vga_owner);
    print_string(" handed "); print_uint(st.vga_handed_off);
    print_string(" ring3 "); print_uint(st.vga_ring3_frames);
    print_string(" ring0 "); print_uint(st.vga_ring0_frames);
    print_string(" stalls "); print_uint(st.vga_stalls);
    print_string(" respawns "); print_uint(st.vga_respawns);
    print_string(" end\n");
    print_string("devices usb present "); print_uint(st.usb_present);
    print_string(" owner "); print_int(st.usb_owner);
    print_string(" handed "); print_uint(st.usb_handed_off);
    print_string(" tds "); print_uint(st.usb_tds);
    print_string(" rejected "); print_uint(st.usb_rejected);
    print_string(" reports "); print_uint(st.usb_reports);
    print_string(" stops "); print_uint(st.usb_stops);
    print_string(" respawns "); print_uint(st.usb_respawns);
    print_string(" end\n");
}

/* Lot 44 (US-G17): restart a Ring 3 driver. Only the fixed driver names
 * below (their registered service), never an arbitrary process. The kill
 * goes through SYS_KILL, so the kernel rights apply unchanged (only the root
 * shell may stop a driver). The respawn is the kernel supervisor's own
 * (atadriver, pci/ps2/serial/vga/usb device services); networker has no
 * kernel supervisor, so the shell starts bin/networker again itself. */
static const struct { const char* name; const char* service; } k_drivers[] = {
    { "atadriver", "ata-driver" }, { "networker", "net-driver" },
    { "pcidriver", "pci-driver" }, { "ps2driver", "ps2-driver" },
    { "serialdriver", "serial-driver" }, { "vgadriver", "vga-driver" },
    { "usbdriver", "usb-driver" },
};

static void cmd_driver_restart(shell_context_t* ctx, char args[][128], int arg_count) {
    const char* service = 0;
    int pid, k, now = -1, rc;
    (void)ctx;
    if (arg_count < 1) {
        print_error("Usage: driver-restart <atadriver|networker|pcidriver|ps2driver|serialdriver|vgadriver|usbdriver>");
        return;
    }
    for (k = 0; k < (int)(sizeof(k_drivers) / sizeof(k_drivers[0])); k++) {
        if (strcmp(args[0], k_drivers[k].name) == 0 || strcmp(args[0], k_drivers[k].service) == 0) {
            service = k_drivers[k].service;
            break;
        }
    }
    if (!service) { print_error("driver-restart: pilote inconnu"); return; }
    pid = sys_service_lookup(service);
    if (pid <= 0) { print_error("driver-restart: pilote absent (service non enregistre)"); return; }
    rc = sys_kill_pid(pid);
    if (rc != 0) {
        print_string("driver-restart refused "); print_string(service);
        print_string(" rc "); print_int(rc); print_string("\n");
        return;
    }
    if (strcmp(service, "net-driver") == 0) {
        for (k = 0; k < 50 && sys_service_lookup("net-driver") == pid; k++) yield();
        if (sys_service_lookup("net-driver") <= 0) (void)spawn("bin/networker", 0);
    }
    for (k = 0; k < 400; k++) {
        now = sys_service_lookup(service);
        if (now > 0 && now != pid) break;
        yield();
    }
    print_string("driver-restart ok "); print_string(service);
    print_string(" old "); print_int(pid);
    if (now > 0 && now != pid) { print_string(" new "); print_int(now); print_string("\n"); }
    else print_string(" new pending (respawn supervise a la prochaine utilisation)\n");
}

static void cmd_pci_rescan(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ipc_payload_t payload;
    int target, rc;
    uint32_t i;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: pci-rescan"); return; }
    target = sys_service_lookup("pci-driver");
    if (target <= 0) { print_string("pci-rescan: aucun pcidriver vivant\n"); return; }
    for (i = 0U; i < OS_IPC_MAX_DATA; i++) payload.data[i] = 0U;
    payload.type = 1U; payload.request_id = 0U; payload.size = 6U;
    payload.data[0] = 'r'; payload.data[1] = 'e'; payload.data[2] = 's';
    payload.data[3] = 'c'; payload.data[4] = 'a'; payload.data[5] = 'n';
    rc = sys_ipc_send(target, &payload);
    print_string("pci-rescan sent rc "); print_int(rc); print_string(" to "); print_int(target); print_string("\n");
}

/* Tranche 5 slice 3: kernel counters of the worker-only NE2000 wire path. */
/* Lot 47 (US-G04): interface configuration through the networker. */
static int net_if_call(os_peer_data_request_t* r) {
    int rc;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_PEER_DATA), "b"((uint32_t)r) : "memory");
    return rc;
}
static void cmd_net_if(shell_context_t* ctx, char args[][128], int arg_count) {
    static os_peer_data_request_t r;
    static char out[160];
    const char* av[4];
    int i;
    for (i = 0; i < 4; i++) av[i] = i < arg_count ? args[i] : "";
    ctx->last_rc = net_ifcfg_run(arg_count > 4 ? 5 : arg_count, av, net_if_call, &r, out, (int)sizeof(out));
    print_string(out);
}

static void cmd_net_wire_status(shell_context_t* ctx, char args[][128], int arg_count) {
    os_net_wire_status_t st;
    int rc;
    (void)ctx; (void)args;
    if (arg_count != 0) { print_error("Usage: net-wire-status"); return; }
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_NET_WIRE_STATUS), "b"((uint32_t)&st) : "memory");
    if (rc != 0) { print_error("net-wire-status: indisponible"); return; }
    print_string("net-wire ok worker "); print_int(st.worker_pid);
    print_string(" connects "); print_uint(st.connects);
    print_string(" tx "); print_uint(st.frames_tx);
    print_string(" rx "); print_uint(st.frames_rx);
    print_string(" arp "); print_uint(st.arp_tx);
    print_string(" sends "); print_uint(st.sends);
    print_string(" recvs "); print_uint(st.recvs);
    print_string(" closes "); print_uint(st.closes);
    print_string(" demuxed "); print_uint(st.demuxed);
    print_string(" dropped "); print_uint(st.dropped);
    print_string(" fins "); print_uint(st.peer_fins);
    print_string(" refused "); print_uint(st.refused);
    print_string(" bound "); print_uint(st.bound);
    print_string(" end\n");
}

static void cmd_uptime(shell_context_t* ctx, char args[][128], int arg_count) {
    unsigned int ticks = sys_ticks();
    int sec = (int)(ticks / 100);
    int h, m, s;
    (void)ctx; (void)args; (void)arg_count;
    if (sec < 0) sec = 0;
    h = sec / 3600;
    m = (sec % 3600) / 60;
    s = sec % 60;
    print_string("up ");
    print_int(h);
    print_string(":");
    if (m < 10) putc('0');
    print_int(m);
    print_string(":");
    if (s < 10) putc('0');
    print_int(s);
    print_string("  (PIT ticks: ");
    print_int((int)ticks);
    print_string(")\n");
}

static int sys_rtc_utc(char out[16]) {
    int rc;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_RTC_UTC), "c"(out) : "memory");
    return rc;
}
/* Lot 89: the same clock for the desk (autofill dates) */
int shell_rtc_utc(char out[16]) { return sys_rtc_utc(out); }
/* Lot 154: the time of new gzip, tar and zip archives (shell_arcmeta.c) */
static long shell_arch_clock(void) {
    char utc[16];
    if (sys_rtc_utc(utc) != 0) return 0;
    return sham_epoch_utc14(utc);
}

/* Real wall clock (CMOS RTC through SYS_RTC_UTC); it used to print a fixed
 * date built from the tick counter. */
static void cmd_date(shell_context_t* ctx, char args[][128], int arg_count) {
    char utc[16];
    int rc;
    (void)ctx; (void)args; (void)arg_count;
    rc = sys_rtc_utc(utc);
    if (rc != 0) {
        print_string("date failed ");
        print_int(rc);
        print_string("\n");
        return;
    }
    print_string("date ok ");
    putc(utc[0]); putc(utc[1]); putc(utc[2]); putc(utc[3]); putc('-');
    putc(utc[4]); putc(utc[5]); putc('-'); putc(utc[6]); putc(utc[7]); putc(' ');
    putc(utc[8]); putc(utc[9]); putc(':'); putc(utc[10]); putc(utc[11]); putc(':');
    putc(utc[12]); putc(utc[13]);
    print_string(" UTC\n");
}

/* Regression for the NE2000 TLS flake: read the clock back to back across
 * two second boundaries (the CMOS update window) and count failed reads.
 * The old 3-attempt reader failed about 1 read in 1200 there. */
static void cmd_rtc_check(shell_context_t* ctx, char args[][128], int arg_count) {
    char utc[16];
    char last = 0;
    unsigned int start = sys_ticks();
    unsigned int reads = 0U, fails = 0U, boundaries = 0U;
    (void)ctx; (void)args; (void)arg_count;
    while (boundaries < 3U && sys_ticks() - start < 600U) {
        reads++;
        if (sys_rtc_utc(utc) != 0) { fails++; continue; }
        if (last && utc[13] != last) boundaries++;
        last = utc[13];
    }
    print_string(fails == 0U && boundaries >= 2U ? "rtc-check ok reads " : "rtc-check failed reads ");
    print_uint(reads);
    print_string(" boundaries ");
    print_uint(boundaries);
    print_string(" fail ");
    print_uint(fails);
    print_string("\n");
}

static void cmd_whoami(shell_context_t* ctx, char args[][128], int arg_count) {
    const char* user = get_env_var(ctx, "USER");
    (void)args; (void)arg_count;
    print_string("whoami ok ");
    print_string(user ? user : "root");
    print_string("\n");
}

static void cmd_alias(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        if (ctx->alias_count == 0) {
            print_string("Aucun alias.\n");
            return;
        }
        for (int i = 0; i < ctx->alias_count; i++) {
            print_string("alias ");
            print_string(ctx->aliases[i].alias);
            print_string("='");
            print_string(ctx->aliases[i].command);
            print_string("'\n");
        }
        return;
    }
    {
        char name[64];
        char value[256];
        char* eq = find_char(args[0], '=');
        name[0] = 0;
        value[0] = 0;
        if (eq) {
            int nlen = (int)(eq - args[0]);
            int i;
            if (nlen <= 0 || nlen >= 63) {
                print_error("alias: nom invalide");
                return;
            }
            for (i = 0; i < nlen; i++) name[i] = args[0][i];
            name[nlen] = 0;
            strcpy(value, eq + 1);
            for (int a = 1; a < arg_count; a++) {
                strcat(value, " ");
                strcat(value, args[a]);
            }
        } else if (arg_count >= 2) {
            strcpy(name, args[0]);
            strcpy(value, args[1]);
            for (int a = 2; a < arg_count; a++) {
                strcat(value, " ");
                strcat(value, args[a]);
            }
        } else {
            print_error("alias: usage alias nom=commande");
            return;
        }
        for (int i = 0; i < ctx->alias_count; i++) {
            if (strcmp(ctx->aliases[i].alias, name) == 0) {
                strcpy(ctx->aliases[i].command, value);
                print_string("alias ok ");
                print_string(name);
                print_string("\n");
                return;
            }
        }
        if (ctx->alias_count >= MAX_ENV_VARS) {
            print_error("alias: table pleine");
            return;
        }
        strcpy(ctx->aliases[ctx->alias_count].alias, name);
        strcpy(ctx->aliases[ctx->alias_count].command, value);
        ctx->alias_count++;
        print_string("alias ok ");
        print_string(name);
        print_string("\n");
    }
}

static void cmd_unalias(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        print_error("unalias: nom manquant");
        return;
    }
    for (int i = 0; i < ctx->alias_count; i++) {
        if (strcmp(ctx->aliases[i].alias, args[0]) == 0) {
            for (int j = i; j < ctx->alias_count - 1; j++) {
                ctx->aliases[j] = ctx->aliases[j + 1];
            }
            ctx->alias_count--;
            print_string("unalias ok ");
            print_string(args[0]);
            print_string("\n");
            return;
        }
    }
    print_error("unalias: alias introuvable");
}

static void cmd_export(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        cmd_env(ctx, args, arg_count);
        return;
    }
    {
        char* eq = find_char(args[0], '=');
        if (eq) {
            char name[64];
            int nlen = (int)(eq - args[0]);
            int i;
            if (nlen <= 0 || nlen >= 63) {
                print_error("export: nom invalide");
                return;
            }
            for (i = 0; i < nlen; i++) name[i] = args[0][i];
            name[nlen] = 0;
            set_env_var(ctx, name, eq + 1);
            print_string("export ok ");
            print_string(name);
            print_string("\n");
        } else if (arg_count >= 2) {
            set_env_var(ctx, args[0], args[1]);
            print_string("export ok ");
            print_string(args[0]);
            print_string("\n");
        } else {
            print_error("export: usage export VAR=valeur");
        }
    }
}

static int load_file_lines(shell_context_t* ctx, const char* filearg,
                           char lines[][128], int max_lines) {
    char path[RAMFS_PATH_MAX];
    char kbuf[1024];
    const char* data;
    int size = 0;
    int pos = 0;
    int n = 0;
    int kn;
    resolve_arg(ctx, filearg, path);
    kn = sys_readfile(path, kbuf, (int)sizeof(kbuf));
    if (kn >= 0) {
        data = kbuf;
        size = kn;
    } else {
        data = ramfs_read(path, &size);
        if (!data) return -1;
    }
    while (pos < size && n < max_lines) {
        int len = 0;
        while (pos < size && data[pos] != '\n' && len < 127) {
            lines[n][len++] = data[pos++];
        }
        lines[n][len] = 0;
        if (pos < size && data[pos] == '\n') pos++;
        n++;
    }
    return n;
}

/* UX5: "grep -r MOTIF [REP]" - recursive search over the VFS through
 * fsops_grep (shared with the GUI /search panel). */
static void grep_r_hit(void *ctx, const char *path, int line, const char *text, int len) {
    char b[100];
    int i;
    (void)ctx;
    print_string(path); print_string(":"); print_int(line); print_string(": ");
    for (i = 0; i < len && i < (int)sizeof(b) - 1; i++) b[i] = (text[i] == '\r' || text[i] == '\t') ? ' ' : text[i];
    b[i] = 0;
    print_string(b); print_string("\n");
}

static void cmd_grep_r(shell_context_t* ctx, char args[][128], int arg_count) {
    char dir[RAMFS_PATH_MAX];
    int files = 0, cut = 0, n, total = 0;
    int page = 1, start_hit = 0;
    const char *target_dir = ".";
    if (arg_count < 2) { print_error("grep: usage grep -r <motif> [repertoire] [page]"); return; }
    if (arg_count >= 3) {
        if (args[2][0] >= '0' && args[2][0] <= '9') {
            page = parse_int(args[2]);
        } else {
            target_dir = args[2];
            if (arg_count >= 4 && args[3][0] >= '0' && args[3][0] <= '9') {
                page = parse_int(args[3]);
            }
        }
    }
    if (page < 1) page = 1;
    start_hit = (page - 1) * 64;
    resolve_arg(ctx, target_dir, dir);
    n = fsops_grep_page(&shell_fs_io, dir, args[1], start_hit, 64, grep_r_hit, 0, &total, &files, &cut);
    if (n < 0) { print_error("grep: repertoire introuvable"); return; }
    if (n == 0 && total == 0) print_string("(aucune correspondance)\n");
    else if (n == 0) print_string("(aucune correspondance sur cette page)\n");
    print_string("grep -r hits "); print_int(n);
    print_string(" total "); print_int(total);
    print_string(" page "); print_int(page);
    print_string(" files "); print_int(files);
    print_string(" truncated "); print_int(cut);
    print_string("\n");
}

static void cmd_grep(shell_context_t* ctx, char args[][128], int arg_count) {
    char lines[32][128];
    int n;
    int hits = 0;
    if (arg_count >= 1 && strcmp(args[0], "-r") == 0) { cmd_grep_r(ctx, args, arg_count); return; }
    if (arg_count < 2) {
        print_error("grep: usage grep <motif> <fichier>");
        return;
    }
    n = load_file_lines(ctx, args[1], lines, 32);
    if (n < 0) {
        print_error("grep: fichier introuvable");
        return;
    }
    for (int i = 0; i < n; i++) {
        if (strstr(lines[i], args[0])) {
            print_string(lines[i]);
            print_string("\n");
            hits++;
        }
    }
    if (hits == 0) {
        print_string("(aucune correspondance)\n");
        return;
    }
    print_string("grep hits ");
    print_int(hits);
    print_string("\n");
}

/* Lot 45: image header + full decode check through the shared imgdec
 * module (same code as the desktop viewer). Heap buffers, bounded. */
#define IMG_INFO_FILE_MAX (2 * 1024 * 1024)
#define IMG_INFO_SCRATCH (1024U * 1024U + 4096U)
static void cmd_img_info(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    os_dirent_t st;
    unsigned char *buf, *scratch;
    imgdec_t img;
    int n, rc;
    if (arg_count < 1) { print_error("img-info: usage img-info <fichier>"); ctx->last_rc = 1; return; }
    resolve_arg(ctx, args[0], path);
    if (sys_stat(path, &st) != 0 || st.flags == OS_DIRENT_DIR) { print_error("img-info: fichier introuvable"); ctx->last_rc = 1; return; }
    if ((int)st.size > IMG_INFO_FILE_MAX) { print_error("img-info: fichier trop grand (2 Mio max)"); ctx->last_rc = 1; return; }
    buf = (unsigned char *)umalloc(st.size + 1U);
    scratch = (unsigned char *)umalloc(IMG_INFO_SCRATCH);
    if (!buf || !scratch) { if (buf) ufree(buf); if (scratch) ufree(scratch); print_error("img-info: memoire"); ctx->last_rc = 1; return; }
    n = fsops_read(&shell_fs_io, path, (char *)buf, (int)st.size);
    rc = n < 0 ? IMGDEC_E_TRUNC : imgdec_open(buf, n, scratch, IMG_INFO_SCRATCH, &img);
    print_string("img-info ");
    print_string(rc == IMGDEC_OK ? "ok" : "error");
    print_string(" fmt="); print_string(imgdec_fmt_name(img.fmt));
    print_string(" w="); print_int(img.w);
    print_string(" h="); print_int(img.h);
    print_string(" bpp="); print_int(img.bpp);
    if (img.fmt == IMGDEC_PNG) { print_string(" depth="); print_int(img.depth); print_string(" interlace="); print_int(img.interlace); }
    if (rc == IMGDEC_OK) {
        unsigned char px[3];
        imgdec_pixel(&img, 0, 0, px);
        print_string(" px0="); print_int(px[0]); print_string(","); print_int(px[1]); print_string(","); print_int(px[2]);
    } else { print_string(" reason="); print_string(imgdec_strerror(rc)); }
    print_string("\n");
    ufree(scratch);
    ufree(buf);
    ctx->last_rc = rc == IMGDEC_OK ? 0 : 1;
}

/* Lot 157: grep, head, tail, sort and wc are POSIX (shell_lines.c: 64 KiB,
 * 4096 lines, the usual options, several files, /dev/stdin in pipelines).
 * The historical form typed at the prompt (grep PAT FILE, sort FILE,
 * head/tail [-n N] FILE) keeps its status line after the output ("grep
 * hits N", "sort ok N FILE"...), and wc FILE keeps its historical
 * command, so the scripts that read those lines still work. */
static int g_ln_lines;
static void shell_ln_out(const char *s) {
    int k;
    for (k = 0; s[k]; k++) if (s[k] == '\n') g_ln_lines++;
    print_string(s);
}
static void cmd_wc(shell_context_t* ctx, char args[][128], int arg_count);
static void cmd_grep_r(shell_context_t* ctx, char args[][128], int arg_count);
static void shz_print_err(const char* s);
static void shell_lines_cmd(shell_context_t* ctx, int prog, char args[][128], int arg_count) {
    int hist = !g_pipe_in && !g_pipe_depth && shln_historical(prog, args, arg_count);
    if (prog == SHLN_WC && hist) { cmd_wc(ctx, args, arg_count); ctx->last_rc = 0; return; }
    if (prog == SHLN_GREP && arg_count >= 1 && strcmp(args[0], "-r") == 0) {
        cmd_grep_r(ctx, args, arg_count);
        ctx->last_rc = 0;
        return;
    }
    g_ln_lines = 0;
    ctx->last_rc = shln_run(&shell_fs_io, ctx->current_dir, prog, args, arg_count, shell_ln_out, shz_print_err);
    if (!hist || ctx->last_rc > 1) return;
    if (prog == SHLN_GREP) {
        if (g_ln_lines == 0) { print_string("(aucune correspondance)\n"); return; }
        print_string("grep hits ");
        print_int(g_ln_lines);
        print_string("\n");
        return;
    }
    print_string(prog == SHLN_SORT ? "sort ok " : prog == SHLN_HEAD ? "head ok " : "tail ok ");
    print_int(g_ln_lines);
    print_string(" ");
    print_string(args[arg_count - 1]);
    print_string("\n");
}

static void cmd_wc(shell_context_t* ctx, char args[][128], int arg_count) {
    char path[RAMFS_PATH_MAX];
    char kbuf[1024];
    const char* data;
    int size = 0;
    int lines = 0, words = 0, chars = 0;
    int in_word = 0;
    int kn;
    if (arg_count == 0) {
        print_error("wc: fichier manquant");
        return;
    }
    resolve_arg(ctx, args[0], path);
    kn = sys_readfile(path, kbuf, (int)sizeof(kbuf));
    if (kn >= 0) {
        data = kbuf;
        size = kn;
    } else {
        data = ramfs_read(path, &size);
        if (!data) {
            print_error("wc: fichier introuvable");
            return;
        }
    }
    chars = size;
    for (int i = 0; i < size; i++) {
        char c = data[i];
        if (c == '\n') lines++;
        if (c == ' ' || c == '\t' || c == '\n') in_word = 0;
        else if (!in_word) {
            in_word = 1;
            words++;
        }
    }
    print_string("wc ok ");
    print_int(lines);
    print_string(" ");
    print_int(words);
    print_string(" ");
    print_int(chars);
    print_string(" ");
    print_string(args[0]);
    print_string("\n");
}

/* Lot 153: gzip, gunzip and zcat over the kernel VFS (shell_gzip.c,
 * the DEFLATE codec of the pages' CompressionStream) */
static void shz_print_err(const char* s) { print_error(s); }

static void cmd_gz(shell_context_t* ctx, int prog, char args[][128], int arg_count) {
    ctx->last_rc = shz_run(&shell_fs_io, ctx->current_dir, prog, args, arg_count, print_string, shz_print_err);
}

/* Lot 155: uniq, cut, tr, nl, tac, rev, seq, diff, cmp, sha256sum, crc32,
 * base64, xxd, fold, paste and comm over the kernel VFS (shell_text.c) */
static void cmd_text(shell_context_t* ctx, int prog, char args[][128], int arg_count) {
    ctx->last_rc = shtx_run(&shell_fs_io, ctx->current_dir, prog, args, arg_count, print_string, shz_print_err);
}

/* Lot 153: tar (ustar, gzip optional) over the kernel VFS (shell_tar.c) */
static void cmd_tar(shell_context_t* ctx, char args[][128], int arg_count) {
    ctx->last_rc = sht_run(&shell_fs_io, ctx->current_dir, args, arg_count, print_string, shz_print_err);
}

/* Lot 153: zip / unzip (PKZIP, deflate or stored) over the kernel VFS (shell_zip.c) */
static void cmd_zip(shell_context_t* ctx, int prog, char args[][128], int arg_count) {
    ctx->last_rc = shzip_run(&shell_fs_io, ctx->current_dir, prog, args, arg_count, print_string, shz_print_err);
}

static void cmd_sort(shell_context_t* ctx, char args[][128], int arg_count) {
    char lines[32][128];
    int n;
    if (arg_count == 0) {
        print_error("sort: fichier manquant");
        return;
    }
    n = load_file_lines(ctx, args[0], lines, 32);
    if (n < 0) {
        print_error("sort: fichier introuvable");
        return;
    }
    for (int i = 0; i < n - 1; i++) {
        for (int j = 0; j < n - 1 - i; j++) {
            if (strcmp(lines[j], lines[j + 1]) > 0) {
                char tmp[128];
                strcpy(tmp, lines[j]);
                strcpy(lines[j], lines[j + 1]);
                strcpy(lines[j + 1], tmp);
            }
        }
    }
    for (int i = 0; i < n; i++) {
        print_string(lines[i]);
        print_string("\n");
    }
    print_string("sort ok ");
    print_int(n);
    print_string(" ");
    print_string(args[0]);
    print_string("\n");
}

static int parse_line_count(char args[][128], int arg_count, int* file_idx) {
    int n = 10;
    *file_idx = 0;
    if (arg_count >= 2 && strcmp(args[0], "-n") == 0) {
        n = parse_int(args[1]);
        *file_idx = 2;
    } else if (arg_count >= 1 && args[0][0] == '-' && args[0][1] >= '0' && args[0][1] <= '9') {
        n = parse_int(args[0] + 1);
        *file_idx = 1;
    }
    if (n < 0) n = 0;
    if (n > 32) n = 32;
    return n;
}

static void cmd_head(shell_context_t* ctx, char args[][128], int arg_count) {
    char lines[32][128];
    int file_idx = 0;
    int want;
    int n;
    if (arg_count == 0) {
        print_error("head: fichier manquant");
        return;
    }
    want = parse_line_count(args, arg_count, &file_idx);
    if (file_idx >= arg_count) {
        print_error("head: fichier manquant");
        return;
    }
    n = load_file_lines(ctx, args[file_idx], lines, 32);
    if (n < 0) {
        print_error("head: fichier introuvable");
        return;
    }
    if (want > n) want = n;
    for (int i = 0; i < want; i++) {
        print_string(lines[i]);
        print_string("\n");
    }
    print_string("head ok ");
    print_int(want);
    print_string(" ");
    print_string(args[file_idx]);
    print_string("\n");
}

static void cmd_tail(shell_context_t* ctx, char args[][128], int arg_count) {
    char lines[32][128];
    int file_idx = 0;
    int want;
    int n;
    int start;
    if (arg_count == 0) {
        print_error("tail: fichier manquant");
        return;
    }
    want = parse_line_count(args, arg_count, &file_idx);
    if (file_idx >= arg_count) {
        print_error("tail: fichier manquant");
        return;
    }
    n = load_file_lines(ctx, args[file_idx], lines, 32);
    if (n < 0) {
        print_error("tail: fichier introuvable");
        return;
    }
    if (want > n) want = n;
    start = n - want;
    for (int i = start; i < n; i++) {
        print_string(lines[i]);
        print_string("\n");
    }
    print_string("tail ok ");
    print_int(want);
    print_string(" ");
    print_string(args[file_idx]);
    print_string("\n");
}

static const char* ai_provider_name(const shell_context_t* ctx) {
    return ctx->ai_provider == AI_PROVIDER_OPENAI ? "openai" : "local";
}

static const char* ai_model_name(const shell_context_t* ctx) {
    return ctx->ai_model;
}

static const char* ai_session_phase_name(unsigned int status) {
    switch ((status >> 8) & 0xffU) {
        case 0U: return "IDLE";
        case 1U: return "SYN_SENT";
        case 2U: return "TLS_STARTED";
        case 3U: return "TLS_COMPLETE";
        case 4U: return "REQUEST_SENT";
        case 5U: return "RESPONSE_READY";
        case 6U: return "STREAMING";
        default: return "INCONNUE";
    }
}

static void cmd_ai_stats(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)args; (void)arg_count;
    print_colored("\n=== Statistiques IA ===\n", COLOR_CYAN);
    print_string("Requêtes ai : ");
    print_int(ctx->ai_query_count);
    print_string("\nMode IA     : ");
    print_string(ctx->ai_mode ? "active" : "desactive");
    print_string("\nFournisseur : ");
    print_string(ai_provider_name(ctx));
    print_string("\nModele      : ");
    print_string(ai_model_name(ctx));
    print_string("\nMoteur      : GPT-2 local bare-metal avec echantillonnage top-k\n");
    print_string("aistats ok ");
    print_int(ctx->ai_query_count);
    print_string("\n");
}

static void cmd_rc(shell_context_t* ctx) {
    print_string("rc ok ");
    print_int(ctx->last_rc);
    print_string("\n");
}

static void cmd_ai_provider(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        print_string("Fournisseur IA : ");
        print_string(ai_provider_name(ctx));
        print_string("\nUsage: ai-provider [local|openai]\n");
        return;
    }
    if (strcmp(args[0], "local") == 0) {
        ctx->ai_provider = AI_PROVIDER_LOCAL;
        print_success("Fournisseur local selectionne");
        return;
    }
    if (strcmp(args[0], "openai") == 0) {
        ctx->ai_provider = AI_PROVIDER_OPENAI;
        print_warning("OpenAI selectionne : pilote reseau, DNS et TLS requis avant appel reel");
        return;
    }
    print_error("Usage: ai-provider [local|openai]");
}

static void cmd_ai_model(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0 || strcmp(args[0], "status") == 0) {
        print_string("Modele local courant : ");
        print_string(ai_model_name(ctx));
        print_string("\nUsage: ai-model [list|use <modele.bin|modele.gguf>]\n");
        return;
    }
    if (strcmp(args[0], "list") == 0) {
        print_string("Modeles locaux declares :\n");
        print_string("  gpt2_124M.bin  [operationnel : checkpoint llm.c v3, CPU bare-metal]\n");
        print_string("  gpt2.gguf      [operationnel : GPT-2 GGUF FAT16, catalogue statique et cache KV]\n");
        return;
    }
    if (strcmp(args[0], "use") == 0 && arg_count == 2) {
        if (strstr(args[1], ".bin") == 0 && strstr(args[1], ".gguf") == 0) {
            print_error("Le profil local doit pointer vers un fichier .bin ou .gguf");
            return;
        }
        strcpy(ctx->ai_model, args[1]);
        osui_set_ai_model(args[1]);
        if (strstr(args[1], "gpt2") != 0 && strstr(args[1], ".gguf") != 0) {
            print_success("Profil GPT-2 GGUF selectionne; modele FAT16 requis au boot");
        } else if (strstr(args[1], "gpt2") != 0) {
            print_success("Profil GPT-2 FP32 selectionne; validation par le chargeur au boot");
        } else {
            print_warning("Profil memorise; seuls les profils GPT-2 locaux sont executables");
        }
        return;
    }
    print_error("Usage: ai-model [list|use <modele.bin|modele.gguf>]");
}

static int ai_parse_port(const char* value, uint16_t* port) {
    uint32_t parsed = 0U;
    uint16_t index = 0U;
    if (!value || !port || value[0] == '\0') return -1;
    while (value[index] != '\0') {
        if (value[index] < '0' || value[index] > '9') return -1;
        parsed = parsed * 10U + (uint32_t)(value[index] - '0');
        if (parsed > 65535U) return -1;
        ++index;
    }
    if (parsed == 0U) return -1;
    *port = (uint16_t)parsed;
    return 0;
}

static void cmd_ai_acquire(shell_context_t* ctx, char args[][128], int arg_count) {
    os_llm_acquire_start_request_t request = {0};
    uint16_t index;
    int status;
    (void)ctx;
    if (arg_count != 1 && arg_count != 2) {
        print_error("Usage: ai-acquire <hostname> [port]");
        return;
    }
    for (index = 0U; index < OS_LLM_HOSTNAME_MAX; ++index) {
        char value = args[0][index];
        if (value == '\0') break;
        request.hostname[index] = value;
    }
    if (index == 0U || index == OS_LLM_HOSTNAME_MAX) {
        print_error("ai-acquire: hostname absent ou trop long");
        return;
    }
    request.hostname[index] = '\0';
    request.xid = 0xa0650001U;
    request.local_sequence = 1U;
    request.dns_id = 0xa665U;
    request.dhcp_attempts = OS_LLM_ACQUIRE_MAX_ATTEMPTS;
    request.dns_attempts = OS_LLM_ACQUIRE_MAX_ATTEMPTS;
    request.arp_attempts = OS_LLM_ACQUIRE_MAX_ATTEMPTS;
    request.local_port = 49152U;
    request.remote_port = 443U;
    if (arg_count == 2 && ai_parse_port(args[1], &request.remote_port) != 0) {
        print_error("ai-acquire: port invalide");
        return;
    }
    status = sys_llm_acquire_start(&request);
    if (status == 0) {
        print_success("ai-acquire: DHCP, DNS et SYN LLM demarres");
        return;
    }
    if (status == OS_LLM_ACQUIRE_BAD_REQUEST) print_error("ai-acquire: requete invalide");
    else if (status == OS_LLM_ACQUIRE_UNAVAILABLE) print_error("ai-acquire: NE2000 absent; aucun etat reseau publie");
    else if (status == OS_LLM_ACQUIRE_IN_PROGRESS) print_error("ai-acquire: session LLM deja active");
    else if (status == OS_LLM_ACQUIRE_TLS_ENTROPY) print_error("ai-acquire: entropie RDRAND TLS indisponible");
    else if (status == OS_LLM_ACQUIRE_DHCP_DISCOVER_FAILED) print_error("ai-acquire: emission DHCP DISCOVER refusee");
    else if (status == OS_LLM_ACQUIRE_DHCP_OFFER_TIMEOUT) print_error("ai-acquire: offre DHCP absente dans le budget borne");
    else if (status == OS_LLM_ACQUIRE_DHCP_REQUEST_FAILED) print_error("ai-acquire: emission DHCP REQUEST refusee");
    else if (status == OS_LLM_ACQUIRE_DHCP_ACK_TIMEOUT) print_error("ai-acquire: ACK DHCP absent dans le budget borne");
    else if (status == OS_LLM_ACQUIRE_DHCP_FAILED) print_error("ai-acquire: bail DHCP indisponible; contexte conserve");
    else if (status == OS_LLM_ACQUIRE_BOOTSTRAP_FAILED) print_error("ai-acquire: DNS, ARP ou SYN indisponible; contexte conserve");
    else print_error("ai-acquire: bootstrap reseau echoue; contexte conserve");
}


static void cmd_ai_peer_listen(shell_context_t* ctx, char args[][128], int arg_count) {
    os_peer_listen_request_t request = {0};
    int status;
    (void)ctx;
    request.local_port = 443U;
    request.local_sequence = 0x20406080U;
    if (arg_count > 1) {
        print_error("Usage: ai-peer-listen [port]");
        return;
    }
    if (arg_count == 1 && ai_parse_port(args[0], &request.local_port) != 0) {
        print_error("ai-peer-listen: port invalide");
        return;
    }
    status = sys_peer_listen(&request);
    if (status == 0) {
        print_success("ai-peer-listen: LISTEN");
        return;
    }
    if (status == OS_PEER_BAD_REQUEST) print_error("ai-peer-listen: requete invalide");
    else if (status == OS_PEER_UNAVAILABLE) print_error("ai-peer-listen: NE2000 absent");
    else if (status == OS_PEER_NO_LEASE) print_error("ai-peer-listen: bail DHCP requis (ai-acquire d abord)");
    else if (status == OS_PEER_IN_PROGRESS) print_error("ai-peer-listen: ecoute deja active");
    else print_error("ai-peer-listen: echec");
}


static void cmd_ai_peer_tls_poll(shell_context_t* ctx, char args[][128], int arg_count) {
    os_peer_tls_poll_request_t request = {0};
    int status;
    (void)ctx; (void)args; (void)arg_count;
    request.attempts = 1U;
    status = sys_peer_tls_poll(&request);
    if (status == 1) print_success("ai-peer-tls-poll: ServerHello emis");
    else if (status == 2) print_success("ai-peer-tls-poll: Certificate emis");
    else if (status == 3) print_success("ai-peer-tls-poll: ServerKeyExchange emis");
    else if (status == 4) print_success("ai-peer-tls-poll: ServerHelloDone emis");
    else if (status == 5) print_success("ai-peer-tls-poll: attente flight client");
    else if (status == 6) print_success("ai-peer-tls-poll: ChangeCipherSpec emis");
    else if (status == 7) print_success("ai-peer-tls-poll: Finished emis");
    else if (status == 8) print_success("ai-peer-tls-poll: session complete");
    else if (status == 9) print_success("ai-peer-tls-poll: app echo emis");
    else if (status == 10) print_success("ai-peer-tls-poll: METIER ok");
    else if (status == 11) print_success("ai-peer-tls-poll: attente metier");
    else if (status == 12) print_success("ai-peer-tls-poll: METIER facture emis");
    else if (status == 0) print_success("ai-peer-tls-poll: en cours");
    else if (status == OS_PEER_BAD_REQUEST) print_error("ai-peer-tls-poll: requete invalide");
    else if (status == OS_PEER_UNAVAILABLE) print_error("ai-peer-tls-poll: NE2000 absent");
    else if (status == OS_PEER_NO_LEASE) print_error("ai-peer-tls-poll: bail DHCP requis");
    else if (status == OS_PEER_NOT_LISTENING) print_error("ai-peer-tls-poll: ESTABLISHED requis");
    else print_error("ai-peer-tls-poll: echec");
}

static void cmd_ai_metier(shell_context_t* ctx, char args[][128], int arg_count) {
    os_peer_tls_poll_request_t request = {0};
    int status;
    (void)ctx;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: ai-metier");
        return;
    }
    request.attempts = 1U;
    request.metier = 1U;
    status = sys_peer_tls_poll(&request);
    if (status == 10) print_success("ai-metier: METIER ok");
    else if (status == 12) print_success("ai-metier: METIER facture emis");
    else if (status == 11) print_success("ai-metier: attente");
    else if (status == OS_PEER_UNAVAILABLE) print_error("ai-metier: NE2000 absent");
    else if (status == OS_PEER_NO_LEASE) print_error("ai-metier: bail DHCP requis");
    else if (status == OS_PEER_NOT_LISTENING) print_error("ai-metier: session TLS absente");
    else print_error("ai-metier: echec");
}

static void cmd_ai_peer_accept(shell_context_t* ctx, char args[][128], int arg_count) {
    os_peer_accept_request_t request = {0};
    int status;
    uint16_t attempts = 96U;
    (void)ctx;
    if (arg_count > 2) {
        print_error("Usage: ai-peer-accept [attempts] [established]");
        return;
    }
    if (arg_count >= 1 && ai_parse_port(args[0], &attempts) != 0) {
        print_error("ai-peer-accept: attempts invalide");
        return;
    }
    request.attempts = attempts;
    request.require_established = 0U;
    if (arg_count == 2) {
        if (strcmp(args[1], "established") != 0 && strcmp(args[1], "1") != 0) {
            print_error("ai-peer-accept: attendu established|1");
            return;
        }
        request.require_established = 1U;
    }
    status = sys_peer_accept(&request);
    if (status == 0) {
        print_success("ai-peer-accept: ESTABLISHED");
        return;
    }
    if (status == 1) {
        print_success("ai-peer-accept: SYN-ACK guest emis");
        return;
    }
    if (status == OS_PEER_BAD_REQUEST) print_error("ai-peer-accept: requete invalide");
    else if (status == OS_PEER_UNAVAILABLE) print_error("ai-peer-accept: NE2000 absent");
    else if (status == OS_PEER_NO_LEASE) print_error("ai-peer-accept: bail DHCP requis");
    else if (status == OS_PEER_NOT_LISTENING) print_error("ai-peer-accept: ai-peer-listen requis");
    else if (status == OS_PEER_TIMEOUT) print_error("ai-peer-accept: timeout sans SYN pair");
    else print_error("ai-peer-accept: echec");
}

static int ai_copy_field(char* destination, uint16_t capacity, const char* source) {
    uint16_t index;
    if (!destination || !source || capacity == 0U) return -1;
    for (index = 0U; index < capacity; ++index) {
        destination[index] = source[index];
        if (source[index] == '\0') return 0;
    }
    destination[capacity - 1U] = '\0';
    return -1;
}

static void cmd_ai_credential(shell_context_t* ctx, char args[][128], int arg_count) {
    os_llm_openai_credential_request_t request = {0};
    uint16_t index;
    int status;
    (void)ctx;
    if (arg_count != 1 || ai_copy_field(request.bearer, OS_LLM_BEARER_MAX, args[0]) != 0) {
        print_error("Usage: ai-credential <bearer OpenAI borne>");
        return;
    }
    status = sys_llm_configure_openai(&request);
    for (index = 0U; index < OS_LLM_BEARER_MAX; ++index) request.bearer[index] = '\0';
    if (status == 0) {
        print_success("ai-credential: bearer OpenAI provisionne dans le noyau");
        return;
    }
    if (status == OS_LLM_CREDENTIAL_BAD_ARGUMENT) print_error("ai-credential: bearer invalide");
    else if (status == OS_LLM_CREDENTIAL_BAD_PHASE) print_error("ai-credential: session LLM active; fermez-la avant modification");
    else print_error("ai-credential: provisionnement refuse");
}
static void cmd_ai_request(shell_context_t* ctx, char args[][128], int arg_count, uint8_t streaming) {
    os_llm_request_t request = {0};
    uint16_t index = 0U;
    int argument;
    int status;
    (void)ctx;
    if (arg_count < 4) {
        print_error("Usage: ai-request <ollama|openai> <modele> <chemin> <prompt>");
        return;
    }
    if (strcmp(args[0], "ollama") == 0) request.provider = AI_NETWORK_PROVIDER_OLLAMA;
    else if (strcmp(args[0], "openai") == 0) request.provider = AI_NETWORK_PROVIDER_OPENAI;
    else {
        print_error("ai-request: fournisseur attendu ollama ou openai");
        return;
    }
    request.streaming = streaming;
    if (ai_copy_field(request.model, OS_LLM_MODEL_MAX, args[1]) != 0 ||
        ai_copy_field(request.path, OS_LLM_PATH_MAX, args[2]) != 0) {
        print_error("ai-request: modele ou chemin trop long");
        return;
    }
    for (argument = 3; argument < arg_count; ++argument) {
        uint16_t character = 0U;
        if (argument != 3) {
            if (index >= OS_LLM_PROMPT_MAX) {
                print_error("ai-request: prompt trop long");
                return;
            }
            request.prompt[index++] = ' ';
        }
        while (args[argument][character] != '\0') {
            if (index >= OS_LLM_PROMPT_MAX) {
                print_error("ai-request: prompt trop long");
                return;
            }
            request.prompt[index++] = (uint8_t)args[argument][character++];
        }
    }
    request.prompt_length = index;
    status = sys_llm_request(&request);
    if (status == 0) {
        print_success(streaming ? "ai-stream-request: POST SSE LLM chiffre emis" : "ai-request: POST LLM chiffre emis");
        return;
    }
    if (status == OS_LLM_REQUEST_BAD_PHASE) print_error("ai-request: TLS authentifie requis");
    else if (status == OS_LLM_REQUEST_UNCONFIGURED) print_error("ai-request: identifiant OpenAI noyau requis");
    else if (status == OS_LLM_REQUEST_BAD_REQUEST) print_error("ai-request: requete invalide");
    else print_error("ai-request: emission refusee; contexte conserve");
}

static void cmd_ai_text_poll(shell_context_t* ctx, char args[][128], int arg_count) {
    os_llm_text_result_t result = {0};
    char output[OS_LLM_TEXT_MAX + 1U];
    uint16_t index;
    int status;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: ai-text-poll");
        return;
    }
    status = sys_llm_poll_text(&result);
    if (status < 0) {
        if (status == OS_LLM_TEXT_BAD_PHASE) print_error("ai-text-poll: requete LLM non emise");
        else print_error("ai-text-poll: lecture refusee; contexte conserve");
        return;
    }
    if (status > 0) {
        print_warning("ai-text-poll: reponse LLM incomplete");
        return;
    }
    for (index = 0U; index < result.text_length && index < OS_LLM_TEXT_MAX; ++index)
        output[index] = (char)result.text[index];
    output[index] = '\0';
    print_string("LLM : ");
    print_string(output);
    print_string("\nHTTP : ");
    print_int(result.status_code);
    print_string("\n");
}

static void cmd_ai_next(shell_context_t* ctx, char args[][128], int arg_count) {
    int status;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: ai-next");
        return;
    }
    status = sys_llm_reset_for_request();
    if (status == 0) {
        print_success("ai-next: session LLM rearmement terminee");
        return;
    }
    if (status == OS_LLM_RESET_BAD_PHASE) print_error("ai-next: reponse LLM complete requise");
    else print_error("ai-next: rearmement refuse; contexte conserve");
}

static void cmd_ai_close(shell_context_t* ctx, char args[][128], int arg_count) {
    int status;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: ai-close");
        return;
    }
    status = sys_llm_close();
    if (status == 0) {
        print_success("ai-close: session et secrets effaces; bail DHCP conserve");
        return;
    }
    if (status == OS_LLM_CLOSE_FIN_FAILED) {
        print_warning("ai-close: FIN non emis; purge locale terminee et bail DHCP conserve");
        return;
    }
    if (status == OS_LLM_CLOSE_BAD_PHASE) print_error("ai-close: aucune session LLM active");
    else print_error("ai-close: annulation refusee");
}

static void cmd_ai_sse_poll(shell_context_t* ctx, char args[][128], int arg_count) {
    os_llm_text_result_t result = {0};
    char output[OS_LLM_TEXT_MAX + 1U];
    uint16_t index;
    int status;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: ai-sse-poll");
        return;
    }
    status = sys_llm_poll_sse(&result);
    if (status < 0) {
        if (status == OS_LLM_SSE_BAD_PHASE) print_error("ai-sse-poll: flux SSE non emis");
        else print_error("ai-sse-poll: lecture refusee; contexte conserve");
        return;
    }
    if (status > 0 && result.text_length == 0U) {
        print_warning("ai-sse-poll: attente de delta SSE");
        return;
    }
    if (result.text_length > 0U) {
        for (index = 0U; index < result.text_length && index < OS_LLM_TEXT_MAX; ++index)
            output[index] = (char)result.text[index];
        output[index] = '\0';
        print_string("SSE : ");
        print_string(output);
        print_string("\n");
    }
    if (status == 0) {
        print_success("ai-sse-poll: flux SSE termine");
    }
    print_string("HTTP : ");
    print_int(result.status_code);
    print_string("\n");
}

static void cmd_ai_tls_poll(shell_context_t* ctx, char args[][128], int arg_count) {
    int status;
    (void)ctx;
    if (arg_count != 0) {
        print_error("Usage: ai-tls-poll");
        return;
    }
    {
        unsigned int t0 = sys_ticks();
        status = sys_llm_poll_tls();
        /* Lot 48 (A2): guest time of this handshake step, 10 ms ticks. */
        print_string("ai-tls-poll ticks ");
        print_int((int)(sys_ticks() - t0));
        print_string("\n");
    }
    if (status == 0) {
        print_success("ai-tls-poll: progression TLS publiee");
        return;
    }
    if (status > 0) {
        print_warning("ai-tls-poll: attente de trame TLS");
        return;
    }
    if (status == OS_LLM_ACQUIRE_UNAVAILABLE) print_error("ai-tls-poll: NE2000 absent; aucun etat TLS publie");
    else if (status == OS_LLM_TLS_BAD_PHASE) print_error("ai-tls-poll: phase LLM non prete pour TLS");
    else if (status == OS_LLM_TLS_UNCONFIGURED) print_error("ai-tls-poll: entropie et ancre X.509 noyau requises");
    else print_error("ai-tls-poll: echec TLS; contexte conserve");
}

/* Runtime contract (roadmap step 1): measured latency, distinguished
 * errors and liveness of the Ring 3 worker, read from SYS_AI_ENGINE. */
static int ai_runtime_status(os_ai_engine_status_t* st) {
    int result;
    uint32_t i;
    for (i = 0U; i < sizeof(*st); i++) ((char*)st)[i] = 0;
    asm volatile("int $0x80" : "=a"(result)
                 : "a"(SYS_AI_ENGINE), "b"(OS_AI_ENGINE_STATUS), "c"(st), "d"(0)
                 : "memory");
    return result;
}

static const char* ai_runtime_path_name(uint32_t path) {
    if (path == OS_AI_PATH_WORKER) return "worker";
    if (path == OS_AI_PATH_KERNEL) return "kernel";
    if (path == OS_AI_PATH_KERNEL_FALLBACK) return "fallback";
    return "none";
}

static const char* ai_runtime_error_name(uint32_t error) {
    if (error == OS_AI_ERROR_MODEL_MISSING) return "model-missing";
    if (error == OS_AI_ERROR_MODEL_FAILED) return "model-failed";
    if (error == OS_AI_ERROR_CANCELLED) return "cancelled";
    if (error == OS_AI_ERROR_NO_WORKER) return "no-worker";
    return "none";
}

static const char* ai_runtime_abort_name(uint32_t abort_reason) {
    if (abort_reason == OS_AI_ABORT_WORKER_LOST) return "worker-lost";
    if (abort_reason == OS_AI_ABORT_STALLED) return "stalled";
    if (abort_reason == OS_AI_ABORT_TIMEOUT) return "timeout";
    if (abort_reason == OS_AI_ABORT_CANCELLED) return "cancelled";
    return "none";
}

static void ai_runtime_json_call(const char* key, uint32_t path, int32_t result,
                                 uint32_t ticks, uint32_t tokens, int show_tokens,
                                 uint32_t error, uint32_t abort_reason) {
    uint32_t lat_ms = 0, tok_lat_ms = 0;
    shell_ai_latency(ticks, 100U, tokens, &lat_ms, &tok_lat_ms);
    print_string(",\"");
    print_string(key);
    print_string("\":{\"path\":\"");
    print_string(ai_runtime_path_name(path));
    print_string("\",\"result\":");
    print_int(result);
    print_string(",\"latency_ms\":");
    print_int((int)lat_ms);
    print_string(",\"token_latency_ms\":");
    print_int((int)tok_lat_ms);
    if (show_tokens) {
        print_string(",\"tokens\":");
        print_int((int)tokens);
    }
    print_string(",\"error\":\"");
    print_string(ai_runtime_error_name(error));
    print_string("\",\"abort\":\"");
    print_string(ai_runtime_abort_name(abort_reason));
    print_string("\"}");
}

/* New tokens of the last FP32 generation, or 24 (the per-call maximum)
 * when the kernel snapshot does not carry the counts. */
static uint32_t ai_runtime_fp32_tokens(const os_ai_engine_status_t* st) {
    if (st->last_token_count > st->last_prompt_tokens)
        return st->last_token_count - st->last_prompt_tokens;
    return 24U;
}

/* 1 ready, 0 absent, -1 unknown (no live worker to ask). */
static int ai_runtime_model_ready(const shell_context_t* ctx, int ai_rc,
                                  const os_ai_engine_status_t* st) {
    if (ai_rc != 0) return -1;
    if (strstr(ai_model_name(ctx), ".gguf") != 0) return st->gguf_worker_pid > 0 ? 1 : 0;
    if (st->worker_pid <= 0) return -1;
    return st->checkpoint_mapped > 0 ? 1 : 0;
}

static void cmd_ai_runtime(shell_context_t* ctx, char args[][128], int arg_count) {
    os_ai_engine_status_t ai_st;
    int ai_rc = ai_runtime_status(&ai_st);
    unsigned int session_status = sys_llm_session_status();
    const char* contract = strstr(ai_model_name(ctx), ".gguf") != 0
        ? "completion-local-gguf" : "completion-local-fp32";
    const char* network = (session_status & 1U) && (session_status & 2U)
        ? "available-for-declared-provider" : "not-ready";
    if (arg_count > 0 && strcmp(args[0], "json") == 0) {
        print_string("{\"contract\":\"");
        print_string(contract);
        print_string("\",\"provider\":\"");
        print_string(ai_provider_name(ctx));
        print_string("\",\"model\":\"");
        print_string(ai_model_name(ctx));
        print_string("\",\"execution\":\"qemu-guest\",\"context_tokens\":64,\"max_new_tokens\":24,\"factuality\":\"not-guaranteed\",\"network\":\"");
        print_string(network);
        print_string("\",\"model_ready\":");
        {
            int ready = ai_runtime_model_ready(ctx, ai_rc, &ai_st);
            print_string(ready > 0 ? "true" : ready == 0 ? "false" : "\"unknown\"");
        }
        print_string(",\"network_detail\":{\"nic\":");
        print_string((session_status & 1U) ? "true" : "false");
        print_string(",\"dhcp_lease\":");
        print_string((session_status & 2U) ? "true" : "false");
        print_string(",\"tls_entropy\":");
        print_string((session_status & 4U) ? "true" : "false");
        print_string(",\"x509_anchor\":");
        print_string((session_status & 8U) ? "true" : "false");
        print_string("},\"assistant\":\"not-available\",\"cancel\":\"esc\"");
        if (ai_rc == 0) {
            print_string(",\"worker\":\"");
            print_string(ai_st.worker_pid > 0 ? "live" : "absent");
            print_string("\"");
            ai_runtime_json_call("last", ai_st.last_path, ai_st.last_result,
                                 ai_st.last_latency_ticks, ai_runtime_fp32_tokens(&ai_st), 0,
                                 ai_st.last_error, ai_st.last_abort);
            /* The kernel keeps the last 109/110 step only; the shell timed
             * the whole answer (all steps) when one was produced. */
            ai_runtime_json_call("gguf_last", ai_st.gguf_last_path, ai_st.gguf_last_result,
                                 g_gguf_answer_steps ? g_gguf_answer_ticks : ai_st.gguf_last_latency_ticks,
                                 g_gguf_answer_steps ? g_gguf_answer_steps
                                                     : (ai_st.gguf_last_latency_ticks ? 1U : 0U), 1,
                                 ai_st.gguf_last_error, ai_st.gguf_last_abort);
            print_string(",\"liveness\":{\"heartbeats\":");
            print_int((int)ai_st.heartbeats);
            print_string(",\"stalls\":");
            print_int((int)ai_st.stalls);
            print_string(",\"lost\":");
            print_int((int)ai_st.lost);
            print_string(",\"timeouts\":");
            print_int((int)ai_st.timeouts);
            print_string(",\"cancelled\":");
            print_int((int)ai_st.cancelled);
            print_string("}");
        }
        print_string(",\"status\":\"declared\"}\n");
        return;
    }
    if (arg_count > 0) {
        print_error("Usage: ai-runtime [json]");
        return;
    }
    print_colored("\n=== Runtime IA bare-metal ===\n", COLOR_CYAN);
    print_string("Architecture active : PC i386 Multiboot, CPU, 1 Gio RAM requis pour GPT-2\n");
    print_string("Fournisseur actif  : ");
    print_string(ai_provider_name(ctx));
    print_string("\nModele declare     : ");
    print_string(ai_model_name(ctx));
    {
        int ready = ai_runtime_model_ready(ctx, ai_rc, &ai_st);
        if (ready == 0) {
            print_string(" (absent de ce guest");
            if (strstr(ai_model_name(ctx), ".gguf") == 0 && ai_st.gguf_worker_pid > 0)
                print_string("; GGUF pret: ai-model use gpt2.gguf");
            print_string(")");
        } else if (ready > 0) {
            print_string(" (pret)");
        }
    }
    print_string("\nLocal              : GPT-2 FP32 initrd ou GPT-2 GGUF FAT16, generation top-k\n");
    print_string("Limite locale      : 64 jetons de contexte, cache KV actif; GGUF lit les poids par fenetres\n");
    print_string("Contrat de sortie  : completion locale, pas une reponse factuelle garantie\n");
    print_string("Execution          : guest QEMU unique, worker Ring 3 ou repli Ring 0\n");
    print_string("Nouveaux jetons    : 24 maximum par generation\n");
    print_string("Assistant instruit : non disponible (GPT-2 de base, pas de modele instruction-tuned)\n");
    print_string("Annulation         : touche Echap pendant une generation\n");
    if (ai_rc == 0) {
        print_string("Worker IA Ring 3   : ");
        print_string(ai_st.worker_pid > 0 ? "vivant" : "absent");
        print_string(" (battements ");
        print_int((int)ai_st.heartbeats);
        print_string(", bloques ");
        print_int((int)ai_st.stalls);
        print_string(", perdus ");
        print_int((int)ai_st.lost);
        print_string(", annulations ");
        print_int((int)ai_st.cancelled);
        print_string(")\n");
        print_string("Derniere generation: chemin ");
        print_string(ai_runtime_path_name(ai_st.last_path));
        print_string(", latence ");
        print_int((int)(ai_st.last_latency_ticks * 10U));
        print_string(" ms, erreur ");
        print_string(ai_runtime_error_name(ai_st.last_error));
        print_string(", abandon ");
        print_string(ai_runtime_abort_name(ai_st.last_abort));
        print_string("\n");
        if (g_gguf_answer_steps) {
            uint32_t ms = 0, per = 0;
            shell_ai_latency(g_gguf_answer_ticks, 100U, g_gguf_answer_steps, &ms, &per);
            print_string("Derniere reponse GGUF: ");
            print_int((int)ms);
            print_string(" ms pour ");
            print_int((int)g_gguf_answer_steps);
            print_string(" jetons (");
            print_int((int)per);
            print_string(" ms/jeton)\n");
        }
    }
    print_string("Etat reseau        : ");
    print_string(network);
    print_string("\n");
    print_string("Session LLM noyau  : ");
    print_string(ai_session_phase_name(session_status));
    print_string((session_status & 1U) ? " (NE2000 pret)\n" : " (NE2000 absent)\n");
    print_string("Bail DHCP noyau    : ");
    print_string((session_status & 2U) ? "present (routes disponibles)\n" : "absent\n");
    print_string("Entropie TLS RDRAND : ");
    print_string((session_status & 4U) ? "disponible (materiel)\n" : "indisponible\n");
    print_string("Ancre X.509 noyau  : ");
    print_string((session_status & 8U) ? "ISRG Root X1 validee\n" :
                 (session_status & 0x80000000U) ? "non liee (image stricte, ancre TLS validee par le networker Ring 3)\n"
                                                : "indisponible\n");
    print_string("Ancre TLS locale   : ");
    print_string((session_status & 16U) ? "prete (example.com / example.test)\n" : "indisponible\n");
    print_string("En ligne           : controle de phase integre; DHCP/DNS/identifiants requis avant appel\n");
    print_string("Secrets OpenAI     : jamais integres a l'image de boot\n\n");
}

static void cmd_net_status(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)ctx;
    if (arg_count > 0 && strcmp(args[0], "json") == 0) {
        unsigned int status = sys_net_status();
        print_string(status & 1U ? "{\"nic\":\"detected\",\"ethernet\":\"configured\",\"arp\":\"on-demand\",\"ipv4\":\"dhcp\",\"dns\":\"on-demand\",\"tcp\":\"socket\",\"tls\":\"authenticated\",\"openai\":\"credential-required\"}\n" : "{\"nic\":\"absent\",\"ethernet\":\"unavailable\",\"arp\":\"unavailable\",\"ipv4\":\"unavailable\",\"dhcp\":\"unavailable\",\"dns\":\"unavailable\",\"tcp\":\"unavailable\",\"tls\":\"unavailable\",\"openai\":\"unavailable\"}\n");
        return;
    }
    (void)args;
    print_colored("\n=== Reseau bare-metal ===\n", COLOR_CYAN);
    print_string(sys_net_status() & 1U ? "Carte Ethernet : detectee (NE2000 initialise)\n" : "Carte Ethernet : absente (aucun pilote NIC initialise)\n");
    print_string("Sockets TCP Ring 3: 4 slots disponibles (multisocket, TLS 1.2 / HTTP / SSE)\n");
    print_string("ARP / IPv4 / DHCP : acquisition et renouvellement caller-owned\n");
    print_string("DNS / TCP / TLS   : socket, X.509 et TLS authentifie disponibles par phase\n");
    print_string("OpenAI en ligne   : bearer, POST Chat Completions et SSE disponibles apres acquisition/TLS\n");
    print_string("net-status ok AOS-1521\n");
}

static void cmd_reboot(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)ctx; (void)args; (void)arg_count;
    print_warning("reboot: simule (QEMU reste actif, tapez exit pour quitter le shell)");
}

static void cmd_shutdown(shell_context_t* ctx, char args[][128], int arg_count) {
    (void)ctx; (void)args; (void)arg_count;
    print_warning("shutdown: simule (QEMU reste actif, tapez exit pour quitter le shell)");
}

void cmd_exit(shell_context_t* ctx, char args[][128], int arg_count) {
    int exit_code = 0;
    
    if (arg_count > 0) {
        // Conversion simple string vers int
        int result = 0;
        char* str = args[0];
        for (int i = 0; str[i] != '\0'; i++) {
            if (str[i] >= '0' && str[i] <= '9') {
                result = result * 10 + (str[i] - '0');
            }
        }
        exit_code = result;
    }
    
    print_colored("\n[MOHHDY] Merci d'avoir utilisé MOHHDY v6.0 !\n", COLOR_CYAN);
    print_colored("   Au revoir et à bientôt !\n\n", COLOR_YELLOW);
    
    exit_program(exit_code);
}

// ==============================================================================
// INTÉGRATION IA AVANCÉE
// ==============================================================================

/* GGUF 109/110 still return one piece. The shell keeps stepping until the
 * continuation is a readable stretch of text: at least AI_GGUF_SENTENCE_MIN
 * characters and a sentence end, or AI_GGUF_SENTENCE_STEPS pieces. */
#define AI_GGUF_SENTENCE_MIN 80
#define AI_GGUF_SENTENCE_STEPS 24

static int ai_gguf_has_sentence_end(const char* text, int length) {
    int i;
    for (i = 0; i < length; i++) {
        char ch = text[i];
        if (ch == '.' || ch == '!' || ch == '?' || ch == '\n') return 1;
    }
    return 0;
}

static int ai_gguf_append(char* dst, int used, int cap, const char* piece, int piece_len) {
    int i;
    for (i = 0; i < piece_len && used + 1 < cap; i++) dst[used++] = piece[i];
    dst[used] = '\0';
    return used;
}

/* Set by ai_gguf_sentence when ESC stopped it after some text: the text
 * is a partial answer, not a finished sentence. */
static int g_gguf_cut = 0;

static int ai_gguf_sentence(const char* query, int first, char* dst, int cap) {
    /* static: in the VBE desktop this runs at the bottom of a deep stack
     * (osui_gui_run -> shell eval -> handle_line -> ai), where 640 more
     * bytes faulted the shell (page fault in ai_gguf_sentence). */
    static char piece[128];
    int used = 0;
    int steps = 0;
    int n;
    unsigned int t0 = sys_ticks();
    g_gguf_cut = 0;
    if (!dst || cap < 2) return -1;
    dst[0] = '\0';
    n = first ? sys_gpt2_gguf_generate(query, piece, (int)sizeof(piece))
              : sys_gpt2_gguf_continue(piece, (int)sizeof(piece));
    if (n < 0) return n;
    while (n > 0 && steps < AI_GGUF_SENTENCE_STEPS) {
        used = ai_gguf_append(dst, used, cap, piece, n);
        steps++;
        if (used >= AI_GGUF_SENTENCE_MIN && ai_gguf_has_sentence_end(dst, used)) break;
        if (used + 1 >= cap) break;
        n = sys_gpt2_gguf_continue(piece, (int)sizeof(piece));
        if (n == OS_AI_CANCELLED) {
            g_gguf_cut = 1;
            if (used == 0) return n;
        }
        if (n < 0) break;
    }
    g_gguf_answer_ticks = sys_ticks() - t0;
    g_gguf_answer_steps = (unsigned int)steps;
    return used;
}

void call_ai_assistant(shell_context_t* ctx, const char* query) {
    if (ctx->ai_provider == AI_PROVIDER_OPENAI) {
        print_colored("[IA] OpenAI selectionne : utilisez ai-acquire, ai-tls-poll, puis ai-request ou ai-stream-request\n", COLOR_YELLOW);
        return;
    }
    print_colored("[IA] profil local : ", COLOR_CYAN);
    print_string(ai_model_name(ctx));
    print_string("\n");
    if (strstr(ai_model_name(ctx), "gpt2") != 0) {
        static char generated[512]; /* off the stack, see ai_gguf_sentence */
        int use_gguf = strstr(ai_model_name(ctx), ".gguf") != 0;
        int generated_len = use_gguf
            ? ai_gguf_sentence(query, 1, generated, (int)sizeof(generated))
            : sys_gpt2_generate(query, generated, sizeof(generated));
        if (generated_len == OS_AI_CANCELLED) {
            print_colored("[IA] generation annulee (Echap); aucune reponse de repli.\n", COLOR_YELLOW);
            return;
        }
        if (generated_len < 0 && !use_gguf) {
            /* FP32 checkpoint absent from this guest: use the GGUF model
             * from FAT16 when it is there, as the OS-UI chat does. */
            static os_ai_engine_status_t st; /* 676 bytes: keep off the stack */
            if (ai_runtime_status(&st) == 0 && st.last_error == OS_AI_ERROR_MODEL_MISSING) {
                int g = ai_gguf_sentence(query, 1, generated, (int)sizeof(generated));
                if (g == OS_AI_CANCELLED) {
                    print_colored("[IA] generation annulee (Echap); aucune reponse de repli.\n", COLOR_YELLOW);
                    return;
                }
                if (g >= 0) {
                    print_colored("[IA] checkpoint FP32 absent, repli sur gpt2.gguf\n", COLOR_YELLOW);
                    use_gguf = 1;
                    generated_len = g;
                }
            }
        }
        if (generated_len >= 0) {
            print_colored(use_gguf ? "[GPT-2 GGUF local] " : "[GPT-2 local] ", COLOR_GREEN);
            if (generated_len == 0) print_string("(fin de sequence)");
            else print_string(generated);
            print_string("\n");
            if (use_gguf && g_gguf_cut)
                print_colored("[IA] generation interrompue (Echap); reponse partielle, ai-continue pour la suite.\n", COLOR_YELLOW);
            return;
        }
        print_colored(use_gguf ? "[GPT-2 GGUF local] indisponible (code " : "[GPT-2 local] indisponible (code ", COLOR_YELLOW);
        print_int(generated_len);
        print_colored("); repli de compatibilite.\n", COLOR_YELLOW);
    }
    // Lancer le binaire local de compatibilite en tache bloquante pour garantir l'affichage
    char* argv[3];
    argv[0] = "ai_assistant";
    argv[1] = (char*)query;
    argv[2] = 0;
    // Essayer d'abord dans bin/ en mode bloquant pour garantir l'affichage
    int rc = exec("bin/ai_assistant", argv);
    if (rc != 0) {
        rc = exec("ai_assistant", argv);
    }
    if (rc != 0) {
        print_colored("\n[IA] indisponible\n", COLOR_YELLOW);
        return;
    }
    print_string("ai ok\n");
}

void cmd_ai(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        print_error("Usage: ai <votre question>");
        return;
    }
    
    // Reconstituer la question complete (bornee a full_query)
    char full_query[MAX_COMMAND_LENGTH] = "";
    int fq = 0;
    for (int i = 0; i < arg_count; i++) {
        for (int j = 0; args[i][j] && fq < MAX_COMMAND_LENGTH - 1; j++) full_query[fq++] = args[i][j];
        if (i < arg_count - 1 && fq < MAX_COMMAND_LENGTH - 1) full_query[fq++] = ' ';
    }
    full_query[fq] = '\0';
    if (g_parse_truncated) {
        print_colored("[IA] attention: question tronquee (", COLOR_YELLOW);
        if (g_parse_truncated & SHELL_PARSE_WORDS_DROPPED) {
            print_string("plus de ");
            print_int(MAX_ARGS);
            print_string(" mots");
        } else {
            print_string("mot de plus de 127 caracteres");
        }
        print_colored("); seule la partie ci-dessous est envoyee au modele.\n", COLOR_YELLOW);
    }
    // Echo immediate for visibility
    print_colored("[IA] ", COLOR_MAGENTA);
    print_string("question: ");
    print_string(full_query);
    print_string("\n");
    ctx->ai_query_count++;
    call_ai_assistant(ctx, full_query);
}

void cmd_ai_continue(shell_context_t* ctx, char args[][128], int arg_count) {
    char generated[512];
    int generated_len;
    (void)args;
    if (arg_count != 0) {
        print_error("Usage: ai-continue");
        return;
    }
    if (ctx->ai_provider != AI_PROVIDER_LOCAL || strstr(ai_model_name(ctx), ".gguf") == 0) {
        print_error("ai-continue: selectionnez d'abord ai-model use gpt2.gguf");
        return;
    }
    generated_len = ai_gguf_sentence(0, 0, generated, (int)sizeof(generated));
    if (generated_len == OS_AI_CANCELLED) {
        /* ESC: the session is kept, ai-continue can resume it. */
        print_colored("[IA] generation annulee (Echap); ai-continue pour reprendre.\n", COLOR_YELLOW);
        return;
    }
    if (generated_len == OS_AI_GGUF_NO_WORKER) {
        /* Right after ESC the worker still drains the dropped step for a
         * few seconds; the session itself is kept. */
        print_colored("[GPT-2 GGUF local] session indisponible (worker IA occupe ou absent, reessayez dans quelques secondes) code ", COLOR_YELLOW);
        print_int(generated_len);
        print_string("\n");
        return;
    }
    if (generated_len < 0) {
        print_colored("[GPT-2 GGUF local] session indisponible (lancez d'abord ai <question>) code ", COLOR_YELLOW);
        print_int(generated_len);
        print_string("\n");
        return;
    }
    print_colored("[GPT-2 GGUF local suite] ", COLOR_GREEN);
    if (generated_len == 0) print_string("(fin de sequence)");
    else print_string(generated);
    print_string("\n");
    if (g_gguf_cut)
        print_colored("[IA] generation interrompue (Echap); reponse partielle, ai-continue pour la suite.\n", COLOR_YELLOW);
}

void cmd_ai_mode(shell_context_t* ctx, char args[][128], int arg_count) {
    if (arg_count == 0) {
        print_string("aimode ok ");
        print_string(ctx->ai_mode ? "on" : "off");
        print_string("\n");
        return;
    }
    
    if (strcmp(args[0], "on") == 0) {
        ctx->ai_mode = 1;
        print_string("aimode ok on\n");
    } else if (strcmp(args[0], "off") == 0) {
        ctx->ai_mode = 0;
        print_string("aimode ok off\n");
    } else {
        print_error("Usage: ai-mode [on|off]");
    }
}

void cmd_ai_help(shell_context_t* ctx, char args[][128], int arg_count) {
    print_colored("\n=== Guide d'Utilisation de l'IA ===\n", COLOR_CYAN);
    
    print_colored("[IA] FONCTIONNALITES IA :\n", COLOR_MAGENTA);
    print_string("  - Reponses contextuelles intelligentes\n");
    print_string("  - Aide technique et suggestions\n");
    print_string("  - Analyse de commandes et diagnostics\n");
    print_string("  - Assistant personnel intégré\n\n");
    
    print_colored("[exemples] EXEMPLES DE QUESTIONS :\n", COLOR_YELLOW);
    print_string("  ai comment optimiser la mémoire ?\n");
    print_string("  ai explique-moi le multitâche\n");
    print_string("  ai que fait cette commande : ls -la\n");
    print_string("  ai résoudre erreur de compilation\n");
    print_string("  ai créer un script automatique\n\n");
    
    print_colored("[modes] MODES D'UTILISATION :\n", COLOR_YELLOW);
    print_string("  1. Mode explicite : ai <question>\n");
    print_string("  2. Mode automatique : question directe (si activé)\n");
    print_string("  3. Mode intégré : aide contextuelle dans les commandes\n\n");
    
    print_colored("[conseils] CONSEILS :\n", COLOR_GREEN);
    print_string("  - Soyez précis dans vos questions\n");
    print_string("  - Mentionnez le contexte si nécessaire\n");
    print_string("  - L'IA apprend de vos interactions\n\n");
    print_string("aihelp ok\n");
}

// Test IA: lance l'IA avec une requete de sante et verifie le code retour
static void cmd_ai_test(shell_context_t* ctx) {
    char* argv[3];
    int rc;
    argv[0] = "ai_assistant";
    argv[1] = "healthcheck";
    argv[2] = 0;
    rc = exec("bin/ai_assistant", argv);
    if (rc != 0) rc = exec("ai_assistant", argv);
    if (rc != 0) {
        print_string("aitest fail\n");
        ctx->last_rc = 1;
        return;
    }
    print_string("aitest ok\n");
    ctx->last_rc = 0;
}

// ==============================================================================
// GESTIONNAIRE DE COMMANDES PRINCIPAL
// ==============================================================================

int execute_builtin_command(shell_context_t* ctx, const char* command, 
                           char args[][128], int arg_count) {
    if (strcmp(command, "help") == 0) {
        cmd_help(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ls") == 0 || strcmp(command, "dir") == 0) {
        cmd_ls(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ps") == 0) {
        cmd_ps(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-metrics") == 0) {
        cmd_task_metrics(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-priority") == 0) {
        cmd_task_priority(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-name") == 0) {
        cmd_task_name(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-capacity") == 0) {
        cmd_task_capacity(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-suspend") == 0) {
        cmd_task_suspend(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-resume") == 0) {
        cmd_task_resume(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "kill-children") == 0) {
        cmd_kill_children(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "children") == 0) {
        cmd_children(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "wait-any-result") == 0) {
        cmd_wait_any_result(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-exit-count") == 0) {
        cmd_child_exit_count(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-delegate") == 0) {
        cmd_task_delegate(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events") == 0) {
        cmd_task_events(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-observe") == 0) {
        cmd_task_events_observe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-clear") == 0) {
        cmd_task_events_clear(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-event") == 0) {
        cmd_task_event(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-forget") == 0) {
        cmd_task_events_forget(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-summary") == 0) {
        cmd_task_summary(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-notify") == 0) {
        cmd_task_events_notify(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-filter") == 0) {
        cmd_task_events_filter(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-notify-status") == 0) {
        cmd_task_events_notify_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-watch") == 0) {
        cmd_task_events_watch_update(ctx, args, arg_count, 1U);
        return 1;
    } else if (strcmp(command, "task-events-unwatch") == 0) {
        cmd_task_events_watch_update(ctx, args, arg_count, 0U);
        return 1;
    } else if (strcmp(command, "task-events-watch-clear") == 0) {
        cmd_task_events_watch_clear(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-watch-status") == 0) {
        cmd_task_events_watch_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-notify-stats") == 0) {
        cmd_task_events_notify_stats(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-notify-stats-clear") == 0) {
        cmd_task_events_notify_stats_clear(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-event-replay") == 0) {
        cmd_task_event_replay(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-priority-child") == 0) {
        cmd_task_priority_child(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-priority-child-status") == 0) {
        cmd_task_priority_child_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-budget") == 0) {
        cmd_task_events_budget(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "task-events-budget-status") == 0) {
        cmd_task_events_budget_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "fat16-list") == 0) {
        cmd_fat16_list(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "fat16-cat") == 0) {
        cmd_fat16_cat(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-result") == 0) {
        cmd_child_result(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-result-any") == 0) {
        cmd_child_result_any(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-results") == 0) {
        cmd_child_results(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-results-forget") == 0) {
        cmd_child_results_forget(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-results-clear") == 0) {
        cmd_child_results_clear(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "child-results-observe") == 0) {
        cmd_child_results_observe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "wait") == 0) {
        cmd_task_wait(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "wait-result") == 0) {
        cmd_wait_result(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "sysinfo") == 0 || strcmp(command, "info") == 0) {
        cmd_sysinfo(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "mem") == 0 || strcmp(command, "memory") == 0) {
        cmd_mem(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "history") == 0) {
        cmd_history(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "term-dump") == 0) {
        /* the visible console grid goes to the serial line (both backends) */
        shell_vga_cmd(2U);
        return 1;
    } else if (strcmp(command, "env") == 0) {
        cmd_env(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "unset") == 0) {
        /* Lot 157: unset NAME... (a name that is not set is not an error) */
        int a;
        ctx->last_rc = 0;
        for (a = 0; a < arg_count; a++) {
            if (!shs_valid_name(args[a])) {
                print_error("unset: nom invalide");
                ctx->last_rc = 1;
                continue;
            }
            unset_env_var(ctx, args[a]);
        }
        return 1;
    } else if (strcmp(command, "true") == 0) {
        ctx->last_rc = 0;
        return 1;
    } else if (strcmp(command, "false") == 0) {
        ctx->last_rc = 1;
        return 1;
    } else if (strcmp(command, "echo") == 0) {
        cmd_echo(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "write") == 0) {
        cmd_write(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "append") == 0) {
        cmd_append(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "touch") == 0) {
        cmd_touch(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "clear") == 0 || strcmp(command, "cls") == 0) {
        cmd_clear(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "pwd") == 0) {
        cmd_pwd(ctx);
        return 1;
    } else if (strcmp(command, "cd") == 0) {
        cmd_cd(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "cat") == 0) {
        cmd_cat(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "grpc-wire") == 0) {
        cmd_grpc_wire(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "web-render") == 0 || strcmp(command, "web-dom") == 0 ||
               strcmp(command, "web-inspect") == 0 || strcmp(command, "web-console") == 0 ||
               strcmp(command, "web-perf") == 0) {
        cmd_web(ctx, command, args, arg_count);
        return 1;
    } else if (strncmp(command, "pm-", 3) == 0 &&
               (strcmp(command, "pm-check") == 0 || strcmp(command, "pm-run") == 0 ||
                strcmp(command, "pm-test") == 0 || strcmp(command, "pm-doc") == 0 ||
                strcmp(command, "pm-disasm") == 0 || strcmp(command, "pm-debug") == 0 ||
                strcmp(command, "pm-compile") == 0 || strcmp(command, "pm-exec") == 0 ||
                strcmp(command, "pm-say") == 0 || strcmp(command, "pm-version") == 0 ||
                strcmp(command, "pm-versions") == 0 || strcmp(command, "pm-edit") == 0 || strcmp(command, "pm-ide") == 0 ||
                strcmp(command, "pm-catalog") == 0 || strcmp(command, "pm-catalog-search") == 0 || strcmp(command, "pm-catalog-fetch") == 0 || strcmp(command, "pm-install") == 0 ||
                strcmp(command, "pm-certify") == 0 || strcmp(command, "pm-verify") == 0 ||
                strcmp(command, "pm-ca-init") == 0 || strcmp(command, "pm-ca-sign") == 0 || strcmp(command, "pm-ca-verify") == 0 ||
                strcmp(command, "pm-cross") == 0 || strcmp(command, "pm-assist") == 0 ||
                strcmp(command, "pm-ca-revoke") == 0 || strcmp(command, "pm-ca-seal") == 0)) {
        cmd_pm(ctx, command, args, arg_count);
        return 1;
    } else if (strcmp(command, "stat") == 0) {
        cmd_stat(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "test") == 0 || strcmp(command, "[") == 0) {
        int n = arg_count;
        if (command[0] == '[' && n > 0 && strcmp(args[n - 1], "]") == 0)
            n--;
        cmd_test(ctx, args, n);
        return 1;
    } else if (strcmp(command, "which") == 0) {
        if (arg_count == 0) {
            print_error("which: commande manquante");
        } else {
            cmd_which(ctx, args[0]);
        }
        return 1;
    } else if (strcmp(command, "exit") == 0 || strcmp(command, "quit") == 0) {
        shell_persist_shutdown();
        cmd_exit(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai") == 0) {
        cmd_ai(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-mode") == 0 || strcmp(command, "aimode") == 0) {
        cmd_ai_mode(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-help") == 0 || strcmp(command, "aihelp") == 0) {
        cmd_ai_help(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-test") == 0 || strcmp(command, "aitest") == 0) {
        cmd_ai_test(ctx);
        return 1;
    } else if (strcmp(command, "mkdir") == 0) {
        cmd_mkdir(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "rmdir") == 0) {
        cmd_rmdir(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "rm") == 0) {
        cmd_rm(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "cp") == 0) {
        cmd_cp(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "mv") == 0) {
        cmd_mv(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "kill") == 0) {
        cmd_kill(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "spawn") == 0) {
        cmd_spawn(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ipc-send") == 0) {
        cmd_ipc_send(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ipc-recv") == 0) {
        cmd_ipc_recv(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-publish") == 0) {
        cmd_service_publish(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-grant") == 0) {
        cmd_service_grant(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-find") == 0) {
        cmd_service_find(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-status") == 0) {
        cmd_service_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-watch") == 0) {
        cmd_service_watch(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "service-event-pull") == 0) {
        cmd_service_event_pull(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "cap-token") == 0) {
        cmd_cap_token(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "id-key") == 0) {
        cmd_id_key(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "spill-drops") == 0) {
        cmd_spill_drops(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "right-token") == 0) {
        cmd_right_token(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "mount-journal-add") == 0) {
        cmd_mount_journal_add(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "mount-journal") == 0) {
        cmd_mount_journal(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-probe") == 0) {
        cmd_vfs_backend_probe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-write-probe") == 0) {
        cmd_vfs_backend_write_probe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-remove-probe") == 0) {
        cmd_vfs_backend_remove_probe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-rename-probe") == 0) {
        cmd_vfs_backend_rename_probe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-grant") == 0) {
        cmd_vfs_grant(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-grant") == 0) {
        cmd_vfs_backend_grant(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-grant-read") == 0) {
        cmd_vfs_backend_grant_read(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-grant-mutate") == 0) {
        cmd_vfs_backend_grant_mutate(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-revoke") == 0) {
        cmd_vfs_backend_revoke(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-status") == 0) {
        cmd_vfs_backend_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-scope") == 0) {
        cmd_vfs_backend_scope(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-observe") == 0) {
        cmd_vfs_backend_observe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-backend-list") == 0) {
        cmd_vfs_backend_list(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-read") == 0) {
        cmd_vfs_read(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-stat") == 0) {
        cmd_vfs_stat(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-mkdir") == 0) {
        cmd_vfs_mkdir(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-rmdir") == 0) {
        cmd_vfs_rmdir(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-list") == 0) {
        cmd_vfs_list(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-list-page") == 0) {
        cmd_vfs_list_page(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-list-observe") == 0) {
        cmd_vfs_list_observe(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-stats") == 0) {
        cmd_vfs_stats(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-mount-add") == 0) {
        cmd_vfs_mount_add(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-mount-remove") == 0) {
        cmd_vfs_mount_remove(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-write") == 0) {
        cmd_vfs_write(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-remove") == 0) {
        cmd_vfs_remove(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "vfs-rename") == 0) {
        cmd_vfs_rename(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "yield") == 0) {
        cmd_yield(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "jobs") == 0) {
        cmd_jobs(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "top") == 0) {
        cmd_top(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "getpid") == 0) {
        cmd_getpid(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ata-debug-crash") == 0) {
        cmd_ata_debug_crash(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ata-status") == 0) {
        cmd_ata_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "devices") == 0) {
        cmd_devices(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "driver-restart") == 0) {
        cmd_driver_restart(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "lspci") == 0) {
        cmd_lspci(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "pci-rescan") == 0) {
        cmd_pci_rescan(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "net-relay-status") == 0) {
        cmd_net_relay_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "net-if") == 0) {
        cmd_net_if(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "http-cache") == 0) {
        /* Lot 73: the HTTP cache of plain GETs: on, off, clear, counters */
        static char text[200];
        (void)ctx;
        if (arg_count >= 1 && strcmp(args[0], "off") == 0) wf_guest_set_cache(0);
        else if (arg_count >= 1 && strcmp(args[0], "on") == 0) wf_guest_set_cache(1);
        else if (arg_count >= 1 && strcmp(args[0], "clear") == 0) wf_cache_init(wf_guest_cache());
        else if (arg_count >= 1 && strcmp(args[0], "save") == 0) {
            static char blob[24 * 1024];
            int n = wf_store_cache_save(wf_guest_cache(), blob, (int)sizeof(blob));
            if (n < 0 || osui_gui_persist_write("/persist/http-cache.txt", blob, n) != 0) {
                print_string("http-cache save error\n"); return 1;
            }
            print_string("http-cache saved\n");
        } else if (arg_count >= 1 && strcmp(args[0], "load") == 0) {
            static char blob[24 * 1024];
            int n = osui_gui_persist_read("/persist/http-cache.txt", blob, (int)sizeof(blob) - 1);
            if (n < 0 || wf_store_cache_load(wf_guest_cache(), blob, n) != 0) {
                print_string("http-cache load error\n"); return 1;
            }
            print_string("http-cache loaded\n");
        } else if (arg_count >= 1) { print_string("usage: http-cache [on|off|clear|save|load]\n"); return 1; }
        wf_cache_text(wf_guest_cache(), text, (int)sizeof(text));
        print_string("http-cache ");
        print_string(wf_guest_cache_on() ? "on " : "off ");
        print_string(text);
        print_string("\n");
        return 1;
    } else if (strcmp(command, "http-keepalive") == 0) {
        /* Lot 72: HTTP keep-alive of the guest fetches (one kept connection) */
        int opened = 0, reused = 0;
        (void)ctx;
        if (arg_count >= 1 && strcmp(args[0], "off") == 0) wf_guest_set_keepalive(0);
        else if (arg_count >= 1 && strcmp(args[0], "on") == 0) wf_guest_set_keepalive(1);
        else if (arg_count >= 1) { print_string("usage: http-keepalive [on|off]\n"); return 1; }
        wf_fetch_conn_stats(&opened, &reused);
        print_string("http-keepalive ");
        print_string(wf_guest_keepalive() ? "on" : "off");
        print_string(" opened "); print_int(opened);
        print_string(" reused "); print_int(reused);
        print_string(" unsolicited "); print_int(wf_fetch_unsolicited());
        print_string("\n");
        return 1;
    } else if (strcmp(command, "tls-suite") == 0) {
        /* Lot 72: offer one TLS suite only (diagnostics), or every suite */
        int i;
        (void)ctx;
        if (arg_count >= 1 && strcmp(args[0], "auto") == 0) wf_guest_set_tls_suite(0);
        else if (arg_count >= 1) {
            uint16_t id = wf_tls_suite_by_name(args[0]);
            if (!id) { print_string("tls-suite error unknown suite "); print_string(args[0]); print_string("\n"); return 1; }
            wf_guest_set_tls_suite(id);
        }
        print_string("tls-suite ");
        print_string(wf_guest_tls_suite() ? wf_tls_suite_name(wf_guest_tls_suite()) : "auto");
        print_string(" offered");
        for (i = 0; i < wf_tls_suite_count(); i++) {
            uint16_t id = wf_tls_suite_at(i);
            if (wf_guest_tls_suite() && id != wf_guest_tls_suite()) continue;
            print_string(" "); print_string(wf_tls_suite_name(id));
        }
        print_string("\n");
        return 1;
    } else if (strcmp(command, "web-anim") == 0) {
        /* Lot 73: animated images of the shown page: advance them to now,
         * then one line per animation (frame shown, plays, loop, delays) */
        static char text[1024];
        (void)ctx; (void)args; (void)arg_count;
        print_string("web-anim changed "); print_int(shell_page_anim_tick());
        print_string(" frames_shown "); print_int((int)shell_page_anim_changes());
        print_string("\n");
        shell_page_anim_text(text, (int)sizeof(text));
        print_string(text);
        return 1;
    } else if (strcmp(command, "web-images") == 0) {
        /* Lot 72: images of fetched pages on / off, and the counters of
         * the last section shown (wf_webimg) */
        const wf_webimg_stats_t* st = shell_page_image_stats();
        (void)ctx;
        if (arg_count >= 1 && strcmp(args[0], "off") == 0) shell_page_images(0);
        else if (arg_count >= 1 && strcmp(args[0], "on") == 0) shell_page_images(1);
        else if (arg_count >= 1) { print_string("usage: web-images [on|off]\n"); return 1; }
        print_string("web-images ");
        print_string(shell_page_images_on() ? "on" : "off");
        print_string(" found "); print_int(st->found);
        print_string(" shown "); print_int(st->shown);
        print_string(" fetched "); print_int(st->fetched);
        print_string(" reused "); print_int(st->reused);
        print_string(" failed "); print_int(st->failed);
        print_string(" skipped "); print_int(st->skipped);
        print_string(" scaled "); print_int(st->scaled);
        print_string(" animated "); print_int(st->animated);
        print_string(" frames "); print_int(st->anim_frames);
        print_string(" anim_cut "); print_int(st->anim_cut);
        if (st->last_err[0]) { print_string(" last_error "); print_string(st->last_err); }
        print_string("\n");
        return 1;
    } else if (strcmp(command, "web-read") == 0) {
        /* Lot 85: plain text of the open page. Same reader the GUI uses. */
        static char art[4096];
        (void)ctx; (void)arg_count; (void)args;
        (void)shell_page_article(art, (int)sizeof(art));
        print_string(art);
        return 1;
    } else if (strcmp(command, "js") == 0 || strcmp(command, "web-js") == 0) {
        /* Lot 113 (US-031): the JavaScript subset; same code as the GUI
         * input line (osui_gui_web_command -> wf_jsweb_command). Words are
         * joined back with one blank; the interactive line keeps its text
         * as typed (see handle_line). */
        static char line[MAX_COMMAND_LENGTH], out[4096];
        int i, n = 0;
        (void)ctx;
        for (i = 0; command[i] && n < (int)sizeof(line) - 1; i++) line[n++] = command[i];
        for (i = 0; i < arg_count; i++) {
            int j;
            if (n < (int)sizeof(line) - 1) line[n++] = ' ';
            for (j = 0; args[i][j] && n < (int)sizeof(line) - 1; j++) line[n++] = args[i][j];
        }
        line[n] = 0;
        (void)osui_gui_web_command(line, out, (int)sizeof(out));
        print_string(out);
        return 1;
    } else if (strcmp(command, "web-open") == 0 || strcmp(command, "web-load") == 0 || strcmp(command, "web-forms") == 0 || strcmp(command, "web-section") == 0 || strcmp(command, "web-input") == 0 || strcmp(command, "web-submit") == 0 || strcmp(command, "web-preview") == 0 || strcmp(command, "web-fill") == 0 || strcmp(command, "web-css") == 0 || strcmp(command, "web-find") == 0 ||
               strcmp(command, "web-fclick") == 0 || strcmp(command, "web-fkey") == 0 || strcmp(command, "web-ftype") == 0 ||
               strcmp(command, "web-fstate") == 0 || strcmp(command, "web-scroll") == 0 || strcmp(command, "web-bscroll") == 0 ||
               strcmp(command, "web-links") == 0 || strcmp(command, "web-follow") == 0) {
        /* Lot 71: same code as the GUI input line (osui_gui_web_command);
         * Lot 74: the forms of the rendered page too */
        static char line[400], out[4096];
        int i, n = 0;
        (void)ctx;
        for (i = 0; command[i] && n < (int)sizeof(line) - 1; i++) line[n++] = command[i];
        for (i = 0; i < arg_count; i++) {
            int j;
            if (n < (int)sizeof(line) - 1) line[n++] = ' ';
            for (j = 0; args[i][j] && n < (int)sizeof(line) - 1; j++) line[n++] = args[i][j];
        }
        line[n] = 0;
        (void)osui_gui_web_command(line, out, (int)sizeof(out));
        print_string(out);
        return 1;
    } else if (strcmp(command, "ui-scale") == 0 || strcmp(command, "text-size") == 0 || strcmp(command, "ui-font") == 0 || strcmp(command, "ui-layout") == 0) {
        /* Lot 68: one text scale for the console and the GUI */
        char line[160], out[256];
        int i, n = 0;
        (void)ctx;
        for (i = 0; command[i] && n < (int)sizeof(line) - 1; i++) line[n++] = command[i];
        for (i = 0; i < arg_count; i++) {
            int j;
            if (n < (int)sizeof(line) - 1) line[n++] = ' ';
            for (j = 0; args[i][j] && n < (int)sizeof(line) - 1; j++) line[n++] = args[i][j];
        }
        line[n] = 0;
        out[0] = 0;
        osui_gui_set_fs_io(&shell_fs_io);
        (void)osui_gui_scale_command(line, out, (int)sizeof(out));
        print_string(out);
        print_string("\n");
        return 1;
    } else if (strcmp(command, "net-wire-status") == 0) {
        cmd_net_wire_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "img-info") == 0) {
        cmd_img_info(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "gui-help") == 0) {
        /* Lot 45: the desktop slash programs, from the dispatch table */
        print_string("gui-help ok programmes slash du bureau:\n");
        (void)osui_par_slash_list(print_string);
        ctx->last_rc = 0;
        return 1;
    } else if (strcmp(command, "uptime") == 0) {
        cmd_uptime(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "date") == 0) {
        cmd_date(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "rtc-check") == 0) {
        cmd_rtc_check(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "whoami") == 0) {
        cmd_whoami(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "alias") == 0) {
        cmd_alias(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "unalias") == 0) {
        cmd_unalias(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "export") == 0) {
        cmd_export(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "grep") == 0) {
        shell_lines_cmd(ctx, shln_lookup("grep"), args, arg_count);   /* Lot 157 */
        return 1;
    } else if (strcmp(command, "wc") == 0) {
        shell_lines_cmd(ctx, shln_lookup("wc"), args, arg_count);   /* Lot 157 */
        return 1;
    } else if (strcmp(command, "gzip") == 0) {
        cmd_gz(ctx, SHZ_GZIP, args, arg_count);
        return 1;
    } else if (strcmp(command, "bc") == 0) {
        /* Lot 156: bc FICHIER, or cmd | bc (shell_bc.c) */
        ctx->last_rc = shbc_run(&shell_fs_io, ctx->current_dir, args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (shed_lookup(command) >= 0) {
        /* Lot 157: ed, patch, pr and csplit (shell_edit.c); ed and patch
         * read their script or diff from /dev/stdin (cmd | ed FILE) */
        char utc[16], date[20];
        const char *d = 0;
        if (sys_rtc_utc(utc) == 0) {
            static const int pos[16] = { 0, 1, 2, 3, -1, 4, 5, -1, 6, 7, -2, 8, 9, -3, 10, 11 };
            int k;
            for (k = 0; k < 16; k++)
                date[k] = pos[k] >= 0 ? utc[pos[k]] : pos[k] == -2 ? ' ' : pos[k] == -3 ? ':' : '-';
            date[16] = 0;
            d = date;
        }
        ctx->last_rc = shed_run(&shell_fs_io, ctx->current_dir, shed_lookup(command), args, arg_count, d,
                                print_string, shz_print_err);
        return 1;
    } else if (shpx_lookup(command) >= 0) {
        /* Lot 157: fmt shuf sum hexdump basenc look truncate dd yes
         * (shell_posix.c); without a file they read /dev/stdin */
        ctx->last_rc = shpx_run(&shell_fs_io, ctx->current_dir, shpx_lookup(command), args, arg_count,
                                sys_ticks() * 2654435761U + 1U, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "jq") == 0) {
        /* Lot 158: RFC 8259 JSON parser & jq filter (shell_json.c) */
        ctx->last_rc = shjson_cli(&shell_fs_io, ctx->current_dir, args, arg_count,
                                  g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "csv") == 0) {
        /* Lot 158: RFC 4180 CSV/TSV query, sort, stats & JSON export (shell_csv.c) */
        ctx->last_rc = shcsv_cli(&shell_fs_io, ctx->current_dir, args, arg_count,
                                 g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "envsubst") == 0) {
        /* Lot 158: environment variable substitution (shell_pipeutil.c) */
        ctx->last_rc = shpu_envsubst(shell_var_get, ctx, args, arg_count,
                                     g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "colrm") == 0) {
        /* Lot 158: remove character columns from stdin (shell_pipeutil.c) */
        ctx->last_rc = shpu_colrm(args, arg_count, g_pipe_in, g_pipe_in_len,
                                  print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "sponge") == 0) {
        /* Lot 158: soak up stdin and write to file (shell_pipeutil.c) */
        ctx->last_rc = shpu_sponge(&shell_fs_io, ctx->current_dir, args, arg_count,
                                   g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "semver") == 0) {
        /* Lot 158: SemVer 2.0.0 parse/cmp/bump/sort (shell_pipeutil.c) */
        ctx->last_rc = shpu_semver(args, arg_count, g_pipe_in, g_pipe_in_len,
                                   print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "ini") == 0) {
        /* Lot 158: INI config reader/editor & JSON export (shell_pipeutil.c) */
        ctx->last_rc = shpu_ini(&shell_fs_io, ctx->current_dir, args, arg_count,
                                g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "diff3") == 0) {
        /* Lot 158: 3-way merge (shell_diff3.c) */
        ctx->last_rc = shd3_cli(&shell_fs_io, ctx->current_dir, args, arg_count,
                                print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "diffstat") == 0) {
        /* Lot 158: unified diff histogram summary (shell_diff3.c) */
        ctx->last_rc = shd3_diffstat_cli(&shell_fs_io, ctx->current_dir, args, arg_count,
                                         g_pipe_in, g_pipe_in_len, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "cronexpr") == 0) {
        /* Lot 158: POSIX cron expression parser & next-run calculator (shell_cron.c) */
        ctx->last_rc = shcron_cli(args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "urlparse") == 0) {
        /* Lot 158: RFC 3986 URL parser & query tool (shell_cron.c) */
        ctx->last_rc = shurl_cli(args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "xargs") == 0) {
        /* Lot 157: xargs [-n N] [-L N] [-I S] [-d C] [-0] [-t] [-r] [-s N] [-x]
         * [CMD [ARG...]]: items from the standard input, every built line
         * back through handle_line (shell_xargs.c) */
        static shx_opts_t xo;
        char xerr[96];
        int at = 0;
        if (shx_parse(args, arg_count, &xo, &at, xerr, (int)sizeof(xerr)) != 0) {
            shz_print_err(xerr); shz_print_err("\n");
            ctx->last_rc = 1;
            return 1;
        }
        if (!g_pipe_in) {
            shz_print_err("xargs: entree standard absente (utiliser cmd | xargs ...)\n");
            ctx->last_rc = 1;
            return 1;
        }
        g_xargs_ctx = ctx;
        ctx->last_rc = shx_run(&xo, args, arg_count, at, g_pipe_in, g_pipe_in_len, shell_xargs_line, 0,
                               print_string, shz_print_err);
        return 1;
    } else if (strcmp(command, "tee") == 0) {
        /* Lot 156: tee [-a] FICHIER... in a pipeline (shell_pipe.c) */
        ctx->last_rc = shpipe_tee(&shell_fs_io, ctx->current_dir, args, arg_count, g_pipe_in, g_pipe_in_len,
                                  print_string, shz_print_err);
        return 1;
    } else if (shsm_lookup(command) >= 0) {
        /* Lot 156: md5sum, sha1sum, cksum, expand, unexpand, base32 (shell_sum.c) */
        ctx->last_rc = shsm_run(&shell_fs_io, ctx->current_dir, shsm_lookup(command), args, arg_count,
                                print_string, shz_print_err);
        return 1;
    } else if (shsp_lookup(command) >= 0) {
        /* Lot 155: split and tsort (shell_split.c) */
        ctx->last_rc = shsp_run(&shell_fs_io, ctx->current_dir, shsp_lookup(command), args, arg_count,
                                print_string, shz_print_err);
        return 1;
    } else if (shawk_lookup(command) >= 0) {
        /* Lot 155: integer awk (shell_awk.c, regexes from shell_sed.c) */
        g_awk_ctx = ctx;
        shawk_set_cmd(shell_awk_cmd);
        shawk_set_pipe(shell_awk_pipe);
        ctx->last_rc = shawk_run(&shell_fs_io, ctx->current_dir, args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (shmr_lookup(command) >= 0) {
        /* Lot 155: printf, od, strings, cal, column, join, numfmt (shell_more.c) */
        ctx->last_rc = shmr_run(&shell_fs_io, ctx->current_dir, shmr_lookup(command), args, arg_count,
                                print_string, shz_print_err);
        return 1;
    } else if (shsed_lookup(command) >= 0) {
        /* Lot 155: sed with a bounded POSIX regex engine (shell_sed.c) */
        ctx->last_rc = shsed_run(&shell_fs_io, ctx->current_dir, args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (shcl_lookup(command) >= 0) {
        /* Lot 155: expr, calc, factor (shell_calc.c), 32-bit checked */
        ctx->last_rc = shcl_run(shcl_lookup(command), args, arg_count, print_string, shz_print_err);
        return 1;
    } else if (shfd_lookup(command) >= 0) {
        /* Lot 155: find, du, tree, basename, dirname, realpath (shell_find.c) */
        ctx->last_rc = shfd_run(&shell_fs_io, ctx->current_dir, shfd_lookup(command), args, arg_count,
                                print_string, shz_print_err);
        return 1;
    } else if (shtx_lookup(command) >= 0) {
        /* Lot 155: text tools (shell_text.c), same code for the explorer */
        cmd_text(ctx, shtx_lookup(command), args, arg_count);
        return 1;
    } else if (strcmp(command, "gunzip") == 0) {
        cmd_gz(ctx, SHZ_GUNZIP, args, arg_count);
        return 1;
    } else if (strcmp(command, "zcat") == 0) {
        cmd_gz(ctx, SHZ_ZCAT, args, arg_count);
        return 1;
    } else if (strcmp(command, "tar") == 0) {
        cmd_tar(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "zip") == 0) {
        cmd_zip(ctx, SHZIP_ZIP, args, arg_count);
        return 1;
    } else if (strcmp(command, "unzip") == 0) {
        cmd_zip(ctx, SHZIP_UNZIP, args, arg_count);
        return 1;
    } else if (strcmp(command, "sort") == 0) {
        shell_lines_cmd(ctx, shln_lookup("sort"), args, arg_count);   /* Lot 157 */
        return 1;
    } else if (strcmp(command, "head") == 0) {
        shell_lines_cmd(ctx, shln_lookup("head"), args, arg_count);   /* Lot 157 */
        return 1;
    } else if (strcmp(command, "tail") == 0) {
        shell_lines_cmd(ctx, shln_lookup("tail"), args, arg_count);   /* Lot 157 */
        return 1;
    } else if (strcmp(command, "ai-stats") == 0 || strcmp(command, "aistats") == 0) {
        cmd_ai_stats(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "rc") == 0) {
        cmd_rc(ctx);
        return 1;
    } else if (strcmp(command, "ai-provider") == 0) {
        cmd_ai_provider(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-model") == 0) {
        cmd_ai_model(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-runtime") == 0) {
        cmd_ai_runtime(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-continue") == 0) {
        cmd_ai_continue(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-credential") == 0) {
        cmd_ai_credential(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-acquire") == 0) {
        cmd_ai_acquire(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-peer-listen") == 0) {
        cmd_ai_peer_listen(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-peer-accept") == 0) {
        cmd_ai_peer_accept(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-peer-tls-poll") == 0) {
        cmd_ai_peer_tls_poll(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-metier") == 0) {
        cmd_ai_metier(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-tls-poll") == 0) {
        cmd_ai_tls_poll(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-request") == 0) {
        cmd_ai_request(ctx, args, arg_count, 0U);
        return 1;
    } else if (strcmp(command, "ai-stream-request") == 0) {
        cmd_ai_request(ctx, args, arg_count, 1U);
        return 1;
    } else if (strcmp(command, "ai-text-poll") == 0) {
        cmd_ai_text_poll(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-sse-poll") == 0) {
        cmd_ai_sse_poll(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-next") == 0) {
        cmd_ai_next(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "ai-close") == 0) {
        cmd_ai_close(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "net-status") == 0) {
        cmd_net_status(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "logout") == 0) {
        cmd_exit(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "reboot") == 0) {
        shell_persist_shutdown();
        cmd_reboot(ctx, args, arg_count);
        return 1;
    } else if (strcmp(command, "shutdown") == 0) {
        shell_persist_shutdown();
        cmd_shutdown(ctx, args, arg_count);
        return 1;
    }
    
    return 0; // Commande non trouvée
}

static int shell_cmd_known(const char *name);
/* Lot 157: a known command first (web-open URL?q=1 included) is never a
 * question; a '?' inside a word or a URL is not a question mark
 * (shell_util.c shell_is_question). */
int is_question(const char* input) {
    char first[64];
    int i = 0, k = 0;
    if (!input) return 0;
    while (input[i] == ' ' || input[i] == '\t') i++;
    while (input[i] && input[i] != ' ' && input[i] != '\t' && k < (int)sizeof(first) - 1) first[k++] = input[i++];
    first[k] = 0;
    return shell_is_question(input, k > 0 && shell_cmd_known(first));
}

// ==============================================================================
// BOUCLE PRINCIPALE DU SHELL
// ==============================================================================

// Renvoie le nom de base du chemin (après le dernier '/')
static const char* get_basename(const char* path) {
    if (!path || path[0] == '\0') return "/";
    const char* end = path;
    // Aller à la fin
    while (*end) end++;
    // Sauter éventuels '/'
    while (end > path && *(end - 1) == '/') end--;
    if (end == path) return "/";
    // Chercher le dernier '/'
    const char* p = end;
    while (p > path && *(p - 1) != '/') p--;
    if (p == end) return "/"; // chemin composé uniquement de '/'
    return p;
}

void display_prompt(shell_context_t* ctx) {
    /* One write: a kernel line printed by another task (PCI inventory,
     * driver claims) can land before or after the prompt, never inside
     * it, so the harness needle "ESC[0m : " stays whole. */
    const char* folder = get_basename(ctx->current_dir);
    char line[160];
    int n = 0, k;
    const char* parts[4];
    parts[0] = COLOR_BRIGHT; parts[1] = folder; parts[2] = COLOR_RESET; parts[3] = " : ";
    for (k = 0; k < 4; k++) {
        const char* q = parts[k];
        while (*q && n < (int)sizeof(line) - 1) line[n++] = *q++;
    }
    line[n] = 0;
    print_string(line);
}

/* SYS_VGA_BLIT small commands (kernel/syscall/syscall.c). */
static int shell_vga_cmd(unsigned int what) {
    int rc;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_VGA_BLIT), "b"(what));
    return rc;
}

/* The desktop ended to show this same console in a VBE window: run the
 * line typed on the desktop here, at the real prompt. */
static void shell_after_gui(shell_context_t *ctx) {
    static char pending[MAX_COMMAND_LENGTH];
    if (!osui_gui_term_requested()) return;
    print_string("Terminal du bureau: c'est la console MOHHDY. gui revient au bureau, console au mode texte.\n");
    if (osui_gui_take_pending(pending, (int)sizeof(pending)) && pending[0]) {
        print_string("MOHHDY> ");
        print_string(pending);
        print_string("\n");
        handle_line(ctx, pending);
    }
}

/* console / gui-exit typed in the terminal window go back to text mode. */
static void shell_term_leave_if(const char *cmd) {
    if (!cmd) return;
    if (strcmp(cmd, "console") != 0 && strcmp(cmd, "gui-exit") != 0 && strcmp(cmd, "/console") != 0) return;
    if (shell_vga_cmd(3U) != 1) return;
    osui_gui_ack_leave();
    shell_vga_cmd(0U);
    print_string("osui gui exit chrome=text prompt=MOHHDY>\n");
}

/* UX5 rights model of the desktop tools: a command of the shell registry
 * (the builtins of this file or the generated list) may run from a
 * window. osui_tool_cmd_check still refuses metacharacters and the
 * terminal-only commands; the kernel then checks the rights exactly as
 * for a typed command, since the window runs in this same task. */
static int shell_cmd_known(const char *name) {
    return is_builtin(name) || osui_guest_command_known(name);
}

/* UX4 desktop tool apps (osui_tools.c): the same command handlers as the
 * terminal, output captured (osui_tool_cmd_check, see above). */
static int shell_app_run(const char *cmd, char *out, int max) {
    static char line[160];
    int i;
    if (!cmd || !out || max <= 1 || g_cap_buf || !g_live_ctx || osui_tool_cmd_check(cmd, shell_cmd_known) != OSUI_CMD_OK) return -1;
    for (i = 0; cmd[i] && i < (int)sizeof(line) - 1; i++) line[i] = cmd[i];
    line[i] = 0;
    shell_cap_open(out, max);
    handle_line(g_live_ctx, line);
    return shell_cap_close(out, max);
}

/* One GPT-2 step for the chat window: GGUF streams piece by piece
 * (generate, then continue); the FP32 checkpoint answers in one call. */
static int shell_ai_step(const char *prompt, int first, char *piece, int max) {
    const char *m = g_live_ctx ? ai_model_name(g_live_ctx) : "";
    if (!strstr(m, "gpt2")) return -1;
    if (strstr(m, ".gguf")) return first ? sys_gpt2_gguf_generate(prompt, piece, max) : sys_gpt2_gguf_continue(piece, max);
    if (!first) return 0;
    return sys_gpt2_generate(prompt, piece, max);
}

/* UX5: SYS_HEAP_GROW behind umalloc (userspace/umalloc.c). */
static int shell_heap_grow(unsigned want) {
    int rc;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_HEAP_GROW), "b"(want) : "memory");
    return rc;
}

static int shell_clip_put(const char *text, int len) {
    int rc;
    if (len > OS_CLIP_MAX) len = OS_CLIP_MAX;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_CLIPBOARD), "b"(OS_CLIP_SET), "c"(text), "d"(len) : "memory");
    return rc;
}

static int shell_clip_take(char *out, int max) {
    int rc;
    if (max > OS_CLIP_MAX + 1) max = OS_CLIP_MAX + 1;
    asm volatile("int $0x80" : "=a"(rc) : "a"(SYS_CLIPBOARD), "b"(OS_CLIP_GET), "c"(out), "d"(max) : "memory");
    return rc < 0 ? 0 : rc;
}

static const char *shell_ai_model(void) { return g_live_ctx ? ai_model_name(g_live_ctx) : ""; }

static int shell_screen(int *w, int *h) {
    int v = shell_vga_cmd(4U);
    if (v <= 0) return -1;
    *w = (v >> 16) & 0xFFFF;
    *h = v & 0xFFFF;
    return 0;
}

/* Lot 156: the runner of awk's cmd | getline and system(): the command
 * line goes through handle_line (the one shell code path, console and
 * GUI terminal) with the shell's own printed text captured into out.
 * The capture of an enclosing window run is saved and restored. Window
 * commands (/...) are refused; awk inside awk is refused by shawk_run.
 * Lot 157: programs the command runs (initrd ELFs) print into out too
 * and read the pipe input (shell_stage_begin). */
/* Lot 157: a spawned program (an ELF of the initrd) of a pipeline stage
 * reads the stage input (SYS_STDIN_READ, SYS_GETS) and prints into the
 * kernel capture, which shell_cap_drain copies into the stage buffer.
 * The shell opens the kernel capture for the stage when no window run
 * holds it; inside a window run it reuses the open one, after moving what
 * was printed before into the window's own buffer. */
static int shell_stage_begin(int pass) {
    int own = 0;
    if (g_outcap_on) shell_cap_drain();
    else if (sys_out_capture(pass ? OS_OUTCAP_BEGIN_PASS : OS_OUTCAP_BEGIN, 0, 0) == 0) { own = 1; g_outcap_on = 1; }
    if (g_outcap_on)
        (void)sys_out_capture(OS_OUTCAP_INPUT, g_pipe_in ? (void*)g_pipe_in : (void*)"",
                              g_pipe_in ? (unsigned int)g_pipe_in_len : 0U);
    return own;
}

static void shell_stage_end(int own) {
    if (!g_outcap_on) return;
    shell_cap_drain();
    if (own) {
        (void)sys_out_capture(OS_OUTCAP_END, 0, 0);
        g_outcap_on = 0;
    } else {
        (void)sys_out_capture(OS_OUTCAP_INPUT, 0, 0);
    }
}

static int shell_awk_cmd(const char *cmd, char *out, int cap) {
    char line[MAX_COMMAND_LENGTH];
    char *sv_buf = g_cap_buf;
    int sv_n = g_cap_n, sv_max = g_cap_max, sv_rc, rc, i, own;
    if (!g_awk_ctx || cap < 2) return -1;
    while (*cmd == ' ') cmd++;
    if (*cmd == '/') { strcpy(out, "awk: commande de fenetre refusee\n"); return 2; }
    for (i = 0; cmd[i] && i < MAX_COMMAND_LENGTH - 1; i++) line[i] = cmd[i];
    line[i] = 0;
    sv_rc = g_awk_ctx->last_rc;
    g_awk_ctx->last_rc = 0;
    own = shell_stage_begin(0);
    g_cap_buf = out; g_cap_n = 0; g_cap_max = cap;
    g_hist_off++;
    handle_line(g_awk_ctx, line);
    g_hist_off--;
    shell_stage_end(own);
    out[g_cap_n] = 0;
    g_cap_buf = sv_buf; g_cap_n = sv_n; g_cap_max = sv_max;
    rc = g_awk_ctx->last_rc;
    g_awk_ctx->last_rc = sv_rc;
    return rc;
}

/* Lot 156: print | cmd of awk: cmd runs with the text awk printed to it
 * as its standard input (a filter gets /dev/stdin appended) */
/* Lot 157: grep, head, tail, sort and wc (shell_lines.c) read the stage
 * before them when they name no file, as POSIX tools do, so the pipeline
 * does not append /dev/stdin to them (wc -l then prints no file name) */
static int shell_stage_wants_stdin(const char *line) {
    char w[64];
    shpipe_first_word(line, w, (int)sizeof(w));
    if (shln_lookup(w) >= 0 && !strstr(line, " -r")) return 0;
    return shpipe_wants_input(line);
}

static int shell_awk_pipe(const char *cmd, const char *in, int n, char *out, int cap) {
    static char line[SHPIPE_LINE_MAX + 16];
    const char *sv_in = g_pipe_in;
    int sv_len = g_pipe_in_len, rc, k;
    for (k = 0; cmd[k] && k < SHPIPE_LINE_MAX - 1; k++) line[k] = cmd[k];
    line[k] = 0;
    if (shell_stage_wants_stdin(line)) strcpy(line + k, " " SHPIPE_STDIN);
    g_pipe_in = in; g_pipe_in_len = n;
    rc = shell_awk_cmd(line, out, cap);
    g_pipe_in = sv_in; g_pipe_in_len = sv_len;
    return rc;
}

/* Lot 157: a stage may name a program of the initrd (as typed, or bin/w),
 * the same lookup as the external command path of handle_line */
static int shell_prog_exists(const char *w) {
    os_dirent_t st;
    char p[MAX_PATH_LENGTH];
    int k;
    if (!w[0] || strlen(w) > 60) return 0;
    for (k = 0; w[k]; k++) if (w[k] == ' ' || w[k] == '|') return 0;
    if (sys_stat(w, &st) == 0 && st.flags == OS_DIRENT_FILE) return 1;
    strcpy(p, "/bin/");
    strcat(p, w);
    return sys_stat(p, &st) == 0 && st.flags == OS_DIRENT_FILE;
}

/* Lot 156: a pipeline when every stage starts with a known command (or
 * tee); 2: a broken pipeline to report; 0: not a pipeline (calc 5|3) */
static char g_pl_stages[SHPIPE_STAGES_MAX][SHPIPE_LINE_MAX];
static int shell_pipe_kind(const char *line, int *n, int *err) {
    char w[64];
    int i, rc;
    *err = 0;
    if (g_pipe_depth || !shpipe_has_pipe(line)) return 0;
    rc = shpipe_split(line, g_pl_stages, SHPIPE_STAGES_MAX, n);
    if (rc == SHPIPE_E_OR) return 0;
    if (rc < 0) {
        shpipe_first_word(line, w, (int)sizeof(w));
        *err = rc;
        return shell_cmd_known(w) ? 2 : 0;
    }
    for (i = 0; i < *n; i++) {
        shpipe_first_word(g_pl_stages[i], w, (int)sizeof(w));
        if (!shell_cmd_known(w) && !shell_prog_exists(w)) return 0;
    }
    return 1;
}

/* Lot 158: SYS_PIPE (166) wrappers and concurrent ELF pipeline callbacks */
static int sh_sys_pipe4(uint32_t op, uint32_t a1, uint32_t a2, uint32_t a3) {
    int r;
    asm volatile("int $0x80" : "=a"(r) : "a"(SYS_PIPE), "b"(op), "c"(a1), "d"(a2), "S"(a3) : "memory");
    return r;
}
static int sh_st_create(void *c) { (void)c; return sh_sys_pipe4(OS_PIPE_CREATE, 0U, 0U, 0U); }
static int sh_st_close_r(void *c, int id) { (void)c; return sh_sys_pipe4(OS_PIPE_CLOSE_READ, (uint32_t)id, 0U, 0U); }
static int sh_st_close_w(void *c, int id) { (void)c; return sh_sys_pipe4(OS_PIPE_CLOSE_WRITE, (uint32_t)id, 0U, 0U); }
static int sh_st_bind(void *c, int in_id, int out_id) { (void)c; return sh_sys_pipe4(OS_PIPE_BIND_NEXT, (uint32_t)in_id, (uint32_t)out_id, 0U); }
static int sh_st_read(void *c, int id, char *dst, int max) { (void)c; return sh_sys_pipe4(OS_PIPE_READ, (uint32_t)id, (uint32_t)dst, (uint32_t)max); }
static int sh_st_write(void *c, int id, const char *src, int len) { (void)c; return sh_sys_pipe4(OS_PIPE_WRITE, (uint32_t)id, (uint32_t)src, (uint32_t)len); }
static int sh_st_status(void *c, int id, os_pipe_status_t *out) { (void)c; return sh_sys_pipe4(OS_PIPE_STATUS, (uint32_t)id, (uint32_t)out, 0U); }
static int sh_st_destroy(void *c, int id) { (void)c; return sh_sys_pipe4(OS_PIPE_DESTROY, (uint32_t)id, 0U, 0U); }
static int sh_st_nonblock(void *c, int id, int nb) { (void)c; return sh_sys_pipe4(OS_PIPE_SET_NONBLOCK, (uint32_t)id, (uint32_t)nb, 0U); }
static void sh_st_yield(void *c) { (void)c; asm volatile("int $0x80" : : "a"(SYS_YIELD) : "memory"); }
static void sh_st_emit(void *c, const char *buf, int len) {
    char tmp[513];
    int i, take = len > 512 ? 512 : len;
    (void)c;
    for (i = 0; i < take; i++) tmp[i] = buf[i];
    tmp[take] = 0;
    print_string(tmp);
}
static int sh_st_spawn(void *c, const char *stage_line) {
    static char argv_buf[SHSTREAM_MAX_ARGV][SHSTREAM_ARG_LEN];
    static char *sargv[SHSTREAM_MAX_ARGV + 2];
    static char alt0[80];
    int argc, i, pid;
    (void)c;
    argc = shstream_parse_argv(stage_line, argv_buf, SHSTREAM_MAX_ARGV);
    if (argc <= 0) return -1;
    for (i = 0; i < argc; i++) sargv[i] = argv_buf[i];
    sargv[argc] = 0;
    pid = spawn(argv_buf[0], sargv);
    if (pid < 0 && pid != OS_TASK_CHILD_LIMIT) {
        alt0[0] = 'b'; alt0[1] = 'i'; alt0[2] = 'n'; alt0[3] = '/';
        for (i = 0; argv_buf[0][i] && i < 70; i++) alt0[4 + i] = argv_buf[0][i];
        alt0[4 + i] = 0;
        pid = spawn(alt0, sargv);
    }
    return pid;
}
static const shstream_ops_t g_shstream_ops = {
    sh_st_create, sh_st_close_r, sh_st_close_w, sh_st_bind,
    sh_st_read, sh_st_write, sh_st_status, sh_st_destroy,
    sh_st_nonblock, sh_st_spawn, sh_st_yield, sh_st_emit
};

/* Lot 156/158: runs the stages in order; contiguous runs of 2+ spawned Ring 3
 * ELF programs run concurrently over streaming kernel pipes (SYS_PIPE 166)
 * without the 16 KiB stage cap. Single built-in stages keep the 16 KiB buffer. */
static char g_pl_buf[2][SHPIPE_BUF_MAX];
static void shell_run_pipeline(shell_context_t* ctx, int n) {
    g_awk_ctx = ctx;
    static char line[SHPIPE_LINE_MAX + 16];
    int is_elf[SHPIPE_STAGES_MAX];
    int i, cur = 0, k;
    const char *in = 0;
    int in_len = 0;
    for (i = 0; i < n && i < SHPIPE_STAGES_MAX; i++) {
        char w[64];
        shpipe_first_word(g_pl_stages[i], w, (int)sizeof(w));
        is_elf[i] = (!shell_cmd_known(w) && shell_prog_exists(w)) ? 1 : 0;
    }
    g_pipe_depth++;
    for (i = 0; i < n; i++) {
        /* Lot 158: if i starts a run of 2..4 consecutive ELF stages, stream them concurrently */
        if (i + 1 < n && is_elf[i] && is_elf[i + 1]) {
            int j = i + 1;
            int cnt, src_has_in = (i > 0) ? 1 : 0;
            shstream_stats_t st;
            while (j + 1 < n && is_elf[j + 1] && (j - i + 1) < 4) j++;
            cnt = j - i + 1;
            if (j < n - 1) {
                if (shstream_run(&g_shstream_ops, ctx, &g_pl_stages[i], cnt,
                                 src_has_in, in, in_len, g_pl_buf[cur], SHPIPE_BUF_MAX, &st) != 0) {
                    print_error("pipeline: erreur tube noyau");
                    ctx->last_rc = 1;
                    break;
                }
                if (st.truncated) print_error("pipeline: sortie tronquee (16 Kio)");
                in = g_pl_buf[cur];
                in_len = strlen(g_pl_buf[cur]);
                cur ^= 1;
            } else {
                if (shstream_run(&g_shstream_ops, ctx, &g_pl_stages[i], cnt,
                                 src_has_in, in, in_len, 0, 0, &st) != 0) {
                    print_error("pipeline: erreur tube noyau");
                    ctx->last_rc = 1;
                    break;
                }
                ctx->last_rc = 0;
            }
            i = j;
            continue;
        }
        for (k = 0; g_pl_stages[i][k]; k++) line[k] = g_pl_stages[i][k];
        line[k] = 0;
        if (i > 0 && shell_stage_wants_stdin(line)) strcpy(line + k, " " SHPIPE_STDIN);
        g_pipe_in = in;
        g_pipe_in_len = in_len;
        if (i < n - 1) {
            int len;
            (void)shell_awk_cmd(line, g_pl_buf[cur], SHPIPE_BUF_MAX);
            len = strlen(g_pl_buf[cur]);
            if (len >= SHPIPE_BUF_MAX - 1) print_error("pipeline: sortie tronquee (16 Kio)");
            in = g_pl_buf[cur];
            in_len = len;
            cur ^= 1;
        } else {
            /* Lot 157: the last stage prints to the console (or the window
             * run); a program there still reads the stage input */
            int own = shell_stage_begin(1);
            g_hist_off++;
            handle_line(ctx, line);
            g_hist_off--;
            shell_stage_end(own);
        }
    }
    g_pipe_in = 0;
    g_pipe_in_len = 0;
    g_pipe_depth--;
}

/* Lot 157: the variable store of shs_expand is the shell environment */
static const char *shell_var_get(void *c, const char *name) {
    return get_env_var((shell_context_t*)c, name);
}
static int shell_var_set(void *c, const char *name, const char *value) {
    shell_context_t *ctx = (shell_context_t*)c;
    if (strlen(value) >= sizeof(ctx->env_vars[0].value)) return -1;
    if (!get_env_var(ctx, name) && ctx->env_count >= MAX_ENV_VARS) return -1;
    set_env_var(ctx, name, value);
    return 0;
}

/* the raw commands that keep their text ($ and ; are code there) */
static int shell_raw_line(const char *line) {
    while (*line == ' ' || *line == '\t') line++;
    return strncmp(line, "js ", 3) == 0 || strcmp(line, "js") == 0 ||
           strncmp(line, "ai ", 3) == 0 || strncmp(line, "ai-request ", 11) == 0 ||
           strncmp(line, "agent-run ", 10) == 0;
}

/* 1 when every item of the list starts with a known command, a program
 * of the initrd or an assignment; other lines keep their historical
 * meaning (a ; inside an old command's text) */
static char g_sl_items[SHS_ITEMS_MAX][SHS_LINE_MAX];
static int g_sl_ops[SHS_ITEMS_MAX];
static int shell_list_ok(int n) {
    static char an[4][SHS_NAME_MAX];
    static char av[4][SHS_VALUE_MAX];
    char w[64];
    int i, na;
    for (i = 0; i < n; i++) {
        shpipe_first_word(g_sl_items[i], w, (int)sizeof(w));
        if (shell_cmd_known(w) || shell_prog_exists(w)) continue;
        if (shs_assignments(g_sl_items[i], an, av, 4, &na)) continue;
        return 0;
    }
    return 1;
}

/* Lot 157: a ; b, a && b, a || b; NAME=value ...; $NAME and the brace
 * forms. Returns 1 when the line was run here. */
static int g_script_depth;
static int shell_script_line(shell_context_t* ctx, char* line) {
    static char names[8][SHS_NAME_MAX];
    static char values[8][SHS_VALUE_MAX];
    static char exp[MAX_COMMAND_LENGTH];
    char err[128];
    int n = 0, i, rc;
    if (shell_raw_line(line) || g_script_depth > 4) return 0;
    if (shs_has_list(line)) {
        rc = shs_split_list(line, g_sl_items, g_sl_ops, SHS_ITEMS_MAX, &n);
        if (rc == 0 && n > 1 && shell_list_ok(n)) {
            static char items[SHS_ITEMS_MAX][SHS_LINE_MAX];
            static int ops[SHS_ITEMS_MAX];
            int prev_op = SHS_OP_SEQ;
            /* an item never holds a list of its own (it was cut at every
             * operator), so one static copy is enough */
            for (i = 0; i < n; i++) { strcpy(items[i], g_sl_items[i]); ops[i] = g_sl_ops[i]; }
            g_script_depth++;
            for (i = 0; i < n; i++) {
                if (shs_should_run(prev_op, ctx->last_rc)) {
                    static char one[SHS_LINE_MAX];
                    strcpy(one, items[i]);
                    g_hist_off++;
                    handle_line(ctx, one);
                    g_hist_off--;
                }
                prev_op = ops[i];
            }
            g_script_depth--;
            return 1;
        }
        if (rc < 0 && rc != SHS_E_QUOTE) {
            char w[64];
            shpipe_first_word(line, w, (int)sizeof(w));
            if (shell_cmd_known(w)) {
                print_string("[ERROR] ");
                print_string(shs_strerror(rc));
                print_string("\n");
                ctx->last_rc = 2;
                return 1;
            }
        }
    }
    if (shs_has_expansion(line)) {
        shs_env_t env;
        env.get = shell_var_get; env.set = shell_var_set; env.ctx = ctx;
        env.last_rc = ctx->last_rc; env.pid = sys_getpid(); env.argc = 0;
        rc = shs_expand(line, exp, (int)sizeof(exp), &env, err, (int)sizeof(err));
        if (rc != 0) {
            print_string("[ERROR] ");
            print_string(err);
            print_string("\n");
            ctx->last_rc = rc == SHS_E_UNSET ? 1 : 2;
            return 1;
        }
        g_script_depth++;
        g_hist_off++;
        handle_line(ctx, exp[0] ? exp : (char*)" ");
        g_hist_off--;
        g_script_depth--;
        return 1;
    }
    if (shs_assignments(line, names, values, 8, &n)) {
        ctx->last_rc = 0;
        for (i = 0; i < n; i++) {
            if (shell_var_set(ctx, names[i], values[i]) != 0) {
                print_error("affectation: table pleine ou valeur trop longue");
                ctx->last_rc = 1;
            }
        }
        return 1;
    }
    return 0;
}

void handle_line(shell_context_t* ctx, char* input_buffer) {
    char command[128];
    char args[MAX_ARGS][128];
    int arg_count;

    // Ignorer les lignes vides
    if (strlen(input_buffer) == 0) {
        return;
    }
    
    // Ne jamais conserver un bearer OpenAI dans l'historique du shell.
    if (g_hist_off)
        ;
    else if (strncmp(input_buffer, "ai-credential ", 14U) == 0)
        add_to_history(ctx, "ai-credential [masque]");
    else
        add_to_history(ctx, input_buffer);

    /* Lot 157: command lists, assignments and parameter expansion
     * (shell_script.c), before pipelines, on the one shell path */
    if (shell_script_line(ctx, input_buffer)) return;

    {   /* Lot 156: cmd1 | cmd2 | ... */
        int pn = 0, perr = 0, kind = shell_pipe_kind(input_buffer, &pn, &perr);
        if (kind == 2) {
            print_string("[ERROR] ");
            print_string(shpipe_strerror(perr));
            print_string("\n");
            ctx->last_rc = 2;
            return;
        }
        if (kind == 1) {
            shell_run_pipeline(ctx, pn);
            return;
        }
    }

    /* Lot 158: POSIX I/O redirections (>, >>, <, <<<, 2>, 2>&1, &>) on the
     * one shared shell path (shell_redir.c) */
    {
        static int g_redir_depth = 0;
        if (!g_redir_depth && !shell_raw_line(input_buffer) && shredir_has_redir(input_buffer)) {
            static shredir_spec_t rspec;
            static char rin[SHREDIR_IN_MAX];
            static char rout[SHREDIR_IN_MAX];
            char rerr[128], rw[64];
            int rrc = shredir_parse(input_buffer, &rspec);
            if (rrc == SHREDIR_OK && rspec.count > 0) {
                shpipe_first_word(rspec.cmd, rw, (int)sizeof(rw));
                if (shell_cmd_known(rw) || shell_prog_exists(rw)) {
                    const char *sv_in = g_pipe_in;
                    int sv_len = g_pipe_in_len;
                    int rin_len = 0;
                    g_redir_depth++;
                    if (rspec.has_stdin) {
                        if (shredir_prepare_stdin(&shell_fs_io, ctx->current_dir, &rspec,
                                                  rin, SHREDIR_IN_MAX, &rin_len, rerr, (int)sizeof(rerr)) != SHREDIR_OK) {
                            print_error(rerr);
                            ctx->last_rc = 1;
                            g_redir_depth--;
                            return;
                        }
                        g_pipe_in = rin;
                        g_pipe_in_len = rin_len;
                    }
                    if (rspec.has_stdout || rspec.has_stderr) {
                        g_awk_ctx = ctx;
                        (void)shell_awk_cmd(rspec.cmd, rout, SHREDIR_IN_MAX);
                        if (shredir_apply_outputs(&shell_fs_io, ctx->current_dir, &rspec,
                                                  rout, strlen(rout), "", 0, rerr, (int)sizeof(rerr)) != SHREDIR_OK) {
                            print_error(rerr);
                            ctx->last_rc = 1;
                        }
                    } else {
                        g_hist_off++;
                        handle_line(ctx, rspec.cmd);
                        g_hist_off--;
                    }
                    g_pipe_in = sv_in;
                    g_pipe_in_len = sv_len;
                    g_redir_depth--;
                    return;
                }
            }
        }
    }

    if (strncmp(input_buffer, "collab-", 7U) == 0) {
        ctx->last_rc = shell_collab_line(input_buffer);
        return;
    }
    if (strncmp(input_buffer, "p2p-", 4U) == 0) {
        ctx->last_rc = shell_p2p_line(input_buffer);
        return;
    }
    if (shell_grpc_is(input_buffer)) {
        ctx->last_rc = shell_grpc_line(input_buffer);
        return;
    }
    /* Lot 67: real HTTP/HTTPS GET (same code as the GUI /browser) */
    /* Lot 157: with a page open in the browser, web-back and web-forward
     * walk its history (the < and > buttons), not the fetch history */
    if ((strcmp(input_buffer, "web-back") == 0 || strcmp(input_buffer, "web-forward") == 0) && osui_gui_web_active()) {
        static char wout[2048];
        wout[0] = 0;
        (void)osui_gui_web_command(input_buffer, wout, (int)sizeof(wout));
        print_string(wout);
        return;
    }
    if (shell_desk_is(input_buffer)) {
        ctx->last_rc = shell_desk_line(input_buffer);
        return;
    }
    if (shell_search_is(input_buffer)) {
        ctx->last_rc = shell_search_line(input_buffer);
        return;
    }
    if (shell_fetch_is(input_buffer)) {
        ctx->last_rc = shell_fetch_line(input_buffer);
        return;
    }
    if (shell_platform_is(input_buffer)) {
        ctx->last_rc = shell_platform_line(input_buffer);
        return;
    }

    if (input_buffer[0] == '/') {
        /* static: keeps 2 KiB off the shell stack. Not reentrant: it is
         * printed before osui_gui_run starts. */
        static char osui_out[OSUI_OUT_MAX];
        ctx->last_rc = osui_dispatch_line(input_buffer, osui_out, (int)sizeof(osui_out));
        print_string(osui_out);
        shell_term_leave_if(input_buffer);
        if (osui_gui_should_enter()) {
            osui_gui_set_pane_source(&k_pane_src);
            osui_gui_set_tool_ops(shell_app_run, shell_ai_step, shell_ai_model, shell_screen);
            osui_gui_set_tool_known(shell_cmd_known);
            osui_ide_set_clip_ops(shell_clip_put, shell_clip_take);
        osui_gui_set_fs_io(&shell_fs_io);
            shell_share_home_docs();
            osui_gui_run();
            shell_after_gui(ctx);
        }
        return;
    }

    shell_prod_count(input_buffer);
    if (shell_persist_is(input_buffer)) {
        ctx->last_rc = shell_persist_line(input_buffer);
        return;
    }
    if (shell_prod_is(input_buffer)) {
        ctx->last_rc = shell_prod_line(input_buffer);
        return;
    }

    if (strncmp(input_buffer, "pm ", 3) == 0) {
        cmd_pm_inline(ctx, input_buffer + 3);
        return;
    }

    // Parser la commande
    if (!parse_command(input_buffer, command, args, &arg_count)) {
        return;
    }

    if (osui_is_linux_trap(command)) {
        print_string("Pas un bash Linux. Shell Multiboot (userspace/shell.c). Tapez help.\n");
        ctx->last_rc = 1;
        return;
    }

    if (osui_is_command(command)) {
        /* static: keeps 2 KiB off the shell stack. Not reentrant: it is
         * printed before osui_gui_run starts. */
        static char osui_out[OSUI_OUT_MAX];
        ctx->last_rc = osui_dispatch_line(input_buffer, osui_out, (int)sizeof(osui_out));
        print_string(osui_out);
        shell_term_leave_if(input_buffer);
        if (osui_gui_should_enter()) {
            osui_gui_set_pane_source(&k_pane_src);
            osui_gui_set_tool_ops(shell_app_run, shell_ai_step, shell_ai_model, shell_screen);
            osui_gui_set_tool_known(shell_cmd_known);
            osui_ide_set_clip_ops(shell_clip_put, shell_clip_take);
        osui_gui_set_fs_io(&shell_fs_io);
            shell_share_home_docs();
            osui_gui_run();
            shell_after_gui(ctx);
        }
        return;
    }

    // Vérifier si c'est une question en mode IA
    if (ctx->ai_mode && is_question(input_buffer)) {
        call_ai_assistant(ctx, input_buffer);
        return;
    }

    ctx->cmd_ticks++;

    // Expansion d'alias (une seule fois)
    for (int i = 0; i < ctx->alias_count; i++) {
        if (strcmp(command, ctx->aliases[i].alias) == 0) {
            char rebuilt[MAX_COMMAND_LENGTH];
            int pos = 0;
            const char* ac = ctx->aliases[i].command;
            int j = 0;
            while (ac[j] && pos < MAX_COMMAND_LENGTH - 2) rebuilt[pos++] = ac[j++];
            for (int a = 0; a < arg_count; a++) {
                if (pos < MAX_COMMAND_LENGTH - 2) rebuilt[pos++] = ' ';
                j = 0;
                while (args[a][j] && pos < MAX_COMMAND_LENGTH - 2) rebuilt[pos++] = args[a][j++];
            }
            rebuilt[pos] = '\0';
            parse_command(rebuilt, command, args, &arg_count);
            break;
        }
    }

    /* Lot 156: the text tools take POSIX quoting ('{ print $1 }' stays
     * one word with its blanks); the historical parser drops blanks inside
     * quotes and knows no single quotes, so awk programs lost their shape */
    /* Lot 157: a spawned ELF program gets its full argv (kernel/exec_args.c),
     * so a command that is neither a builtin nor a guest command (an
     * initrd program) takes POSIX quoting too: 'two words' is one
     * argument. A line with an open quote there (French text such as
     * l'aide) keeps the historical words, without the error. */
    int ext_quoting = !shell_posix_quoting(command) && !is_builtin(command) && !osui_guest_command_known(command);
    if (ext_quoting) {
        static char eargs[MAX_ARGS][128];
        char ecmd[128];
        int cut = 0, en = 0, k;
        (void)shell_parse_line_posix(input_buffer, ecmd, 128, eargs, MAX_ARGS, &en, &cut);
        if (strcmp(ecmd, command) == 0 && !(cut & SHELL_PARSE_OPEN_QUOTE)) {
            for (k = 0; k < en; k++) { int c; for (c = 0; c < 128; c++) args[k][c] = eargs[k][c]; }
            arg_count = en;
        }
    }
    if (shell_posix_quoting(command)) {
        static char pargs[MAX_ARGS][128];
        char pcmd[128];
        int cut = 0, pn = 0, k;
        (void)shell_parse_line_posix(input_buffer, pcmd, 128, pargs, MAX_ARGS, &pn, &cut);
        if (strcmp(pcmd, command) == 0) {          /* not an alias: the line is the command's own */
            if (cut & SHELL_PARSE_OPEN_QUOTE) {
                print_string("[ERROR] guillemet non ferme\n");
                ctx->last_rc = 2;
                return;
            }
            for (k = 0; k < pn; k++) { int c; for (c = 0; c < 128; c++) args[k][c] = pargs[k][c]; }
            arg_count = pn;
        }
    }

    /* Lot 113: js keeps the line as typed (quotes and blanks are code) */
    if (strcmp(command, "js") == 0) {
        static char js_out[4096];
        const char *raw = input_buffer;
        while (*raw == ' ' || *raw == '\t') raw++;
        (void)osui_gui_web_command(raw, js_out, (int)sizeof(js_out));
        print_string(js_out);
        ctx->last_rc = 0;
        return;
    }

    // Exécuter la commande builtin
    if (execute_builtin_command(ctx, command, args, arg_count)) {
        if (strcmp(command, "rc") != 0
            && strcmp(command, "test") != 0
            && strcmp(command, "false") != 0
            && strcmp(command, "unset") != 0
            && shpx_lookup(command) < 0
            && shln_lookup(command) < 0
            && shed_lookup(command) < 0
            && strcmp(command, "[") != 0
            && strcmp(command, "ai-test") != 0
            && strcmp(command, "aitest") != 0)
            ctx->last_rc = 0;
        return;
    }

    // Si pas de commande builtin, essayer d'exécuter un programme externe
    char* exec_args[MAX_ARGS + 2];
    exec_args[0] = command;
    for (int i = 0; i < arg_count; i++) {
        exec_args[i + 1] = args[i];
    }
    exec_args[arg_count + 1] = NULL;

    // Résolution simple PATH: essayer tel quel (bloquant), puis bin/<cmd>
    int result = exec(command, exec_args);
    if (result != 0) {
        char alt[MAX_PATH_LENGTH];
        strcpy(alt, "bin/");
        strcat(alt, command);
        result = exec(alt, exec_args);
    }

    if (result != 0) {
        ctx->last_rc = 1;
        print_error("Commande non trouvée ou erreur d'exécution");
        print_string("   Tapez 'help' pour voir les commandes disponibles\n");
        
        // Suggestion IA si mode activé
        if (ctx->ai_mode) {
            print_colored("[IA] Suggestion IA : ", COLOR_YELLOW);
            print_string("Voulez-vous que je vous aide avec cette commande ?\n");
        }
    } else {
        ctx->last_rc = 0;
    }
}

void shell_main_loop(shell_context_t* ctx) {
    char buf[MAX_COMMAND_LENGTH];

    while (1) {
        display_prompt(ctx);
        buf[0] = '\0';
        if (osui_web_active() || shell_p2p_active()) {
            /* Roadmap step 5: OS-UI web server in the background. Keys are
             * read without blocking (SYS_GETC) and the server is stepped
             * between keys, so the console stays usable. */
            static char web_log[OSUI_OUT_MAX];
            int len = 0, c;
            for (;;) {
                c = sys_getchar();
                if (c == '\n' || c == '\r') { putc('\n'); break; }
                if (c == '\b' || c == 127) {
                    if (len > 0) { len--; putc('\b'); }
                    continue;
                }
                if (c > 0) {
                    if (len < (int)sizeof(buf) - 1) { buf[len++] = (char)c; putc((char)c); }
                    /* A burst of buffered keys must not skip liveness. */
                    shell_p2p_poll();
                    continue;
                }
                if (osui_web_active() && osui_web_poll(web_log, (int)sizeof(web_log)) > 0) print_string(web_log);
                shell_p2p_poll();
                shell_persist_tick();
                yield();
            }
            buf[len] = '\0';
        } else {
            // Lecture bloquante et stable de la ligne par le noyau
            gets(buf, (int)sizeof(buf));
        }
        handle_line(ctx, buf);
        shell_persist_tick();
    }
}

// ==============================================================================
// POINT D'ENTRÉE PRINCIPAL
// ==============================================================================

void main() {
    /* static: 46 KiB that used to sit on the 64 KiB user stack; the GUI
     * tool windows run shell commands from deep inside "gui" (UX4). */
    static shell_context_t shell_ctx;
    
    // Initialiser le contexte du shell
    init_shell_context(&shell_ctx);
    g_live_ctx = &shell_ctx;
    sham_set_clock(shell_arch_clock);
    osui_gui_set_ide_ops(shell_ide_load, shell_ide_save, shell_ide_exec);
    osui_gui_set_web_fetch(shell_fetch_page);
    {
        /* Lot 71: sections and forms of the fetched page */
        static const osui_web_page_ops_t page_ops = { shell_page_sections, shell_page_current, shell_page_section,
                                                      shell_page_form_link, shell_page_form_key, shell_page_form_set,
                                                      shell_page_submit, shell_page_forms_list, shell_page_find,
                                                      shell_page_atlas, shell_page_atlas_dims, shell_page_anim_tick,
                                                      shell_page_request, shell_page_load, shell_page_preview,
                                                      shell_page_fill_cmd, shell_page_css_cmd, shell_desk_offer,
                                                      shell_desk_offer_at, shell_desk_offer_drop,
                                                      shell_desk_offer_touch, shell_page_geom, shell_page_js,
                                                      shell_page_restore_post };
        osui_gui_set_web_page_ops(&page_ops);
    }
    osui_gui_set_search_url(shell_search_url);   /* Lot 69: search-open on the desktop */   /* Lot 67: /browser over the network */
    { extern int shell_display_ui_hint(void); osui_gui_set_scale_hint(shell_display_ui_hint()); }
    { extern int shell_energy_frame(int, unsigned, char*, int); extern void shell_energy_frame_cost(unsigned, unsigned, int);
      osui_gui_set_frame_op(shell_energy_frame); osui_gui_set_frame_cost_op(shell_energy_frame_cost); }   /* Lot 88: US-081, Lot 89: frame cost */   /* Lot 69: fw_cfg first-boot pin */
    osui_gui_set_fs_io(&shell_fs_io);
    { extern void wf_jsweb_set_entropy(int (*)(uint8_t *, int)); wf_jsweb_set_entropy(wf_guest_random); }   /* Lot 150: crypto.* entropy */
    umalloc_init((void *)OS_USER_HEAP_BASE, shell_heap_grow);
    osui_gui_set_heap(urealloc);
    fsops_set_heap(urealloc);
    osui_gui_set_mobile_op(shell_mobile_gui);
    
    // Affichage de bienvenue moderne
    cmd_clear(&shell_ctx, NULL, 0);
    
    print_colored("* Initialisation du Shell IA...", COLOR_CYAN);
    
    // Simulation d'initialisation progressive
    for (int i = 0; i < 3; i++) {
        for (volatile int j = 0; j < 10000000; j++); // Délai
        print_string(".");
    }
    print_string(" ");
    print_colored("TERMINÉ !\n\n", COLOR_GREEN);
    
    print_success("Shell MOHHDY v6.0 prêt à l'utilisation");
    print_info("Mode IA activé - Intelligence artificielle intégrée");
    print_info("Tapez 'help' pour découvrir toutes les fonctionnalités");
    
    print_string("\n");
    
    // Démarrer la boucle principale
    shell_main_loop(&shell_ctx);
    
    // Ne devrait jamais être atteint
    exit_program(0);
}
