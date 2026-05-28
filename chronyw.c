/*
 * chronyw - Web interface for chrony NTP daemon
 *
 * Embeds a Mongoose HTTP server that serves a web UI and provides
 * a REST API to execute chronyc commands.
 *
 * Usage: chronyw [-p port] [-w webroot] [-c chronyc_path] [-h]
 */

#include "candm.h"
#include "chronyc_embedded.h"

#ifdef mkdir
#undef mkdir
#endif

#include "third_party/mongoose/mongoose.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <ctype.h>

/* ---- Configuration ------------------------------------------------------ */

#define DEFAULT_PORT     8080
#define DEFAULT_ROOT     "web"
#define MAX_CMD_LEN      512

static char s_listen[64]   = {0};
static char s_root[256]    = DEFAULT_ROOT;
static char s_daemon_host[256] = "127.0.0.1,::1";
static int  s_daemon_port = DEFAULT_CANDM_PORT;
static int  s_use_packed   = 1;

extern const struct mg_mem_file mg_packed_files[];

static volatile sig_atomic_t s_quit = 0;

static void on_signal(int sig) {
    (void)sig;
    s_quit = 1;
}

/* ---- Input Validation --------------------------------------------------- */

static int is_safe_char(char c) {
    if (isalnum((unsigned char)c)) return 1;
    return c == ' ' || c == '.' || c == ':' || c == '-' ||
           c == '/' || c == '_' || c == ',' || c == '+';
}

static int validate_input(const char *s) {
    if (!s || !*s) return 0;
    for (; *s; s++) {
        if (!is_safe_char(*s)) return 0;
    }
    return 1;
}

/* ---- Command Whitelist -------------------------------------------------- */

static const char *s_allowed[] = {
    "tracking",           "sources",            "sourcestats",
    "activity",           "serverstats",        "clients",
    "ntpdata",            "selectdata",         "authdata",
    "smoothing",          "rtcdata",
    "manual list",        "manual on",          "manual off",
    "manual reset",       "manual delete",
    "add server",         "add pool",           "add peer",
    "delete",             "online",             "offline",
    "onoffline",          "burst",              "makestep",
    "reselect",           "cyclelogs",          "dump",
    "rekey",              "refresh",
    "allow all",          "allow",
    "deny all",           "deny",
    "cmdallow all",       "cmdallow",
    "cmddeny all",        "cmddeny",
    "accheck",            "cmdaccheck",
    "local off",          "local",
    "reselectdist",       "reload sources",     "reset sources",
    "settime",            "smoothtime",
    "trimrtc",            "writertc",
    "minpoll",            "maxpoll",            "minstratum",
    "polltarget",         "maxdelay",           "maxdelayratio",
    "maxdelaydevratio",   "selectopts",
    "waitsync",           "shutdown",
    NULL
};

static int is_allowed(const char *cmd) {
    const char *p = cmd;
    int i;
    while (*p == ' ') p++;
    for (i = 0; s_allowed[i]; i++) {
        size_t n = strlen(s_allowed[i]);
        if (strncmp(p, s_allowed[i], n) == 0 &&
            (p[n] == '\0' || p[n] == ' '))
            return 1;
    }
    return 0;
}

/* ---- Command Execution -------------------------------------------------- */

static char *run_chronyd_command(int csv_mode, const char *cmd) {
    return chronyc_run_embedded(s_daemon_host, s_daemon_port, csv_mode, cmd);
}

/* ---- JSON Helpers ------------------------------------------------------- */

static char *json_escape(const char *s) {
    size_t i, j, len, cap;
    char *out;
    unsigned char c;

    if (!s) return NULL;
    len = strlen(s);
    cap = len * 2 + 1;
    out = (char *)malloc(cap);
    if (!out) return NULL;

    for (i = 0, j = 0; i < len && j < cap - 6; i++) {
        c = (unsigned char)s[i];
        switch (c) {
            case '"':  out[j++] = '\\'; out[j++] = '"';  break;
            case '\\': out[j++] = '\\'; out[j++] = '\\'; break;
            case '\n': out[j++] = '\\'; out[j++] = 'n';  break;
            case '\r': out[j++] = '\\'; out[j++] = 'r';  break;
            case '\t': out[j++] = '\\'; out[j++] = 't';  break;
            default:
                if (c >= 0x20) out[j++] = (char)c;
                break;
        }
    }
    out[j] = '\0';
    return out;
}

static void reply_json(struct mg_connection *c, int ok,
                       const char *key, const char *val) {
    char *esc = json_escape(val);
    if (!esc) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"ok\":false,\"error\":\"out of memory\"}");
        return;
    }
    mg_http_reply(c, 200,
                  "Content-Type: application/json\r\n"
                  "Cache-Control: no-cache\r\n",
                  "{\"ok\":%s,\"%s\":\"%s\"}",
                  ok ? "true" : "false", key, esc);
    free(esc);
}

static void reply_error(struct mg_connection *c, int status, const char *msg) {
    mg_http_reply(c, status, "Content-Type: application/json\r\n",
                  "{\"ok\":false,\"error\":\"%s\"}", msg);
}

/* ---- API Handlers ------------------------------------------------------- */

