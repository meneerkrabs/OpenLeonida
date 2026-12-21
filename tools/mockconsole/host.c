/* One fixed, data-only test of the production loader protocol code and the menu bridge.
 * It speaks to the mock ps5debug server either on stdin (an inherited connected socket)
 * or over TCP with --connect HOST PORT (used against 127.0.0.1:744). */
#include <netdb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "bridge.h"
#include "menu_lifecycle.h"
#include "rpc_box.h"

static int PID, g_sock = STDIN_FILENO;
#define LOG3(...) ((void)0)

/* The process list comes from the test, not the host kernel. */
struct kinfo_proc { int32_t ki_structsize, ki_pid; char ki_comm[24]; };
static int mock_sysctl(void *buf, size_t *len)
{
    FILE *f = fopen("processes", "rb");
    if (!f) return -1;
    if (!buf) {
        fseek(f, 0, SEEK_END);
        *len = (size_t)ftell(f);
    } else {
        *len = fread(buf, 1, *len, f);
    }
    return fclose(f);
}
#define CTL_KERN 0
#define KERN_PROC 0
#define KERN_PROC_PROC 0
#define sysctl(mib, count, buf, len, in, n) ((void)(mib), mock_sysctl(buf, len))

/* Non-canonical fixture tokens for the production readback predicate. */
#define GAME_PAD_CALLBACK_SLOT UINT64_C(0xabcd000100000000)
#define GAME_ONACQUIRE_SLOT (GAME_PAD_CALLBACK_SLOT + 8)
#define MOCK_CTRL (GAME_PAD_CALLBACK_SLOT + 0x800000)
#define MENU_SYM_pad_hook 0x20
#define MENU_SYM_acq_hook 0x30
#include "loader.inc"

#define CHECK(expr, code) do { if (!(expr)) { fprintf(stderr, "host: %s\n", #expr); return code; } } while (0)

static int connect_tcp(const char *host, const char *port)
{
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0) return -1;
    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd >= 0 && connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "--connect")) {
        g_sock = connect_tcp(argv[2], argv[3]);
        if (g_sock < 0) { fprintf(stderr, "host: cannot connect to %s:%s\n", argv[2], argv[3]); return 10; }
    } else if (argc != 1) {
        fprintf(stderr, "usage: host [--connect HOST PORT]\n");
        return 10;
    }

    /* Include a nonempty tail beyond the first write chunk and the real initial mailbox. */
    enum { PREFIX = 65536 };
    static uint8_t bytes[PREFIX + sizeof ol_rpc_box + 1];
    for (unsigned i = 0; i < PREFIX; ++i) bytes[i] = (uint8_t)i;
    memcpy(bytes + PREFIX, &ol_rpc_box, sizeof ol_rpc_box);
    bytes[sizeof bytes - 1] = 0xa5;

    PID = find_eboot_pid();
    CHECK(PID == 4242, 1);
    uint64_t image = dbg_alloc(PID, sizeof bytes);
    CHECK(image == GAME_PAD_CALLBACK_SLOT + PS5_PAGE_SIZE, 2);
    CHECK(dbg_alloc_hinted(PID, MOCK_CTRL, PS5_PAGE_SIZE) == MOCK_CTRL, 2);
    CHECK(dbg_protect_range(PID, image, sizeof bytes), 2);
    CHECK(dbg_protect_range(PID, MOCK_CTRL, PS5_PAGE_SIZE), 2);
    CHECK(dbg_write_image(PID, image, bytes, sizeof bytes), 3);
    uint64_t box = image + PREFIX;
    CHECK(rd64(box) == OL_RPC_MAGIC, 4);

    /* No code patches: the slots only hold inert markers. */
    uint64_t pad = image + MENU_SYM_pad_hook, acq = image + MENU_SYM_acq_hook;
    CHECK(dbg_write(PID, MOCK_CTRL, &image, sizeof image), 5);
    CHECK(dbg_write(PID, GAME_PAD_CALLBACK_SLOT, &pad, sizeof pad), 5);
    CHECK(dbg_write(PID, GAME_ONACQUIRE_SLOT, &acq, sizeof acq), 5);
    CHECK(slots_good(image), 5);
    CHECK(dbg_write(PID, GAME_PAD_CALLBACK_SLOT + 16, "lockhook", 8), 5);

    struct ol_bridge br = {.rd = bridge_rd, .wr = bridge_wr, .ctx = &box, .dir = ".", .root = "/"};
    CHECK(ol_bridge_reset(&br) == 0, 6);
    CHECK(ol_bridge_step(&br) == 1, 6);
    CHECK(ol_bridge_step(&br) == 0 && access("response", F_OK) != 0, 6);

    /* A synchronous host tick on the same bytes. Only this tick can answer the request. */
    CHECK(dbg_read(PID, box, &ol_rpc_box, sizeof ol_rpc_box), 7);
    CHECK(ol_rpc_box.state == OL_RPC_PENDING && ol_rpc_box.kind == OL_RPC_MCP, 7);
    ol_menu_tick_completed();
    CHECK(ol_rpc_box.state == OL_RPC_DONE, 7);
    CHECK(dbg_write(PID, box, &ol_rpc_box, sizeof ol_rpc_box), 7);
    CHECK(ol_bridge_step(&br) == 2, 8);
    CHECK(ol_bridge_step(&br) == 0, 8);
    return 0;
}