static int extract_cmd(struct mg_http_message *hm, char *buf, size_t bufsz) {
    int len;
    if (mg_strcmp(hm->method, mg_str("POST")) == 0)
        len = mg_http_get_var(&hm->body, "cmd", buf, (size_t)bufsz);
    else
        len = mg_http_get_var(&hm->query, "cmd", buf, (size_t)bufsz);
    return len;
}

static void handle_exec(struct mg_connection *c, struct mg_http_message *hm) {
    char cmd[MAX_CMD_LEN];
    char *output;

    if (extract_cmd(hm, cmd, sizeof(cmd)) <= 0) {
        reply_error(c, 400, "missing cmd parameter");
        return;
    }
    if (!validate_input(cmd)) {
        reply_error(c, 400, "invalid characters in command");
        return;
    }
    if (!is_allowed(cmd)) {
        reply_error(c, 403, "command not allowed");
        return;
    }

    output = run_chronyd_command(0, cmd);
    if (!output) {
        reply_error(c, 500, "execution failed");
        return;
    }
    reply_json(c, 1, "output", output);
    free(output);
}

static void handle_csv(struct mg_connection *c, struct mg_http_message *hm) {
    char cmd[MAX_CMD_LEN];
    char *output;

    if (extract_cmd(hm, cmd, sizeof(cmd)) <= 0) {
        reply_error(c, 400, "missing cmd parameter");
        return;
    }
    if (!validate_input(cmd)) {
        reply_error(c, 400, "invalid characters in command");
        return;
    }
    if (!is_allowed(cmd)) {
        reply_error(c, 403, "command not allowed");
        return;
    }

    output = run_chronyd_command(1, cmd);
    if (!output) {
        reply_error(c, 500, "execution failed");
        return;
    }
    reply_json(c, 1, "csv", output);
    free(output);
}

/* ---- HTTP Event Handler ------------------------------------------------- */

static void ev_handler(struct mg_connection *c, int ev, void *ev_data) {
    struct mg_http_message *hm;
    struct mg_http_serve_opts opts;

    if (ev != MG_EV_HTTP_MSG) return;
    hm = (struct mg_http_message *)ev_data;

    if (mg_match(hm->uri, mg_str("/api/exec"), NULL)) {
        handle_exec(c, hm);
    } else if (mg_match(hm->uri, mg_str("/api/csv"), NULL)) {
        handle_csv(c, hm);
    } else {
        memset(&opts, 0, sizeof(opts));
        opts.extra_headers = "Cache-Control: no-cache\r\n";
        opts.ssi_pattern = NULL;
        opts.root_dir = s_root;
        if (s_use_packed) {
            opts.fs = &mg_fs_packed;
        }
        mg_http_serve_dir(c, hm, &opts);
    }
}

/* ---- Main --------------------------------------------------------------- */

static void usage(const char *prog) {
    fprintf(stderr,
        "chronyw - Chrony NTP Web Interface\n\n"
        "Usage: %s [options]\n\n"
        "Options:\n"
        "  -p PORT   HTTP port (default: %d)\n"
        "  -w PATH   Web root directory (default: %s)\n"
    "  -s HOSTS  chronyd hosts, comma-separated (default: %s)\n"
    "  -u PORT   chronyd UDP command port (default: %d)\n"
    "  -c PATH   Ignored for compatibility; chronyw talks to chronyd directly\n"
        "  -h        Show this help\n",
    prog, DEFAULT_PORT, DEFAULT_ROOT, s_daemon_host, DEFAULT_CANDM_PORT);
}

int main(int argc, char *argv[]) {
    struct mg_mgr mgr;
    struct mg_connection *conn;
    int port = DEFAULT_PORT;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
            if (port < 1 || port > 65535) {
                fprintf(stderr, "Error: invalid port %d\n", port);
                return 1;
            }
        } else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) {
            snprintf(s_root, sizeof(s_root), "%s", argv[++i]);
            s_use_packed = 0;
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            snprintf(s_daemon_host, sizeof(s_daemon_host), "%s", argv[++i]);
        } else if (strcmp(argv[i], "-u") == 0 && i + 1 < argc) {
            s_daemon_port = atoi(argv[++i]);
            if (s_daemon_port < 1 || s_daemon_port > 65535) {
                fprintf(stderr, "Error: invalid chronyd UDP port %d\n", s_daemon_port);
                return 1;
            }
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            fprintf(stderr,
                    "Warning: -c is ignored; chronyw talks to chronyd directly\n");
            i++;
        } else if (strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    snprintf(s_listen, sizeof(s_listen), "http://0.0.0.0:%d", port);

    mg_mem_files = mg_packed_files;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    mg_mgr_init(&mgr);

    conn = mg_http_listen(&mgr, s_listen, ev_handler, NULL);
    if (!conn) {
        fprintf(stderr, "Error: cannot listen on %s\n", s_listen);
        mg_mgr_free(&mgr);
        return 1;
    }

        printf("chronyw: http://localhost:%d  (%s, chronyd=%s:%d)\n",
            port, s_use_packed ? "embedded" : s_root, s_daemon_host, s_daemon_port);

    while (!s_quit) {
        mg_mgr_poll(&mgr, 200);
    }

    mg_mgr_free(&mgr);
    printf("chronyw: stopped\n");
    return 0;
}
