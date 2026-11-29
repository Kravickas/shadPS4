/* TRIANGLE_TEST: red_prig's "OpenOrbis Gnm Triangle" test app (IMAGE_STORE_MIP_v3, BREW00091)
 * rebuilt on ShadCube4, with probes for each thing its frame depends on. Results: ShadCube4
 * triangle.log in the trace log's folder (the first of trace_init's folders that takes a file).
 *
 * Steps, in this order (one state entry each; see the end of this comment):
 *   MEM      the app's memory sequence, run at the start of main() before ShadCube4 maps anything:
 *            posix mmap 16 KiB (MAP_ANON | MAP_PRIVATE), the 1920 x 1080 frame (0x7F8000 bytes,
 *            64 KiB aligned, WC_GARLIC, filled with 0xFF), 64 KiB of WB_ONION of which the second
 *            half is mapped at an address the kernel picks (16 KiB aligned), then the first half
 *            MAP_FIXED right after it. Logged: every address, the VirtualQuery of the fixed range
 *            before the fixed map, whether it lands on the frame, and the frame's first dwords
 *            through the frame's address before / after. The fixed map is only made when every
 *            page of its range is free or the frame's (never over ShadCube4's own memory).
 *            The sequence runs three times: as the app does it, then after a 16 KiB and after a
 *            32 KiB filler map, so the app's mmap no longer ends on a 64 KiB boundary and the frame
 *            leaves a gap before it, as in shadPS4: whether the kernel puts the index half in that
 *            gap and the fixed map lands on the frame on the PS4 too.
 *            After it: three 16 KiB pages mapped together, the middle one unmapped, then a 16 KiB
 *            flexible and a 16 KiB direct map at an address the kernel picks: do they land in the
 *            hole (lowest free range first) or not.
 *            Before all of it: every mapped range from 0x200000000 up (VirtualQuery, find next),
 *            with its protection, type, flags and name. In the log also every loaded module
 *            (sceKernelGetModuleList / Info: name, segments), and for each "anon:<address>" range
 *            the module and offset the address is in.
 *   F_*      vertex fetch of a V# whose base is 0..3 bytes past a dword: per data format, base
 *            offsets 0..3, strides 20 / 22 / 21, 4 vertices, UINT. tri_vs_fetch stores what the
 *            fetch shader returned (shadPS4: vertex input) and what its own buffer_load_format of
 *            the same V# returned (shadPS4: buffer load). The data bytes are their own addresses
 *            (byte a = a), so every component shows the address it was read from. Per component:
 *            A read at the model address, E at the exact address (when that is not the model's),
 *            c the dst_sel constant, r a component past the format that reads the format's
 *            component (its index modulo the component count), z one that reads 0, o one that
 *            reads 1, u not written, X anything else. fetch==direct: both paths returned the same
 *            dwords (on the PS4 they are the same instruction). Model (the PS4, triangle-3: every
 *            case of both paths): the vertex's byte address (base + index * stride) with the bits
 *            below the smaller of the element size and 4 cleared (8.1.6 Alignment, Southern
 *            Islands ISA: "For Dword or larger reads or writes, the two LSBs of the byte-address
 *            are ignored"; RDNA ISA, Alignment: 1-byte formats 1, 2-byte formats 2, 4-byte and
 *            larger 4), components past the format r.
 *   F_RP     the app's two V#s exactly: position 32_32 FLOAT at vertices + 1 (dst X, Y, 0, 1),
 *            colour 32_32_32 FLOAT (dst X, Y, Z, 0), stride 20, 5 vertices.
 *   MC       components past the format per number format: 8, 16, 8_8, 32, 16_16, 32_32,
 *            32_32_32 with UNORM / SNORM / UINT / SINT / FLOAT (the valid ones), 10_11_11 and
 *            11_11_10 FLOAT, dst X Y Z W, base 0, stride 20. In-format components v (the value, not
 *            judged), past-format ones r / z / o / X as in F, judged on vertices 1..3 (vertex 0's
 *            bytes are 0). Model (the PS4, triangle-4: all 27 plain-format cases): r.
 *   RAW      raw loads of a V# (stride 0) whose base is 0..3 bytes past a dword, at byte offset
 *            5 * vertex: tri_vs_raw buffer_load_dword / ushort / ubyte / dwordx2 and
 *            s_buffer_load_dword at dword offset 1 and SGPR byte offset 6; tri_vs_raw2 dword
 *            with instruction offset 1 and with SGPR offset 3, ushort with instruction offset 1,
 *            dwordx4, dwordx3, and dword through a V# of stride 5 with the vertex index (idxen).
 *            The byte address each read came from (from the bytes it returned) against the exact
 *            one, and against what the PS4 showed in triangle-4: dword (base & ~3) + (offset &
 *            ~3), dwordx2 (base + offset) & ~3, ushort (base + offset) & ~1, ubyte exact,
 *            s_buffer_load (base & ~3) + (offset & ~3). Judged against those where it applies.
 *   S_*      scissors and window offset on a 256 x 128 linear RGBA8 target: a clear draw, then one
 *            triangle over the viewport (tri_vs_full / tri_ps_cov) with the case's state. The
 *            pixel shader marks each pixel it runs for in a coverage map (POS_X / POS_Y), so
 *            every case is read twice: the target (CPU) and the map. Rectangles (TL inclusive,
 *            BR exclusive): screen 0,0-256,128, window 8,4-200,100, generic 24,12-240,120,
 *            viewport 4,20-230,110. Model (PA_SC_*_SCISSOR_TL.WINDOW_OFFSET_DISABLE, Sea Islands
 *            register reference: "If set, <scissor> is not offset by the WINDOW_OFFSET register
 *            values"; screen scissor "NOT affected by WINDOW_OFFSET"; PA_SU_SC_MODE_CNTL.
 *            VTX_WINDOW_OFFSET_ENABLE: "Enables addition of PA_SC_WINDOW_OFFSET values to vertex
 *            data"): every scissor and the viewport's pixels moved by the offset where enabled,
 *            intersected, clamped to the target.
 *              S_W / S_G / S_V  one restrictive scissor (the others open and not offset): its
 *                               WINDOW_OFFSET_DISABLE 0 / 1, offset (16, 8) / (-16, -8),
 *                               VTX_WINDOW_OFFSET_ENABLE 0 / 1
 *              S_A              all three restrictive, every WINDOW_OFFSET_DISABLE combination
 *                               (bits: window, generic, viewport), offset (16, 8), vertex
 *                               offset off and on
 *              S_RP             the app's state scaled to 256 x 128 (offset 16, 0; generic
 *                               0,16-256,128 offset; window 0,0-240,128 not offset; viewport
 *                               0,0-256,112 not offset), its PA_SU_HARDWARE_SCREEN_OFFSET 60, 32
 *                               and guard band (32, 60, 1, 1); also without them, and S_A 000
 *                               with them
 *   I_*      index fetch against a CPU write made after the submit: a WRITE_DATA marker, then
 *            WAIT_REG_MEM (memory, equal 1) on a label, then a point-list draw of `count` 16-bit
 *            indices from `offset` (tri_vs_index marks each index value it receives). Before the
 *            submit index i = i; once the marker shows the CP has reached the wait (and after an
 *            optional delay) the CPU writes 32768 + i to every index of the draw, then the label.
 * Logged per case: how many of the draw's indices were seen with the old value, the new one, both,
 * neither, and the runs. Cases: WAIT_REG_MEM ENGINE ME / PFP, DRAW_INDEX_OFFSET_2
 * (sceGnmDrawIndexOffset, INDEX_BASE) / DRAW_INDEX_2, ranges 26622+6144 (the app's), 32763+3,
 * 24574+8192, 16382+16384, 0+6144, delay 0 / 2 ms; I_RP: the app's case, only the last index
 * changed; I_R*: start addresses 0x8040 / 0x8080 / 0x8100 / 0x8200 / 0x8300 / 0x83C0 (16-bit);
 * I_P*: ME, DRAW_INDEX_OFFSET_2, start addresses 0x8000 / 0x8800 / 0x8FFE (16-bit) and
 * 0x4000 / 0x3FFC (32-bit indices); I_A*: start addresses 0x8002 / 0x8402 (16-bit), 0x8004
 * (32-bit); I_2DRAW / I_2DRAW_U / I_3DRAW: two or three draws after the wait. Budget model (the
 * PS4, triangle-3 to -5: every ME case): with the wait in the ME, 12 KiB of index data past the
 * draw's start rounded to the nearest multiple of A bytes are read before the wait ends (old),
 * shared by the draws after the wait in order; the rest after (new); with the wait in the PFP
 * all new. A is between 16 and 1024 bytes: the A that match are listed, and the start as the PS4
 * read it (old end - budget left) is logged. RP       the app's frame: its command buffer
 * (sceGnmDrawInitDefaultHardwareState350, its render target - here linear, the display buffer fb 0
 * -, viewport, scissors, window offset, hardware screen offset, guard band, the embedded rect
 * shaders, its triangle shaders and fetch shader byte for byte, the reversed-halves index buffer,
 * WAIT_REG_MEM and sceGnmDrawIndexOffset, the index changed after the submit) into fb 0, which was
 *            filled with 0xFF. Logged: the black and the coloured pixels' bounding boxes, rows and
 *            columns through them, and samples; then fb 0 is shown for TRIANGLE_SHOW_S seconds.
 *            The colours: its CB format (8_8_8_8 SRGB, COMP_SWAP ALT) on ShadCube4's A8R8G8B8
 *            display shows red as red (its own app used A8B8G8R8, which shows it blue).
 *
 * RPB      the app's frame again, with its index buffer's first half mapped over the frame's first
 *          16 KiB as in shadPS4 (reserved range, fixed maps, the frame registered and filled
 *          before the index buffer is mapped, as the app does), shown 10 s: what the PS4 displays
 *          there. Rows 0..3 as read through the frame's address are logged.
 * GB       guard band: viewport 64,32-192,96, the full-viewport triangle (it reaches past the
 *          viewport to the right and up), PA_CL_GB_* 1 / 2 / (1.5, 1.25), with and without a
 *          vertex window offset; every pixel against two models: clipped to the guard band, then
 *          offset (MODEL), or offset, then clipped (OFFSET FIRST).
 * GX       guard band behaviour, coverage map per pixel against models: the shape clipped to the
 *          guard band of the registers (CLIP_REG), of 1 (CLIP_1), of |register| (CLIP_REG_ABS),
 *          only in x / y at 1, not clipped (NOCLIP), no pixels (NONE). Cases:
 *            GL_*   guard band below 1 (0.5 / 0.75 / 0.25), the viewport triangle, viewport
 *                   64,32-192,96
 *            GI_*   values with no valid range: 0, -1, -0, NaN, +inf, -inf, x 0 / y 1, x 1 / y NaN
 *            GR_*   one vertex far left (x -500 .. -100000), viewport the whole target, guard band 1
 *                   or 100000, PA_SU_VTX_CNTL.QUANT_MODE 5 / 6 / 7 (16.8 / 14.10 / 12.12 fixed
 *                   point); GR_H: 12.12, the far vertex at x 3000, PA_SU_HARDWARE_SCREEN_OFFSET 0 /
 *                   2048 px; GR_O: 12.12, far vertex at x 2000, vertex window offset 0 / 100
 *            GC_*   PA_CL_CLIP_CNTL.CLIP_DISABLE with guard band 1 / 2 / 0.5
 *            GD_*   16 px points centred 4 / 12 px right of the viewport and 4 px inside, 8 px wide
 *                   lines outside (vertical) and across (horizontal) the right edge, clip /
 *                   discard guard band (1, 1), (1, 2), (2, 2)
 *            GE_*   the discard guard band alone: a triangle right of the viewport with clip 2 and
 *                   discard 1 / 2 / 0.5 / 0 / NaN / +inf, one across the edge with discard 1, the
 *                   viewport triangle with discard 0 / NaN, a line outside with discard 1 / 0.5,
 *                   points with clip 0 or discard 0 / NaN / +inf
 *
 * After a crash or a GPU hang close the app and launch it again: the step that was running is
 * logged as CRASHED / HUNG and skipped. TRIANGLE_BUILD changes restart the run (log truncated).
 * When all steps are done the run does not repeat until triangle.state is deleted; the RP frame
 * is still drawn and shown on every launch (unless it crashed). Needs, in shadPS4, the buffer and
 * linear image readbacks (the CPU reads GPU results). */
#include "ps_triangle.h"

#define TRIANGLE_BUILD "triangle-8"
#define TRIANGLE_TIMEOUT_US 2000000u
#define TRIANGLE_SHOW_S 10
#define TRIANGLE_DCB_DW 0x4000u
#define TRIANGLE_LOG_BUF 0x10000u
#define TRIANGLE_UNWRITTEN 0xA5A5A5A5u
#define TRIANGLE_RT_W 256
#define TRIANGLE_RT_H 128
#define TRIANGLE_RT_PX (TRIANGLE_RT_W * TRIANGLE_RT_H)
#define TRIANGLE_OPEN 16384
#define TRIANGLE_INDICES 32768u
#define TRIANGLE_NEW 32768u

extern void* mmap(void* addr, unsigned long len, int prot, int flags, int fd, long offset);
extern int munmap(void* addr, unsigned long len);
extern int sceKernelVirtualQuery(const void* addr, int flags, void* info, unsigned long size);
extern int sceKernelGetModuleList(int* handles, unsigned long size, unsigned long* available);
extern int sceKernelGetModuleInfo(int handle, void* info);
extern int sceKernelReserveVirtualRange(void** addr, unsigned long len, int flags,
                                        unsigned long align);
extern int sceKernelAllocateMainDirectMemory(unsigned long len, unsigned long align, int type,
                                             long* phys);
extern int sceKernelIsNeoMode(void);
extern int sceGnmDrawIndexAuto(uint32_t* cmd, uint32_t dw, uint32_t count, uint32_t modifier);
extern int sceGnmDrawIndexOffset(uint32_t* cmd, uint32_t dw, uint32_t offset, uint32_t count,
                                 uint32_t modifier);
extern int sceGnmSetVsShader(uint32_t* cmd, uint32_t dw, const void* regs, uint32_t modifier);
extern int sceGnmSetPsShader350(uint32_t* cmd, uint32_t dw, const void* regs);
extern int sceGnmSetEmbeddedVsShader(uint32_t* cmd, uint32_t dw, uint32_t id, uint32_t modifier);
extern int sceGnmSetEmbeddedPsShader(uint32_t* cmd, uint32_t dw, uint32_t id);

/* ---- log ---- */
static int g_tri_fd = -1;
static char g_tri_buf[TRIANGLE_LOG_BUF];
static unsigned g_tri_len;
static void tri_flush(void) {
    if (g_tri_fd >= 0 && g_tri_len) {
        sceKernelWrite(g_tri_fd, g_tri_buf, g_tri_len);
        sceKernelFsync(g_tri_fd);
    }
    g_tri_len = 0;
}
static void tri_s(const char* s) {
    while (*s) {
        if (g_tri_len >= TRIANGLE_LOG_BUF - 1)
            tri_flush();
        g_tri_buf[g_tri_len++] = *s++;
    }
}
static void tri_u(unsigned long long v) {
    char t[24];
    t[lg_u64(t, v)] = 0;
    tri_s(t);
}
static void tri_i(long long v) {
    char t[24];
    t[lg_i64(t, v)] = 0;
    tri_s(t);
}
static void tri_x(unsigned long long v, int digits) {
    static const char h[] = "0123456789abcdef";
    char t[20];
    int n = 0;
    t[n++] = '0';
    t[n++] = 'x';
    for (int i = digits - 1; i >= 0; i--)
        t[n++] = h[(v >> (i * 4)) & 0xf];
    t[n] = 0;
    tri_s(t);
}
static void tri_rect(const int* r) {
    if (r[0] >= r[2] || r[1] >= r[3]) {
        tri_s("empty");
        return;
    }
    tri_i(r[0]);
    tri_s(",");
    tri_i(r[1]);
    tri_s("-");
    tri_i(r[2]);
    tri_s(",");
    tri_i(r[3]);
}

/* ---- files: the first of trace_init's folders where a file can be created (shadPS4 has no
   /user/data; its trace goes to /data/ShadCube4/) ---- */
static char g_tri_log_path[96], g_tri_state_path[96], g_tri_mem_path[96];
static void tri_join(char* out, const char* dir, const char* name) {
    int n = 0;
    while (*dir && n < 94)
        out[n++] = *dir++;
    while (*name && n < 95)
        out[n++] = *name++;
    out[n] = 0;
}
static int tri_paths(void) {
    static const char* const dirs[] = {"/user/data/ShadCube4/", DATA_DIR_NEW, DATA_DIR_OLD, "",
                                       "/mnt/sandbox/SHAD00004/data/"};
    if (g_tri_state_path[0])
        return 1;
    sceKernelMkdir("/user/data/ShadCube4", 0777);
    for (int i = 0; i < (int)(sizeof(dirs) / sizeof(dirs[0])); i++) {
        char probe[96];
        tri_join(probe, dirs[i], "triangle.dir");
        int fd = sceKernelOpen(probe, 0x601, 0x1FF);
        if (fd < 0)
            continue;
        sceKernelClose(fd);
        tri_join(g_tri_log_path, dirs[i], "ShadCube4 triangle.log");
        tri_join(g_tri_state_path, dirs[i], "triangle.state");
        tri_join(g_tri_mem_path, dirs[i], "triangle.mem");
        return 1;
    }
    return 0;
}

/* ---- state ---- */
struct TriangleState {
    char build[32];
    int32_t next, inflight;
    int32_t mem; /* 0 not run, 1 running, 2 done (results in triangle.mem) */
    int32_t rp_bad;
};
static void tri_state_save(const struct TriangleState* st) {
    int fd = sceKernelOpen(g_tri_state_path, 0x601, 0x1FF);
    if (fd < 0)
        return;
    sceKernelWrite(fd, st, sizeof(*st));
    sceKernelFsync(fd);
    sceKernelClose(fd);
}
static int tri_streq(const char* a, const char* b) {
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static void tri_state_load(struct TriangleState* st) {
    my_memset(st, 0, sizeof(*st));
    int fd = sceKernelOpen(g_tri_state_path, 0, 0);
    long n = -1;
    if (fd >= 0) {
        n = sceKernelRead(fd, st, sizeof(*st));
        sceKernelClose(fd);
    }
    st->build[sizeof(st->build) - 1] = 0;
    if (n != (long)sizeof(*st) || !tri_streq(st->build, TRIANGLE_BUILD)) {
        my_memset(st, 0, sizeof(*st));
        for (int i = 0; TRIANGLE_BUILD[i]; i++)
            st->build[i] = TRIANGLE_BUILD[i];
        st->inflight = -1;
    }
}

/* ==== MEM: the app's memory sequence, at the start of main() ====================================
 */
#define TRI_VQ_MAX 24
#define TRI_VQ_END 0x204000000ull
/* One run of the app's sequence, after a filler map of filler bytes (0: none). */
struct TriangleMemRun {
    uint64_t filler, a_filler;
    int32_t r_filler, r_mmap, r_fa, r_fm, r_ia, r_im, r_fix, fix_made;
    uint64_t a_mmap, f_phys, f_va, i_phys, i_va, target, fix_va;
    int32_t q_ret[2];
    uint64_t q_start[2], q_end[2], q_off[2];
    uint32_t q_prot[2], q_type[2];
    char q_class[2]; /* f free, F the frame, o other */
    uint32_t f_before[2][4], f_after[2][4], i_val[4];
};
#define TRI_MEM_RUNS 3
struct TriangleMem {
    char build[32];
    struct TriangleMemRun run[TRI_MEM_RUNS];
    int32_t vq_n, vq_ret;
    uint64_t vq_start[TRI_VQ_MAX], vq_end[TRI_VQ_MAX];
    uint32_t vq_prot[TRI_VQ_MAX], vq_type[TRI_VQ_MAX], vq_flags[TRI_VQ_MAX];
    char vq_name[TRI_VQ_MAX][32];
    int32_t h_ret[4];
    uint64_t h_three, h_flex, h_direct;
};
static struct TriangleMem g_tri_mem;
/* Every mapped range from 0x200000000 up to TRI_VQ_END (VirtualQuery, SCE_KERNEL_VQ_FIND_NEXT). */
static void tri_mem_walk(void) {
    struct TriangleMem* m = &g_tri_mem;
    uint64_t a = 0x200000000ull;
    while (m->vq_n < TRI_VQ_MAX) {
        uint8_t info[0x48];
        my_memset(info, 0, sizeof(info));
        m->vq_ret = sceKernelVirtualQuery((const void*)(uintptr_t)a, 1, info, sizeof(info));
        if (m->vq_ret != 0)
            break;
        uint64_t start, end;
        my_memcpy(&start, info + 0x00, 8);
        my_memcpy(&end, info + 0x08, 8);
        if (start >= TRI_VQ_END || end <= a)
            break;
        int k = m->vq_n++;
        m->vq_start[k] = start;
        m->vq_end[k] = end;
        my_memcpy(&m->vq_prot[k], info + 0x18, 4);
        my_memcpy(&m->vq_type[k], info + 0x1C, 4);
        m->vq_flags[k] = info[0x20];
        my_memcpy(m->vq_name[k], info + 0x21, 31);
        m->vq_name[k][31] = 0;
        a = end;
    }
}
static void tri_mem_query(struct TriangleMemRun* m, int k, uint64_t a) {
    uint8_t info[0x48];
    my_memset(info, 0, sizeof(info));
    m->q_ret[k] = sceKernelVirtualQuery((const void*)(uintptr_t)a, 0, info, sizeof(info));
    my_memcpy(&m->q_start[k], info + 0x00, 8);
    my_memcpy(&m->q_end[k], info + 0x08, 8);
    my_memcpy(&m->q_off[k], info + 0x10, 8);
    my_memcpy(&m->q_prot[k], info + 0x18, 4);
    my_memcpy(&m->q_type[k], info + 0x1C, 4);
    if (m->q_ret[k] != 0)
        m->q_class[k] = 'f';
    else if (m->q_start[k] >= m->f_va && m->q_end[k] <= m->f_va + 0x7F8000ull)
        m->q_class[k] = 'F';
    else
        m->q_class[k] = 'o';
}
/* Three 16 KiB pages mapped together, the middle one unmapped: does a 16 KiB map at an address the
   kernel picks (flexible, then direct) land in that hole? */
static void tri_mem_hole(void) {
    struct TriangleMem* m = &g_tri_mem;
    void* three = mmap(0, 0xC000, 3, 0x1002, -1, 0);
    m->h_ret[0] = three == (void*)-1 ? -1 : 0;
    if (m->h_ret[0] != 0)
        return;
    m->h_three = (uint64_t)(uintptr_t)three;
    munmap((uint8_t*)three + 0x4000, 0x4000);
    void* flex = mmap(0, 0x4000, 3, 0x1002, -1, 0);
    m->h_ret[1] = flex == (void*)-1 ? -1 : 0;
    if (m->h_ret[1] == 0) {
        m->h_flex = (uint64_t)(uintptr_t)flex;
        munmap(flex, 0x4000);
    }
    long phys = 0;
    m->h_ret[2] = sceKernelAllocateMainDirectMemory(0x4000, 0x4000, 0, &phys);
    if (m->h_ret[2] == 0) {
        void* direct = 0;
        m->h_ret[3] = sceKernelMapDirectMemory(&direct, 0x4000, 0x33, 0, phys, 0x4000);
        if (m->h_ret[3] == 0) {
            m->h_direct = (uint64_t)(uintptr_t)direct;
            sceKernelMunmap(direct, 0x4000);
        }
        sceKernelReleaseDirectMemory(phys, 0x4000);
    }
    munmap(three, 0x4000);
    munmap((uint8_t*)three + 0x8000, 0x4000);
}
/* The app's sequence; with a filler first, so its mmap ends filler bytes further on. */
static void tri_mem_sequence(struct TriangleMemRun* m, uint64_t filler) {
    m->filler = filler;
    if (filler != 0) {
        void* fl = mmap(0, filler, 3, 0x1002, -1, 0);
        m->r_filler = fl == (void*)-1 ? -1 : 0;
        m->a_filler = (uint64_t)(uintptr_t)fl;
    }
    void* a = mmap(0, 0x4000, 3, 0x1002, -1, 0);
    m->a_mmap = (uint64_t)(uintptr_t)a;
    m->r_mmap = (a == (void*)-1) ? -1 : 0;
    long fp = 0, ip = 0;
    void *f = 0, *iv = 0;
    m->r_fa = sceKernelAllocateMainDirectMemory(0x7F8000, 0x10000, 3, &fp);
    if (m->r_fa == 0)
        m->r_fm = sceKernelMapDirectMemory(&f, 0x7F8000, 0x33, 0, fp, 0x10000);
    m->f_phys = (uint64_t)fp;
    m->f_va = (uint64_t)(uintptr_t)f;
    m->r_ia = sceKernelAllocateMainDirectMemory(0x10000, 0x4000, 0, &ip);
    m->i_phys = (uint64_t)ip;
    if (m->r_fa == 0 && m->r_fm == 0) {
        my_memset(f, 0xFF, 0x7F8000);
        for (int k = 0; k < 4; k++) {
            m->f_before[0][k] = ((volatile uint32_t*)f)[k];
            m->f_before[1][k] = ((volatile uint32_t*)f)[0x1000 + k];
        }
    }
    if (m->r_ia == 0) {
        m->r_im = sceKernelMapDirectMemory(&iv, 0x8000, 0x33, 0, ip + 0x8000, 0x4000);
        m->i_va = (uint64_t)(uintptr_t)iv;
    }
    if (m->r_ia == 0 && m->r_im == 0 && m->r_fa == 0 && m->r_fm == 0) {
        my_memset(iv, 0, 0x8000);
        m->target = m->i_va + 0x8000;
        tri_mem_query(m, 0, m->target);
        tri_mem_query(m, 1, m->target + 0x4000);
        if (m->q_class[0] != 'o' && m->q_class[1] != 'o') {
            void* t = (void*)(uintptr_t)m->target;
            m->r_fix = sceKernelMapDirectMemory(&t, 0x8000, 0x33, 0x10, ip, 0x4000);
            m->fix_va = (uint64_t)(uintptr_t)t;
            m->fix_made = m->r_fix == 0;
            if (m->fix_made) {
                ((volatile uint32_t*)t)[0] = 0x11223344u;
                ((volatile uint32_t*)t)[0x1000] = 0x55667788u;
            }
        }
        for (int k = 0; k < 4; k++) {
            m->f_after[0][k] = ((volatile uint32_t*)f)[k];
            m->f_after[1][k] = ((volatile uint32_t*)f)[0x1000 + k];
            m->i_val[k] = ((volatile uint32_t*)iv)[k];
        }
    }
    if (m->fix_made)
        sceKernelMunmap((void*)(uintptr_t)m->fix_va, 0x8000);
    if (iv)
        sceKernelMunmap(iv, 0x8000);
    if (f)
        sceKernelMunmap(f, 0x7F8000);
    if (m->r_mmap == 0)
        munmap(a, 0x4000);
    if (m->r_fa == 0)
        sceKernelReleaseDirectMemory(fp, 0x7F8000);
    if (m->r_ia == 0)
        sceKernelReleaseDirectMemory(ip, 0x10000);
    if (m->r_filler == 0 && m->filler != 0)
        munmap((void*)(uintptr_t)m->a_filler, m->filler);
}
static void triangle_mem_probe(void) {
    struct TriangleState st;
    if (!tri_paths())
        return; /* no folder takes a file: nothing could be logged */
    tri_state_load(&st);
    if (st.mem != 0)
        return; /* done, or it crashed (1): the log step reports it */
    st.mem = 1;
    tri_state_save(&st);
    struct TriangleMem* m = &g_tri_mem;
    my_memset(m, 0, sizeof(*m));
    for (int i = 0; TRIANGLE_BUILD[i]; i++)
        m->build[i] = TRIANGLE_BUILD[i];
    tri_mem_walk();
    static const uint64_t k_filler[TRI_MEM_RUNS] = {0, 0x4000, 0x8000};
    for (int v = 0; v < TRI_MEM_RUNS; v++)
        tri_mem_sequence(&m->run[v], k_filler[v]);
    tri_mem_hole();
    int fd = sceKernelOpen(g_tri_mem_path, 0x601, 0x1FF);
    if (fd >= 0) {
        sceKernelWrite(fd, m, sizeof(*m));
        sceKernelFsync(fd);
        sceKernelClose(fd);
    }
    st.mem = 2;
    tri_state_save(&st);
}
static void tri_kv(const char* k, unsigned long long v) {
    tri_s(k);
    tri_s("=");
    tri_x(v, v >> 32 ? 12 : 8);
    tri_s(" ");
}
static void tri_kd(const char* k, long long v) {
    tri_s(k);
    tri_s("=");
    tri_i(v);
    tri_s(" ");
}
/* sceKernelGetModuleInfo: size, name[256], 4 segments (address, size, protection), count. */
#define TRI_MODULE_INFO_SIZE 0x160
static uint64_t tri_hex_value(const char* s) {
    uint64_t v = 0;
    for (; *s; s++) {
        int d = *s >= '0' && *s <= '9'   ? *s - '0'
                : *s >= 'a' && *s <= 'f' ? *s - 'a' + 10
                : *s >= 'A' && *s <= 'F' ? *s - 'A' + 10
                                         : -1;
        if (d < 0)
            break;
        v = v * 16 + (uint64_t)d;
    }
    return v;
}
/* Every loaded module with its segments; each "anon:<address>" range from the walk with the module
   and offset that address is in. */
static void tri_mem_modules(void) {
    static int handles[256];
    static uint8_t infos[64][TRI_MODULE_INFO_SIZE];
    unsigned long count = 0;
    int r = sceKernelGetModuleList(handles, 256, &count);
    tri_s("modules:");
    tri_kd(" ret", r);
    tri_kd("count", (long long)count);
    tri_s("\n");
    if (r != 0)
        return;
    if (count > 64)
        count = 64;
    for (unsigned long m = 0; m < count; m++) {
        uint8_t* info = infos[m];
        my_memset(info, 0, TRI_MODULE_INFO_SIZE);
        uint64_t size = TRI_MODULE_INFO_SIZE;
        my_memcpy(info, &size, 8);
        int ri = sceKernelGetModuleInfo(handles[m], info);
        info[8 + 255] = 0;
        tri_s("  ");
        tri_kd("handle", handles[m]);
        tri_kd("ret", ri);
        tri_s("name=\"");
        tri_s((const char*)info + 8);
        tri_s("\"");
        uint32_t nseg;
        my_memcpy(&nseg, info + 0x148, 4);
        for (uint32_t k = 0; k < nseg && k < 4; k++) {
            uint64_t a;
            uint32_t sz;
            my_memcpy(&a, info + 0x108 + 16 * k, 8);
            my_memcpy(&sz, info + 0x110 + 16 * k, 4);
            tri_s(" ");
            tri_x(a, 12);
            tri_s("+");
            tri_x(sz, 8);
        }
        tri_s("\n");
    }
    struct TriangleMem* mm = &g_tri_mem;
    for (int k = 0; k < mm->vq_n && k < TRI_VQ_MAX; k++) {
        const char* n = mm->vq_name[k];
        if (!(n[0] == 'a' && n[1] == 'n' && n[2] == 'o' && n[3] == 'n' && n[4] == ':'))
            continue;
        uint64_t a = tri_hex_value(n + 5);
        tri_s("  ");
        tri_s(n);
        tri_s(" ->");
        int found = 0;
        for (unsigned long m = 0; m < count && !found; m++) {
            uint32_t nseg;
            my_memcpy(&nseg, infos[m] + 0x148, 4);
            for (uint32_t s = 0; s < nseg && s < 4; s++) {
                uint64_t base;
                uint32_t sz;
                my_memcpy(&base, infos[m] + 0x108 + 16 * s, 8);
                my_memcpy(&sz, infos[m] + 0x110 + 16 * s, 4);
                if (a >= base && a < base + sz) {
                    tri_s(" ");
                    tri_s((const char*)infos[m] + 8);
                    tri_s(" segment ");
                    tri_u(s);
                    tri_s(" +");
                    tri_x(a - base, 8);
                    found = 1;
                    break;
                }
            }
        }
        tri_s(found ? "\n" : " no module\n");
    }
}
static void tri_mem_report(int mem_state) {
    tri_s("### MEM: the app's memory sequence at the start of main()\n");
    if (mem_state == 1) {
        tri_s("CRASHED: the app ended during it\nsummary MEM: CRASHED\n\n");
        return;
    }
    struct TriangleMem* m = &g_tri_mem;
    int fd = sceKernelOpen(g_tri_mem_path, 0, 0);
    long n = -1;
    if (fd >= 0) {
        n = sceKernelRead(fd, m, sizeof(*m));
        sceKernelClose(fd);
    }
    m->build[sizeof(m->build) - 1] = 0;
    if (n != (long)sizeof(*m) || !tri_streq(m->build, TRIANGLE_BUILD)) {
        tri_s("no results file\nsummary MEM: MISSING\n\n");
        return;
    }
    tri_s("mapped from 0x200000000 before it (find next):");
    tri_kd(" ranges", m->vq_n);
    tri_kd("last_ret", m->vq_ret);
    tri_s("\n");
    for (int k = 0; k < m->vq_n && k < TRI_VQ_MAX; k++) {
        tri_s("  ");
        tri_kv("start", m->vq_start[k]);
        tri_kv("end", m->vq_end[k]);
        tri_kv("prot", m->vq_prot[k]);
        tri_kv("type", m->vq_type[k]);
        tri_kv("flags", m->vq_flags[k]);
        tri_s("name=\"");
        m->vq_name[k][31] = 0;
        tri_s(m->vq_name[k]);
        tri_s("\"\n");
    }
    tri_mem_modules();
    tri_s("hole: three pages ");
    tri_kd("ret", m->h_ret[0]);
    tri_kv("at", m->h_three);
    tri_s("hole ");
    tri_kv("at", m->h_three + 0x4000);
    tri_s("\n  next flexible 16 KiB ");
    tri_kd("ret", m->h_ret[1]);
    tri_kv("at", m->h_flex);
    tri_s("\n  next direct 16 KiB ");
    tri_kd("alloc", m->h_ret[2]);
    tri_kd("map", m->h_ret[3]);
    tri_kv("at", m->h_direct);
    tri_s("\n  summary hole: ");
    tri_s(m->h_ret[0] != 0 ? "NOT RUN"
          : m->h_flex == m->h_three + 0x4000 && m->h_direct == m->h_three + 0x4000
              ? "BOTH FILL THE HOLE"
          : m->h_flex == m->h_three + 0x4000   ? "FLEXIBLE FILLS THE HOLE, DIRECT NOT"
          : m->h_direct == m->h_three + 0x4000 ? "DIRECT FILLS THE HOLE, FLEXIBLE NOT"
                                               : "NEITHER FILLS THE HOLE");
    tri_s("\n");
    for (int v = 0; v < TRI_MEM_RUNS; v++) {
        const struct TriangleMemRun* m = &g_tri_mem.run[v];
        tri_s("run ");
        tri_u((unsigned)v);
        tri_s(": ");
        tri_kv("filler", m->filler);
        tri_kd("ret", m->r_filler);
        tri_kv("at", m->a_filler);
        tri_s("\n");
        tri_kd("mmap_ret", m->r_mmap);
        tri_kv("mmap", m->a_mmap);
        tri_s("\n");
        tri_kd("frame_alloc", m->r_fa);
        tri_kv("phys", m->f_phys);
        tri_kd("map", m->r_fm);
        tri_kv("va", m->f_va);
        tri_kv("end", m->f_va + 0x7F8000ull);
        tri_s("\n");
        tri_kd("index_alloc", m->r_ia);
        tri_kv("phys", m->i_phys);
        tri_kd("map_second_half", m->r_im);
        tri_kv("va", m->i_va);
        tri_s("\n");
        tri_kv("fixed_target", m->target);
        tri_s("\n");
        for (int k = 0; k < 2; k++) {
            tri_s("  query ");
            tri_kv("at", m->target + 0x4000ull * (uint64_t)k);
            tri_kd("ret", m->q_ret[k]);
            tri_kv("start", m->q_start[k]);
            tri_kv("end", m->q_end[k]);
            tri_kv("offset", m->q_off[k]);
            tri_kv("prot", m->q_prot[k]);
            tri_kv("type", m->q_type[k]);
            tri_s("class=");
            char c[2] = {m->q_class[k], 0};
            tri_s(c);
            tri_s("\n");
        }
        tri_kd("fixed_made", m->fix_made);
        tri_kd("fixed_ret", m->r_fix);
        tri_kv("fixed_va", m->fix_va);
        tri_s("\n");
        tri_s("relative: mmap-0x200000000=");
        tri_x(m->a_mmap - 0x200000000ull, 8);
        tri_s(" frame-mmap=");
        tri_x(m->f_va - m->a_mmap, 8);
        tri_s(" index-mmap=");
        tri_x(m->i_va - m->a_mmap, 8);
        tri_s(" target_overlaps_frame=");
        int ov = m->target < m->f_va + 0x7F8000ull && m->target + 0x8000ull > m->f_va;
        tri_u((unsigned)ov);
        tri_s("\n");
        for (int k = 0; k < 2; k++) {
            tri_s(k ? "frame+0x4000 before " : "frame+0 before ");
            for (int j = 0; j < 4; j++) {
                tri_x(m->f_before[k][j], 8);
                tri_s(" ");
            }
            tri_s(" after ");
            for (int j = 0; j < 4; j++) {
                tri_x(m->f_after[k][j], 8);
                tri_s(" ");
            }
            tri_s("\n");
        }
        tri_s("index first half (through its own address) ");
        for (int j = 0; j < 4; j++) {
            tri_x(m->i_val[j], 8);
            tri_s(" ");
        }
        tri_s("\nsummary MEM run ");
        tri_u((unsigned)v);
        tri_s(": ");
        tri_s(!m->fix_made ? "NO FIXED MAP"
              : ov         ? "FIXED MAP OVER THE FRAME"
                           : "FIXED MAP NOT OVER THE FRAME");

        tri_s("\n\n");
    }
}

/* ==== GPU context ==============================================================================
 */
struct TriangleContext {
    uint32_t* dcb;
    volatile uint32_t* fence; /* [0] [1] EOP fences, [16] the WAIT_REG_MEM label */
    uint32_t fv;
    uint8_t* data;   /* 256 bytes, byte a = a */
    uint8_t* rpdata; /* the app's 5 vertices (pos vec2, clr vec3) */
    uint32_t* tab;   /* V# tables / shader tables, 256 bytes each */
    uint32_t* out;   /* fetch results: 512 bytes per case */
    uint32_t* rt;    /* 256 x 128 RGBA8 linear */
    uint32_t* map;   /* coverage map, 256 x 128 */
    uint32_t* scratch_map;
    uint16_t* ib;    /* 32768 indices */
    uint32_t* flags; /* 65536 */
    void *vs_fetch, *vs_full, *vs_index, *vs_raw, *vs_raw2, *vs_pos, *ps_cov, *fetch;
    /* RP */
    void *rp_vs, *rp_ps, *rp_fetch;
    uint32_t* rp_vsharps; /* pos, clr */
    uint32_t* rp_test_vsharp;
    uint32_t* rp_test;
    uint8_t* rp_vertices;
    uint16_t* rp_vindex;
    uint16_t* rp_index; /* 64 KiB, the halves mapped in reverse */
    volatile uint32_t* rp_wait;
};
static struct TriangleContext g_tri;

static void* tri_alloc(unsigned long size, unsigned long align) {
    return gpu_alloc_typed(size, align, MEM_TYPE_ONION);
}
/* 64 KiB: one VA range of our own, then its halves remapped in reverse (the app's
   dmem_big_index: VA + 0 -> physical + 32 KiB, VA + 32 KiB -> physical + 0). */
static uint16_t* tri_alloc_reversed(void) {
    long phys = 0;
    void* va = 0;
    if (sceKernelAllocateDirectMemory(0, 0x600000000L, 0x10000, 0x4000, 0, (unsigned long*)&phys))
        return 0;
    if (sceKernelMapDirectMemory(&va, 0x10000, 0x33, 0, phys, 0x4000))
        return 0;
    void* lo = va;
    void* hi = (uint8_t*)va + 0x8000;
    if (sceKernelMapDirectMemory(&lo, 0x8000, 0x33, 0x10, phys + 0x8000, 0x4000) ||
        sceKernelMapDirectMemory(&hi, 0x8000, 0x33, 0x10, phys, 0x4000))
        return 0;
    my_memset(va, 0, 0x10000);
    return (uint16_t*)va;
}

/* The app's shaders, byte for byte (its main.cpp), and its stage registers. */
static const uint32_t k_rp_fetch[] = {0xC0820300, 0xBF8C007F, 0xE00C2000, 0x80010400, 0xC0820304,
                                      0xBF8C007F, 0xE00C2000, 0x80010800, 0xBF8C0000, 0xBE802000};
static const uint32_t k_rp_vs[] = {0xBEEB03FF, 0x00000008, 0xBE802100, 0xF80008CF, 0x07060504,
                                   0xF800020F, 0x0B0A0908, 0xBF810000, 0x000AAA39, 0x00080000,
                                   0x5B000000, 0x00010301, 0x0000D0D0, 0x00000014, 0x00000012,
                                   0x00020017, 0x00000302, 0x046D611C, 0x5362724F, 0x07726468,
                                   0x00002045, 0x050C0202, 0x00EFEF6F, 0x00000000, 0x5F1F362F};
static const uint32_t k_rp_ps[] = {0xBEEB03FF, 0x00000008, 0xBEFC0300, 0xC80C0000, 0xC80D0001,
                                   0xC8080100, 0xC8090101, 0x5E040503, 0xC80C0200, 0xC8000300,
                                   0xC80D0201, 0xC8010301, 0x5E000103, 0xF8001C0F, 0x00000002,
                                   0xBF810000, 0x00000302, 0x046D611C, 0x5362724F, 0x07726468,
                                   0x00004041, 0x05080002, 0x48BDAEE3, 0x00000000, 0x46B3C0B6};
static const float k_rp_vertices[5][5] = {{0.0f, 0.5f, 1.0f, 0.0f, 0.0f},
                                          {0.5f, -0.5f, 0.0f, 1.0f, 0.0f},
                                          {-0.5f, -0.5f, 0.0f, 0.0f, 1.0f},
                                          {0.75f, 0.5f, 1.0f, 1.0f, 1.0f},
                                          {0.0f, 0.5f, 1.0f, 0.0f, 0.0f}};
static const short k_rp_vindex[9] = {0, 0, 0, 1, 0, 3, 0, 3, 2};

static int triangle_alloc(struct TriangleContext* c) {
    my_memset(c, 0, sizeof(*c));
    c->dcb = (uint32_t*)tri_alloc(TRIANGLE_DCB_DW * 4, 0x4000);
    c->fence = (volatile uint32_t*)tri_alloc(0x1000, 0x1000);
    c->data = (uint8_t*)tri_alloc(0x1000, 0x1000);
    c->rpdata = (uint8_t*)tri_alloc(0x1000, 0x1000);
    c->tab = (uint32_t*)tri_alloc(0x10000, 0x1000);
    c->out = (uint32_t*)tri_alloc(0x10000, 0x1000);
    c->rt = (uint32_t*)tri_alloc(TRIANGLE_RT_PX * 4, 0x10000);
    c->map = (uint32_t*)tri_alloc(TRIANGLE_RT_PX * 4, 0x10000);
    c->scratch_map = (uint32_t*)tri_alloc(TRIANGLE_RT_PX * 4, 0x10000);
    c->ib = (uint16_t*)tri_alloc(TRIANGLE_INDICES * 2, 0x10000);
    c->flags = (uint32_t*)tri_alloc(65536 * 4, 0x10000);
    c->vs_fetch = tri_alloc(sizeof(tri_vs_fetch_bin), 0x1000);
    c->vs_full = tri_alloc(sizeof(tri_vs_full_bin), 0x1000);
    c->vs_index = tri_alloc(sizeof(tri_vs_index_bin), 0x1000);
    c->vs_raw = tri_alloc(sizeof(tri_vs_raw_bin), 0x1000);
    c->vs_raw2 = tri_alloc(sizeof(tri_vs_raw2_bin), 0x1000);
    c->vs_pos = tri_alloc(sizeof(tri_vs_pos_bin), 0x1000);
    c->ps_cov = tri_alloc(sizeof(tri_ps_cov_bin), 0x1000);
    c->fetch = tri_alloc(sizeof(tri_fetch_bin), 0x1000);
    c->rp_vs = tri_alloc(sizeof(k_rp_vs), 0x1000);
    c->rp_ps = tri_alloc(sizeof(k_rp_ps), 0x1000);
    c->rp_fetch = tri_alloc(sizeof(k_rp_fetch), 0x1000);
    c->rp_vsharps = (uint32_t*)tri_alloc(0x1000, 0x1000);
    c->rp_test_vsharp = c->rp_vsharps + 16;
    c->rp_test = c->rp_vsharps + 32;
    c->rp_vertices = (uint8_t*)tri_alloc(0x1000, 0x1000);
    c->rp_vindex = (uint16_t*)tri_alloc(0x1000, 0x1000);
    c->rp_wait = (volatile uint32_t*)tri_alloc(0x1000, 0x1000);
    c->rp_index = tri_alloc_reversed();
    if (!(c->dcb && c->fence && c->data && c->rpdata && c->tab && c->out && c->rt && c->map &&
          c->scratch_map && c->ib && c->flags && c->vs_fetch && c->vs_full && c->vs_index &&
          c->vs_raw && c->vs_raw2 && c->vs_pos && c->ps_cov && c->fetch && c->rp_vs && c->rp_ps && c->rp_fetch &&
          c->rp_vsharps && c->rp_vertices && c->rp_vindex && c->rp_wait && c->rp_index))
        return 0;
    my_memcpy(c->vs_fetch, tri_vs_fetch_bin, sizeof(tri_vs_fetch_bin));
    my_memcpy(c->vs_full, tri_vs_full_bin, sizeof(tri_vs_full_bin));
    my_memcpy(c->vs_index, tri_vs_index_bin, sizeof(tri_vs_index_bin));
    my_memcpy(c->vs_raw, tri_vs_raw_bin, sizeof(tri_vs_raw_bin));
    my_memcpy(c->vs_raw2, tri_vs_raw2_bin, sizeof(tri_vs_raw2_bin));
    my_memcpy(c->vs_pos, tri_vs_pos_bin, sizeof(tri_vs_pos_bin));
    my_memcpy(c->ps_cov, tri_ps_cov_bin, sizeof(tri_ps_cov_bin));
    my_memcpy(c->fetch, tri_fetch_bin, sizeof(tri_fetch_bin));
    my_memcpy(c->rp_vs, k_rp_vs, sizeof(k_rp_vs));
    my_memcpy(c->rp_ps, k_rp_ps, sizeof(k_rp_ps));
    my_memcpy(c->rp_fetch, k_rp_fetch, sizeof(k_rp_fetch));
    for (int i = 0; i < 256; i++)
        c->data[i] = (uint8_t)i;
    my_memcpy(c->rpdata, k_rp_vertices, sizeof(k_rp_vertices));
    c->fence[0] = c->fence[1] = 0;
    return 1;
}

/* V#: base, stride, records, dst_sel (x | y << 3 | z << 6 | w << 9), number and data format. */
static void tri_vsharp(uint32_t* v, uint64_t base, uint32_t stride, uint32_t records, uint32_t dst,
                       uint32_t nfmt, uint32_t dfmt) {
    v[0] = (uint32_t)base;
    v[1] = ((uint32_t)(base >> 32) & 0xFFFFu) | ((stride & 0x3FFFu) << 16);
    v[2] = records;
    v[3] = (dst & 0xFFFu) | (nfmt << 12) | (dfmt << 15);
}
#define TRI_DST_XYZW (4u | (5u << 3) | (6u << 6) | (7u << 9))
#define TRI_DST_XY01 (4u | (5u << 3) | (0u << 6) | (1u << 9))
#define TRI_DST_XYZ0 (4u | (5u << 3) | (6u << 6) | (0u << 9))

/* ---- command buffer pieces ---- */
static void tri_begin(struct PM4Builder* b, struct TriangleContext* c) {
    pm4_init(b, c->dcb, TRIANGLE_DCB_DW);
    int w = sceGnmDrawInitDefaultHardwareState350(b->buf + b->off, b->cap - b->off);
    if (w > 0)
        b->off += (uint32_t)w;
    pm4_acquire_mem(b, COHER_SH_ICACHE_ENA | COHER_SH_KCACHE_ENA | COHER_TCL1_ACTION_ENA |
                           COHER_TC_ACTION_ENA);
    pm4_context_control(b);
}
static void tri_eop(struct PM4Builder* b, volatile uint32_t* addr, uint32_t v) {
    uint64_t a = (uint64_t)(uintptr_t)addr;
    pm4_emit(b, pm4_type3(0x47, 5));
    pm4_emit(b, 0x14u | (5u << 8)); /* CACHE_FLUSH_AND_INV_TS, EVENT_INDEX 5 */
    pm4_emit(b, (uint32_t)(a & 0xFFFFFFFCu));
    pm4_emit(b, ((uint32_t)(a >> 32) & 0xFFFFu) | (1u << 29));
    pm4_emit(b, v);
    pm4_emit(b, 0);
}
/* End: PS_PARTIAL_FLUSH, caches to memory, two EOPs (as alpha-to-mask: GFX7 needs two for all
   engines to be idle). */
static void tri_end(struct PM4Builder* b, struct TriangleContext* c) {
    pm4_emit(b, pm4_type3(0x46, 1));
    pm4_emit(b, 0x10u | (4u << 8));
    pm4_acquire_mem(b, COHER_TC_ACTION_ENA | COHER_TCL1_ACTION_ENA | COHER_CB_ACTION_ENA |
                           COHER_DB_ACTION_ENA | COHER_CB_DEST_BASE_ENA | (1u << 14));
    c->fv++;
    tri_eop(b, c->fence + 1, c->fv);
    tri_eop(b, c->fence, c->fv);
}
/* Submits and waits: 0 done, -1 fence timeout, -2 not submitted. */
static int tri_kick(struct TriangleContext* c, struct PM4Builder* b) {
    if (b->overflow)
        return -2;
    uint32_t sz = b->off * 4;
    void* a[1] = {c->dcb};
    if (sceGnmSubmitCommandBuffers(1, a, &sz, 0, 0) != 0)
        return -2;
    sceGnmSubmitDone();
    return 0;
}
static int tri_wait(struct TriangleContext* c) {
    uint64_t t0 = sceKernelGetProcessTime();
    while (*c->fence < c->fv) {
        if (sceKernelGetProcessTime() - t0 > TRIANGLE_TIMEOUT_US)
            return -1;
        sceKernelUsleep(100);
    }
    return 0;
}

/* Shared state of the S and I draws: 256 x 128 viewport (y down), one parameter, the PS inputs
   PERSP_CENTER + POS_X / POS_Y_FLOAT, linear RGBA8 UNORM target, no depth. */
#define TRI_CB_INFO ((0xAu << 2) | (1u << 7) | (1u << 15))
static void tri_common(struct PM4Builder* b, struct TriangleContext* c) {
    pm4_set_context_reg(b, CTX_VGT_GS_ONCHIP_CNTL, VGT_GS_ONCHIP_CNTL_SAFE);
    pm4_emit(b, pm4_type3(PM4_SET_CONTEXT_REG, 7));
    pm4_emit(b, CTX_VIEWPORT0);
    pm4_emit_f(b, TRIANGLE_RT_W * 0.5f);
    pm4_emit_f(b, TRIANGLE_RT_W * 0.5f);
    pm4_emit_f(b, TRIANGLE_RT_H * -0.5f);
    pm4_emit_f(b, TRIANGLE_RT_H * 0.5f);
    pm4_emit_f(b, 1.0f);
    pm4_emit_f(b, 0.0f);
    {
        uint32_t z[2] = {0x00000000u, 0x3F800000u};
        pm4_set_context_regs(b, CTX_VIEWPORT_ZMIN0, z, 2);
    }
    pm4_set_context_reg(b, CTX_INDEX_OFFSET, 0);
    pm4_set_context_reg(b, CTX_PS_INPUT_CNTL_0, 0);
    pm4_set_context_reg(b, CTX_VS_OUTPUT_CONFIG, 0);
    pm4_set_context_reg(b, CTX_PS_INPUT_ENA, 0x302);
    pm4_set_context_reg(b, CTX_PS_INPUT_ADDR, 0x302);
    pm4_set_context_reg(b, CTX_NUM_INTERP, 1);
    pm4_set_context_reg(b, CTX_SHADER_POS_FORMAT, 4);
    pm4_set_context_reg(b, CTX_COLOR_CONTROL, 0x00CC0010u);
    pm4_set_context_reg(b, CTX_SPI_BARYC_CNTL, 0);
    pm4_set_context_reg(b, CTX_CLIPPER_CONTROL, 1u << 19);
    pm4_set_context_reg(b, CTX_VIEWPORT_CONTROL, 0x43Fu);
    pm4_set_context_reg(b, CTX_VS_OUTPUT_CONTROL, 0);
    pm4_set_context_reg(b, CTX_BLEND_CONTROL0, 0);
    pm4_set_context_reg(b, CTX_DEPTH_CONTROL, 0);
    pm4_set_context_reg(b, CTX_DB_Z_INFO, 0);
    pm4_set_context_reg(b, CTX_DB_SHADER_CONTROL, 0);
    pm4_set_context_reg(b, CTX_Z_EXPORT_FORMAT, 0);
    pm4_set_context_reg(b, CTX_COLOR_EXPORT_FORMAT, 9);
    pm4_set_context_reg(b, CTX_COLOR_TARGET_MASK, 0xF);
    pm4_set_context_reg(b, CTX_COLOR_SHADER_MASK, 0xF);
    emit_msaa_state(b, 1);
    {
        uint32_t cb = (uint32_t)((uint64_t)(uintptr_t)c->rt >> 8);
        uint32_t r[14] = {cb,
                          (TRIANGLE_RT_W / 8) - 1,
                          (TRIANGLE_RT_PX / 64) - 1,
                          0,
                          TRI_CB_INFO,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0};
        pm4_set_context_regs(b, CTX_CB_COLOR0_BASE, r, 14);
        pm4_emit(b, 0xC0001000u);
        pm4_emit(b, (uint32_t)TRIANGLE_RT_W | ((uint32_t)TRIANGLE_RT_H << 16));
    }
    pm4_set_uconfig_reg(b, UCFG_NUM_INSTANCES, 1);
    (void)c;
}
static void tri_vs(struct PM4Builder* b, void* code, uint32_t rsrc1, uint32_t user_sgprs) {
    uint64_t a = (uint64_t)(uintptr_t)code;
    uint32_t r[4] = {(uint32_t)(a >> 8), (uint32_t)(a >> 40), rsrc1, user_sgprs << 1};
    pm4_set_sh_regs(b, SH_VS_PGM_LO, r, 4);
}
static void tri_ps(struct PM4Builder* b, struct TriangleContext* c, const uint32_t* tab) {
    uint64_t a = (uint64_t)(uintptr_t)c->ps_cov, t = (uint64_t)(uintptr_t)tab;
    uint32_t r[4] = {(uint32_t)(a >> 8), (uint32_t)(a >> 40), TRI_PS_COV_RSRC1, 2u << 1};
    pm4_set_sh_regs(b, SH_PS_PGM_LO, r, 4);
    uint32_t ud[2] = {(uint32_t)t, (uint32_t)(t >> 32)};
    pm4_set_sh_regs(b, SH_PS_USER_DATA_0, ud, 2);
}
static void tri_ptr_ud(struct PM4Builder* b, uint32_t reg, const void* p) {
    uint64_t a = (uint64_t)(uintptr_t)p;
    uint32_t ud[2] = {(uint32_t)a, (uint32_t)(a >> 32)};
    pm4_set_sh_regs(b, reg, ud, 2);
}
static void tri_scissor(struct PM4Builder* b, uint32_t reg, int l, int t, int r, int bt, int dis) {
    uint32_t v[2] = {((uint32_t)l & 0x7FFFu) | (((uint32_t)t & 0x7FFFu) << 16) |
                         ((uint32_t)(dis != 0) << 31),
                     ((uint32_t)r & 0x7FFFu) | (((uint32_t)bt & 0x7FFFu) << 16)};
    pm4_set_context_regs(b, reg, v, 2);
}
/* PS table: map V#, map pitch, value, colour. */
static void tri_cov_table(uint32_t* t, uint32_t* map, uint32_t pitch, uint32_t px, uint32_t value,
                          float r, float g, float bl, float a) {
    tri_vsharp(t, (uint64_t)(uintptr_t)map, 0, px * 4, 0, 4, 4);
    t[4] = pitch;
    t[5] = value;
    float col[4] = {r, g, bl, a};
    my_memcpy(t + 6, col, 16);
}

/* ==== F: vertex fetch alignment =================================================================
 */
static const struct {
    uint8_t dfmt, ncomp, csize;
    const char* name;
} k_tri_fmt[] = {
    {1, 1, 1, "8"},         {2, 1, 2, "16"},
    {3, 2, 1, "8_8"},       {4, 1, 4, "32"},
    {5, 2, 2, "16_16"},     {10, 4, 1, "8_8_8_8"},
    {11, 2, 4, "32_32"},    {12, 4, 2, "16_16_16_16"},
    {13, 3, 4, "32_32_32"}, {14, 4, 4, "32_32_32_32"},
};
#define TRI_NFMT ((int)(sizeof(k_tri_fmt) / sizeof(k_tri_fmt[0])))
static const uint8_t k_tri_strides[3] = {20, 22, 21};

struct TriFetchCase {
    uint64_t base;
    const uint8_t* mem; /* the bytes at offset 0 of the data */
    uint32_t off, stride, nvert, dst, nfmt, dfmt, ncomp, csize;
};
static uint32_t tri_read(const uint8_t* mem, uint32_t a, uint32_t size) {
    uint32_t v = 0;
    for (uint32_t i = 0; i < size; i++)
        v |= (uint32_t)mem[a + i] << (8 * i);
    return v;
}
/* Past-format component c of a vertex's results vtx (doc at the top). */
static char tri_classify_past(const struct TriFetchCase* f, uint32_t c, const uint32_t* vtx) {
    uint32_t sel = (f->dst >> (3 * c)) & 7u;
    uint32_t r = (sel - 4) % f->ncomp;
    if (((f->dst >> (3 * r)) & 7u) == 4 + r && vtx[c] == vtx[r])
        return 'r';
    if (vtx[c] == 0)
        return 'z';
    return (vtx[c] == 1 || vtx[c] == 0x3F800000u) ? 'o' : 'X';
}
/* One letter per component (doc at the top). */
static char tri_classify(const struct TriFetchCase* f, uint32_t k, uint32_t c,
                         const uint32_t* vtx) {
    uint32_t v = vtx[c];
    if (v == TRIANGLE_UNWRITTEN)
        return 'u';
    uint32_t sel = (f->dst >> (3 * c)) & 7u;
    if (sel == 0 || sel == 1) {
        uint32_t one = f->nfmt == 7 ? 0x3F800000u : 1u;
        return v == (sel ? one : 0u) ? 'c' : 'X';
    }
    if (sel < 4)
        return 'X';
    uint32_t comp = sel - 4;
    if (comp >= f->ncomp)
        return tri_classify_past(f, c, vtx);
    uint32_t a = f->off + k * f->stride;
    uint32_t elem = f->ncomp * f->csize;
    uint32_t align = elem < 4 ? elem : 4;
    uint32_t m = tri_read(f->mem, (a & ~(align - 1)) + comp * f->csize, f->csize);
    uint32_t e = tri_read(f->mem, a + comp * f->csize, f->csize);
    if (v == m)
        return 'A';
    return v == e ? 'E' : 'X';
}
static void tri_fetch_build(struct PM4Builder* b, struct TriangleContext* c,
                            const struct TriFetchCase* f, uint32_t* tab, uint32_t* out) {
    tri_vsharp(tab, f->base + f->off, f->stride, f->nvert, f->dst, f->nfmt, f->dfmt);
    tri_vsharp(tab + 4, (uint64_t)(uintptr_t)out, 0, 512, 0, 4, 4);
    tri_vs(b, c->vs_fetch, TRI_VS_FETCH_RSRC1, 4);
    tri_ptr_ud(b, SH_VS_USER_DATA_0, c->fetch);
    tri_ptr_ud(b, SH_VS_USER_DATA_0 + 2, tab);
    pm4_draw_index_auto(b, f->nvert);
}
/* Returns 0 / -1 timeout / -2 not submitted. */
static int tri_fetch_group(struct TriangleContext* c, int g) {
    struct TriFetchCase f[12];
    int n = 0;
    if (g < TRI_NFMT) {
        for (int s = 0; s < 3; s++)
            for (uint32_t off = 0; off < 4; off++, n++) {
                f[n].base = (uint64_t)(uintptr_t)c->data;
                f[n].mem = c->data;
                f[n].off = off;
                f[n].stride = k_tri_strides[s];
                f[n].nvert = 4;
                f[n].dst = TRI_DST_XYZW;
                f[n].nfmt = 4;
                f[n].dfmt = k_tri_fmt[g].dfmt;
                f[n].ncomp = k_tri_fmt[g].ncomp;
                f[n].csize = k_tri_fmt[g].csize;
            }
    } else {
        /* the app's V#s */
        f[0] = (struct TriFetchCase){
            (uint64_t)(uintptr_t)c->rpdata, c->rpdata, 1, 20, 5, TRI_DST_XY01, 7, 11, 2, 4};
        f[1] = (struct TriFetchCase){
            (uint64_t)(uintptr_t)c->rpdata, c->rpdata, 8, 20, 5, TRI_DST_XYZ0, 7, 13, 3, 4};
        n = 2;
    }
    for (int i = 0; i < n * 128; i++)
        c->out[i] = TRIANGLE_UNWRITTEN;
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    {
        uint64_t a = (uint64_t)(uintptr_t)c->ps_cov;
        uint32_t r[4] = {(uint32_t)(a >> 8), (uint32_t)(a >> 40), TRI_PS_COV_RSRC1, 2u << 1};
        pm4_set_sh_regs(&b, SH_PS_PGM_LO, r, 4);
        tri_cov_table(c->tab + 0x3F00, c->scratch_map, TRIANGLE_RT_W, TRIANGLE_RT_PX, 0, 0, 0, 0,
                      0);
        tri_ptr_ud(&b, SH_PS_USER_DATA_0, c->tab + 0x3F00);
    }
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, 0);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 1); /* point list */
    for (int i = 0; i < n; i++)
        tri_fetch_build(&b, c, &f[i], c->tab + i * 64, c->out + i * 128);
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    for (int i = 0; i < n; i++) {
        const struct TriFetchCase* p = &f[i];
        const uint32_t* o = c->out + i * 128;
        int ok[2] = {1, 1};
        tri_s(g < TRI_NFMT ? "F_" : "F_RP ");
        tri_s(g < TRI_NFMT ? k_tri_fmt[g].name
                           : (i ? "colour 32_32_32 FLOAT" : "position 32_32 FLOAT"));
        tri_s(" base+");
        tri_u(p->off);
        tri_s(" stride ");
        tri_u(p->stride);
        tri_s(" align ");
        tri_u(p->ncomp * p->csize < 4 ? p->ncomp * p->csize : 4);
        tri_s("\n");
        for (int path = 0; path < 2; path++) {
            tri_s(path ? "  direct " : "  fetch  ");
            for (uint32_t k = 0; k < p->nvert; k++) {
                char t[5];
                for (uint32_t cc = 0; cc < 4; cc++) {
                    t[cc] = tri_classify(p, k, cc, o + k * 8 + path * 4);
                    if (t[cc] != 'A' && t[cc] != 'c' && t[cc] != 'r')
                        ok[path] = 0;
                }
                t[4] = 0;
                tri_s(t);
                tri_s(" ");
            }
            tri_s(" raw");
            for (uint32_t k = 0; k < p->nvert; k++)
                for (uint32_t cc = 0; cc < 4; cc++) {
                    tri_s(" ");
                    tri_x(o[k * 8 + path * 4 + cc], 8);
                }
            tri_s("\n");
        }
        int same = 1;
        for (uint32_t k = 0; k < p->nvert; k++)
            for (uint32_t cc = 0; cc < 4; cc++)
                same &= o[k * 8 + cc] == o[k * 8 + 4 + cc];
        tri_s("  summary fetch ");
        tri_s(ok[0] ? "MODEL" : "DIFF");
        tri_s(" direct ");
        tri_s(ok[1] ? "MODEL" : "DIFF");
        tri_s(same ? " fetch==direct" : " fetch!=direct");
        tri_s("\n");
    }
    tri_s("\n");
    return 0;
}

/* ==== MC: components past the format, per number format =======================================
 */
static const struct {
    uint8_t dfmt, ncomp, nfmt;
    const char* name;
} k_tri_mc[] = {
    {1, 1, 0, "8"},         {1, 1, 1, "8"},         {1, 1, 4, "8"},         {1, 1, 5, "8"},
    {2, 1, 0, "16"},        {2, 1, 1, "16"},        {2, 1, 4, "16"},        {2, 1, 5, "16"},
    {2, 1, 7, "16"},        {3, 2, 0, "8_8"},       {3, 2, 1, "8_8"},       {3, 2, 4, "8_8"},
    {3, 2, 5, "8_8"},       {4, 1, 4, "32"},        {4, 1, 5, "32"},        {4, 1, 7, "32"},
    {5, 2, 0, "16_16"},     {5, 2, 1, "16_16"},     {5, 2, 4, "16_16"},     {5, 2, 5, "16_16"},
    {5, 2, 7, "16_16"},     {11, 2, 4, "32_32"},    {11, 2, 5, "32_32"},    {11, 2, 7, "32_32"},
    {13, 3, 4, "32_32_32"}, {13, 3, 5, "32_32_32"}, {13, 3, 7, "32_32_32"}, {6, 3, 7, "10_11_11"},
    {7, 3, 7, "11_11_10"},
};
#define TRI_NMC ((int)(sizeof(k_tri_mc) / sizeof(k_tri_mc[0])))
static const char* const k_tri_nfmt_name[8] = {"UNORM", "SNORM", "USCALED",  "SSCALED",
                                               "UINT",  "SINT",  "SNORM_NZ", "FLOAT"};
static int tri_mc_step(struct TriangleContext* c) {
    struct TriFetchCase f[TRI_NMC];
    for (int i = 0; i < TRI_NMC; i++)
        f[i] = (struct TriFetchCase){(uint64_t)(uintptr_t)c->data,
                                     c->data,
                                     0,
                                     20,
                                     4,
                                     TRI_DST_XYZW,
                                     k_tri_mc[i].nfmt,
                                     k_tri_mc[i].dfmt,
                                     k_tri_mc[i].ncomp,
                                     0};
    for (int i = 0; i < TRI_NMC * 128; i++)
        c->out[i] = TRIANGLE_UNWRITTEN;
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    {
        uint64_t a = (uint64_t)(uintptr_t)c->ps_cov;
        uint32_t r[4] = {(uint32_t)(a >> 8), (uint32_t)(a >> 40), TRI_PS_COV_RSRC1, 2u << 1};
        pm4_set_sh_regs(&b, SH_PS_PGM_LO, r, 4);
        tri_cov_table(c->tab + 0x3F00, c->scratch_map, TRIANGLE_RT_W, TRIANGLE_RT_PX, 0, 0, 0, 0,
                      0);
        tri_ptr_ud(&b, SH_PS_USER_DATA_0, c->tab + 0x3F00);
    }
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, 0);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 1); /* point list */
    for (int i = 0; i < TRI_NMC; i++)
        tri_fetch_build(&b, c, &f[i], c->tab + i * 64, c->out + i * 128);
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    tri_s("### MC: components past the format, per number format (base 0, stride 20, dst X Y Z W)"
          "\n\n");
    for (int i = 0; i < TRI_NMC; i++) {
        const struct TriFetchCase* p = &f[i];
        const uint32_t* o = c->out + i * 128;
        tri_s("MC_");
        tri_s(k_tri_mc[i].name);
        tri_s(" ");
        tri_s(k_tri_nfmt_name[p->nfmt & 7]);
        tri_s("\n");
        char sum[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
        for (int path = 0; path < 2; path++) {
            tri_s(path ? "  direct " : "  fetch  ");
            for (uint32_t k = 0; k < p->nvert; k++) {
                char t[5];
                const uint32_t* v = o + k * 8 + path * 4;
                for (uint32_t cc = 0; cc < 4; cc++) {
                    t[cc] = v[cc] == TRIANGLE_UNWRITTEN ? 'u'
                            : cc < p->ncomp             ? 'v'
                                                        : tri_classify_past(p, cc, v);
                    if (k == 0 || cc < p->ncomp)
                        continue;
                    char* q = &sum[path][cc - p->ncomp];
                    *q = *q == 0 ? t[cc] : *q == t[cc] ? *q : '?';
                }
                t[4] = 0;
                tri_s(t);
                tri_s(" ");
            }
            tri_s(" raw");
            for (uint32_t k = 0; k < p->nvert; k++)
                for (uint32_t cc = 0; cc < 4; cc++) {
                    tri_s(" ");
                    tri_x(o[k * 8 + path * 4 + cc], 8);
                }
            tri_s("\n");
        }
        int same = 1;
        for (uint32_t k = 0; k < p->nvert; k++)
            for (uint32_t cc = 0; cc < 4; cc++)
                same &= o[k * 8 + cc] == o[k * 8 + 4 + cc];
        tri_s("  summary past-format components (vertices 1..3)");
        for (int path = 0; path < 2; path++) {
            int model = 1;
            for (uint32_t cc = p->ncomp; cc < 4; cc++)
                model &= sum[path][cc - p->ncomp] == 'r';
            tri_s(path ? " direct " : " fetch ");
            tri_s(sum[path]);
            tri_s(model ? " MODEL" : " DIFF");
        }
        tri_s(same ? " fetch==direct" : " fetch!=direct");
        tri_s("\n");
    }
    tri_s("\n");
    return 0;
}

/* ==== RAW: raw buffer loads with a V# base 0..3 bytes past a dword ==============================
 */
/* The byte address a value of size bytes came from (data byte a = a), or -1. */
static int tri_decode(uint32_t v, uint32_t size) {
    uint32_t a = v & 0xFFu;
    for (uint32_t i = 1; i < size; i++)
        if (((v >> (8 * i)) & 0xFFu) != ((a + i) & 0xFFu))
            return -1;
    if (size < 4 && (v >> (8 * size)) != 0)
        return -1;
    return (int)a;
}
static int tri_raw_step(struct TriangleContext* c) {
    uint32_t* out2 = c->out + 1024;
    for (int i = 0; i < 4 * 128; i++)
        c->out[i] = TRIANGLE_UNWRITTEN;
    for (int i = 0; i < 4 * 64; i++)
        out2[i] = TRIANGLE_UNWRITTEN;
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    {
        uint64_t a = (uint64_t)(uintptr_t)c->ps_cov;
        uint32_t r[4] = {(uint32_t)(a >> 8), (uint32_t)(a >> 40), TRI_PS_COV_RSRC1, 2u << 1};
        pm4_set_sh_regs(&b, SH_PS_PGM_LO, r, 4);
        tri_cov_table(c->tab + 0x3F00, c->scratch_map, TRIANGLE_RT_W, TRIANGLE_RT_PX, 0, 0, 0, 0,
                      0);
        tri_ptr_ud(&b, SH_PS_USER_DATA_0, c->tab + 0x3F00);
    }
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, 0);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 1); /* point list */
    for (uint32_t off = 0; off < 4; off++) {
        uint64_t base = (uint64_t)(uintptr_t)c->data + off;
        uint32_t* t = c->tab + off * 64;
        tri_vsharp(t, base, 0, 256, 0, 4, 4);
        tri_vsharp(t + 4, (uint64_t)(uintptr_t)(c->out + off * 128), 0, 512, 0, 4, 4);
        tri_vs(&b, c->vs_raw, TRI_VS_RAW_RSRC1, 2);
        tri_ptr_ud(&b, SH_VS_USER_DATA_0, t);
        pm4_draw_index_auto(&b, 4);
        uint32_t* t2 = c->tab + 0x400 + off * 64;
        tri_vsharp(t2, base, 0, 256, 0, 4, 4);
        tri_vsharp(t2 + 4, (uint64_t)(uintptr_t)(out2 + off * 64), 0, 256, 0, 4, 4);
        tri_vsharp(t2 + 8, base, 5, 32, 0, 4, 4);
        tri_vs(&b, c->vs_raw2, TRI_VS_RAW2_RSRC1, 2);
        tri_ptr_ud(&b, SH_VS_USER_DATA_0, t2);
        pm4_draw_index_auto(&b, 4);
    }
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    /* rule: 0 not judged, 1 exact, 2 (base + offset) & ~1, 3 (base + offset) & ~3,
       4 (base & ~3) + (offset & ~3); offset: 5 * vertex (vector loads) + add */
    static const struct {
        const char* name;
        uint8_t second, dw, size, scalar, add, rule;
    } k_loads[] = {
        {"dword", 0, 0, 4, 0, 0, 4},
        {"ushort", 0, 1, 2, 0, 0, 2},
        {"ubyte", 0, 2, 1, 0, 0, 1},
        {"dwordx2.0", 0, 4, 4, 0, 0, 3},
        {"dwordx2.1", 0, 5, 4, 0, 4, 3},
        {"s_buffer_load_dword offset 1 (dwords)", 0, 3, 4, 1, 4, 4},
        {"s_buffer_load_dword sgpr offset 6", 0, 6, 4, 1, 6, 4},
        {"dword offset:1", 1, 0, 4, 0, 1, 0},
        {"dword soffset 3", 1, 1, 4, 0, 3, 0},
        {"dword idxen stride 5", 1, 2, 4, 0, 0, 0},
        {"ushort offset:1", 1, 3, 2, 0, 1, 0},
        {"dwordx4.0", 1, 4, 4, 0, 0, 0},
        {"dwordx4.1", 1, 5, 4, 0, 4, 0},
        {"dwordx4.2", 1, 6, 4, 0, 8, 0},
        {"dwordx4.3", 1, 7, 4, 0, 12, 0},
        {"dwordx3.0", 1, 8, 4, 0, 0, 0},
        {"dwordx3.1", 1, 9, 4, 0, 4, 0},
        {"dwordx3.2", 1, 10, 4, 0, 8, 0},
    };
    tri_s("### RAW: raw loads with a V# base 0..3 bytes past a dword (offset 5 * vertex)\n\n");
    for (uint32_t off = 0; off < 4; off++) {
        tri_s("RAW base+");
        tri_u(off);
        tri_s("\n");
        int ok = 1;
        for (unsigned l = 0; l < sizeof(k_loads) / sizeof(k_loads[0]); l++) {
            const uint32_t* o = k_loads[l].second ? out2 + off * 64 : c->out + off * 128;
            const uint32_t stride = k_loads[l].second ? 16 : 8;
            tri_s("  ");
            tri_s(k_loads[l].name);
            tri_s(": exact");
            for (uint32_t k = 0; k < 4; k++) {
                tri_s(" ");
                tri_u(off + (k_loads[l].scalar ? 0 : 5 * k) + k_loads[l].add);
            }
            tri_s("  read");
            for (uint32_t k = 0; k < 4; k++) {
                uint32_t v = o[k * stride + k_loads[l].dw];
                int a = tri_decode(v, k_loads[l].size);
                tri_s(" ");
                if (a < 0)
                    tri_x(v, 8);
                else
                    tri_u((unsigned)a);
                const uint32_t offset = (k_loads[l].scalar ? 0 : 5 * k) + k_loads[l].add;
                uint32_t m = 0;
                switch (k_loads[l].rule) {
                case 1:
                    m = off + offset;
                    break;
                case 2:
                    m = (off + offset) & ~1u;
                    break;
                case 3:
                    m = ((off + offset - k_loads[l].add) & ~3u) + k_loads[l].add;
                    break;
                case 4:
                    m = (off & ~3u) + (offset & ~3u);
                    break;
                }
                if (k_loads[l].rule != 0 && a != (int)m)
                    ok = 0;
            }
            tri_s(k_loads[l].rule ? "  (judged)\n" : "\n");
        }
        tri_s("  summary judged loads ");
        tri_s(ok ? "MODEL" : "DIFF");
        tri_s("\n");
    }
    tri_s("\n");
    return 0;
}

/* ==== S: scissors and window offset =============================================================
 */
struct TriScissorCase {
    char id[16];
    int16_t ox, oy;
    uint8_t which; /* 1 window, 2 generic, 4 viewport restrictive; 8: the app's scaled state */
    uint8_t dis;   /* WINDOW_OFFSET_DISABLE: 1 window, 2 generic, 4 viewport */
    uint8_t vtx, hwso;
};
#define TRI_NS 43
static struct TriScissorCase g_tri_sc[TRI_NS];
static void tri_scissor_cases(void) {
    int n = 0;
    static const char wn[3] = {'W', 'G', 'V'};
    for (int w = 0; w < 3; w++)
        for (int d = 0; d < 2; d++)
            for (int o = 0; o < 2; o++)
                for (int v = 0; v < 2; v++, n++) {
                    struct TriScissorCase* s = &g_tri_sc[n];
                    my_memset(s, 0, sizeof(*s));
                    s->id[0] = 'S';
                    s->id[1] = '_';
                    s->id[2] = wn[w];
                    s->id[3] = '_';
                    s->id[4] = d ? 'd' : 'o';
                    s->id[5] = o ? 'n' : 'p';
                    s->id[6] = v ? 'v' : '-';
                    s->ox = o ? -16 : 16;
                    s->oy = o ? -8 : 8;
                    s->which = (uint8_t)(1u << w);
                    s->dis = (uint8_t)((d ? (1u << w) : 0u) | (7u & ~(1u << w)));
                    s->vtx = (uint8_t)v;
                }
    for (int v = 0; v < 2; v++)
        for (int bits = 0; bits < 8; bits++, n++) {
            struct TriScissorCase* s = &g_tri_sc[n];
            my_memset(s, 0, sizeof(*s));
            s->id[0] = 'S';
            s->id[1] = '_';
            s->id[2] = 'A';
            s->id[3] = '_';
            s->id[4] = (char)('0' + (bits & 1));
            s->id[5] = (char)('0' + ((bits >> 1) & 1));
            s->id[6] = (char)('0' + ((bits >> 2) & 1));
            s->id[7] = v ? 'v' : '-';
            s->ox = 16;
            s->oy = 8;
            s->which = 7;
            s->dis = (uint8_t)bits;
            s->vtx = (uint8_t)v;
        }
    static const char* rp[3] = {"S_RP", "S_RP_nohw", "S_A_000_hw"};
    for (int k = 0; k < 3; k++, n++) {
        struct TriScissorCase* s = &g_tri_sc[n];
        my_memset(s, 0, sizeof(*s));
        for (int i = 0; rp[k][i]; i++)
            s->id[i] = rp[k][i];
        if (k < 2) {
            s->ox = 16;
            s->oy = 0;
            s->which = 8;
            s->dis = 1 | 4; /* window and viewport not offset, generic offset */
        } else {
            s->ox = 16;
            s->oy = 8;
            s->which = 7;
        }
        s->hwso = k != 1;
    }
}
static const int k_tri_win[4] = {8, 4, 200, 100}, k_tri_gen[4] = {24, 12, 240, 120},
                 k_tri_vp[4] = {4, 20, 230, 110};
static void tri_rects(const struct TriScissorCase* s, int win[4], int gen[4], int vp[4],
                      int* vp_en) {
    static const int open[4] = {0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN};
    if (s->which == 8) {
        static const int w8[4] = {0, 0, 240, 128}, g8[4] = {0, 16, 256, 128},
                         v8[4] = {0, 0, 256, 112};
        for (int i = 0; i < 4; i++)
            win[i] = w8[i], gen[i] = g8[i], vp[i] = v8[i];
        *vp_en = 1;
        return;
    }
    for (int i = 0; i < 4; i++) {
        win[i] = (s->which & 1) ? k_tri_win[i] : open[i];
        gen[i] = (s->which & 2) ? k_tri_gen[i] : open[i];
        vp[i] = (s->which & 4) ? k_tri_vp[i] : open[i];
    }
    *vp_en = (s->which & 4) != 0;
}
static void tri_scissor_model(const struct TriScissorCase* s, int m[4]) {
    int win[4], gen[4], vp[4], vp_en;
    tri_rects(s, win, gen, vp, &vp_en);
    int r[4] = {0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H};
    const int* rs[3] = {win, gen, vp};
    for (int k = 0; k < 3; k++) {
        if (k == 2 && !vp_en)
            continue;
        int dx = (s->dis >> k) & 1 ? 0 : s->ox, dy = (s->dis >> k) & 1 ? 0 : s->oy;
        int q[4] = {rs[k][0] + dx, rs[k][1] + dy, rs[k][2] + dx, rs[k][3] + dy};
        for (int i = 0; i < 2; i++)
            r[i] = r[i] > q[i] ? r[i] : q[i];
        for (int i = 2; i < 4; i++)
            r[i] = r[i] < q[i] ? r[i] : q[i];
    }
    if (s->vtx) { /* the viewport's pixels move */
        int q[4] = {s->ox, s->oy, TRIANGLE_RT_W + s->ox, TRIANGLE_RT_H + s->oy};
        for (int i = 0; i < 2; i++)
            r[i] = r[i] > q[i] ? r[i] : q[i];
        for (int i = 2; i < 4; i++)
            r[i] = r[i] < q[i] ? r[i] : q[i];
    }
    for (int i = 0; i < 4; i++)
        m[i] = r[i] < 0 ? 0 : r[i];
}
/* Bounding box and count of the pixels equal to v. */
static uint32_t tri_bbox(const uint32_t* px, uint32_t v, int r[4]) {
    uint32_t n = 0;
    r[0] = TRIANGLE_RT_W;
    r[1] = TRIANGLE_RT_H;
    r[2] = r[3] = 0;
    for (int y = 0; y < TRIANGLE_RT_H; y++)
        for (int x = 0; x < TRIANGLE_RT_W; x++)
            if (px[y * TRIANGLE_RT_W + x] == v) {
                n++;
                if (x < r[0])
                    r[0] = x;
                if (y < r[1])
                    r[1] = y;
                if (x + 1 > r[2])
                    r[2] = x + 1;
                if (y + 1 > r[3])
                    r[3] = y + 1;
            }
    return n;
}
static int tri_scissor_case(struct TriangleContext* c, int k) {
    const struct TriScissorCase* s = &g_tri_sc[k];
    int win[4], gen[4], vp[4], vp_en;
    tri_rects(s, win, gen, vp, &vp_en);
    my_memset(c->map, 0, TRIANGLE_RT_PX * 4);
    uint32_t* tclr = c->tab + 0x3E00;
    uint32_t* ttst = c->tab + 0x3D00;
    uint32_t value = 0x100u + (uint32_t)k;
    tri_cov_table(tclr, c->scratch_map, TRIANGLE_RT_W, TRIANGLE_RT_PX, 0, 0, 0, 0, 0);
    tri_cov_table(ttst, c->map, TRIANGLE_RT_W, TRIANGLE_RT_PX, value, 1, 1, 1, 1);
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    tri_vs(&b, c->vs_full, TRI_VS_FULL_RSRC1, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 4);
    /* clear draw: no offset, open scissors */
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, 0);
    pm4_set_context_reg(&b, 0x08D, 0); /* PA_SU_HARDWARE_SCREEN_OFFSET */
    {
        const uint32_t gb[4] = {0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u};
        pm4_set_context_regs(&b, 0x2FA, gb, 4);
    }
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_VIEWPORT_SCISSOR0, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_MODE_CONTROL, 0);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, 0);
    tri_ps(&b, c, tclr);
    pm4_draw_index_auto(&b, 3);
    /* the case */
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET,
                        ((uint32_t)(uint16_t)s->oy << 16) | (uint32_t)(uint16_t)s->ox);
    if (s->hwso) {
        pm4_set_context_reg(&b, 0x08D, (32u << 16) | 60u);
        /* PA_CL_GB_VERT_CLIP_ADJ 60, VERT_DISC 1, HORZ_CLIP 32, HORZ_DISC 1 (the app's) */
        const uint32_t gb[4] = {0x42700000u, 0x3F800000u, 0x42000000u, 0x3F800000u};
        pm4_set_context_regs(&b, 0x2FA, gb, 4);
    }
    tri_scissor(&b, CTX_WINDOW_SCISSOR, win[0], win[1], win[2], win[3], s->dis & 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, gen[0], gen[1], gen[2], gen[3], s->dis & 2);
    tri_scissor(&b, CTX_VIEWPORT_SCISSOR0, vp[0], vp[1], vp[2], vp[3], s->dis & 4);
    pm4_set_context_reg(&b, CTX_MODE_CONTROL, vp_en ? 2u : 0u);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, s->vtx ? (1u << 16) : 0u);
    tri_ps(&b, c, ttst);
    pm4_draw_index_auto(&b, 3);
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    int m[4], rt[4], mp[4];
    tri_scissor_model(s, m);
    uint32_t nrt = tri_bbox(c->rt, 0xFFFFFFFFu, rt);
    uint32_t nmp = tri_bbox(c->map, value, mp);
    uint32_t nm = (m[0] < m[2] && m[1] < m[3]) ? (uint32_t)((m[2] - m[0]) * (m[3] - m[1])) : 0;
    int rt_ok = nrt == nm &&
                (nm == 0 || (rt[0] == m[0] && rt[1] == m[1] && rt[2] == m[2] && rt[3] == m[3]));
    int mp_ok = nmp == nm &&
                (nm == 0 || (mp[0] == m[0] && mp[1] == m[1] && mp[2] == m[2] && mp[3] == m[3]));
    tri_s(s->id);
    tri_s(": offset ");
    tri_i(s->ox);
    tri_s(",");
    tri_i(s->oy);
    tri_s(" disable w/g/v ");
    tri_u(s->dis & 1);
    tri_u((s->dis >> 1) & 1);
    tri_u((s->dis >> 2) & 1);
    tri_s(" vport_scissor ");
    tri_u((unsigned)vp_en);
    tri_s(" vtx_offset ");
    tri_u(s->vtx);
    tri_s(" hw_screen_offset ");
    tri_u(s->hwso);
    tri_s("\n  window ");
    tri_rect(win);
    tri_s(" generic ");
    tri_rect(gen);
    tri_s(" viewport ");
    tri_rect(vp);
    tri_s("\n  model ");
    tri_rect(m);
    tri_s(" (");
    tri_u(nm);
    tri_s(" px)  target ");
    if (nrt)
        tri_rect(rt);
    else
        tri_s("none");
    tri_s(" (");
    tri_u(nrt);
    tri_s(" px)  map ");
    if (nmp)
        tri_rect(mp);
    else
        tri_s("none");
    tri_s(" (");
    tri_u(nmp);
    tri_s(" px)\n  summary target ");
    tri_s(rt_ok ? "MODEL" : "DIFF");
    tri_s(" map ");
    tri_s(mp_ok ? "MODEL" : "DIFF");
    tri_s("\n\n");
    return 0;
}

/* ==== GB: guard band and window offset ==========================================================
 */
#define TRI_NG 12
static const struct {
    float gbx, gby;
    int16_t ox, oy;
} k_tri_gb[TRI_NG] = {
    {1.0f, 1.0f, 0, 0},  {1.0f, 1.0f, 16, 8},  {1.0f, 1.0f, -16, -8},  {1.0f, 1.0f, 40, -20},
    {2.0f, 2.0f, 0, 0},  {2.0f, 2.0f, 16, 8},  {2.0f, 2.0f, -16, -8},  {2.0f, 2.0f, 40, -20},
    {1.5f, 1.25f, 0, 0}, {1.5f, 1.25f, 16, 8}, {1.5f, 1.25f, -16, -8}, {1.5f, 1.25f, 40, -20},
};
/* Viewport of the GB cases: x 128 +- 64, y 64 -+ 32 (y flipped). The triangle of tri_vs_full is
   x >= -1, y >= -1, x + y <= 2 in normalized coordinates. order 0: clipped to the guard band, then
   offset; order 1: offset, then clipped. */
static int tri_gb_model(int k, int px, int py, int order) {
    const float x = (float)px + 0.5f - (float)k_tri_gb[k].ox * (order == 0);
    const float y = (float)py + 0.5f - (float)k_tri_gb[k].oy * (order == 0);
    const float nx = (x - 128.0f) / 64.0f, ny = (64.0f - y) / 32.0f;
    const float cx = ((float)px + 0.5f - (float)k_tri_gb[k].ox - 128.0f) / 64.0f;
    const float cy = (64.0f - ((float)py + 0.5f - (float)k_tri_gb[k].oy)) / 32.0f;
    if (order == 0)
        return nx >= -1.0f && ny >= -1.0f && nx + ny <= 2.0f && nx <= k_tri_gb[k].gbx &&
               nx >= -k_tri_gb[k].gbx && ny <= k_tri_gb[k].gby && ny >= -k_tri_gb[k].gby;
    const float vx = ((float)px + 0.5f - 128.0f) / 64.0f, vy = (64.0f - ((float)py + 0.5f)) / 32.0f;
    return cx >= -1.0f && cy >= -1.0f && cx + cy <= 2.0f && vx <= k_tri_gb[k].gbx &&
           vx >= -k_tri_gb[k].gbx && vy <= k_tri_gb[k].gby && vy >= -k_tri_gb[k].gby;
}
static int tri_gb_case(struct TriangleContext* c, int k) {
    my_memset(c->map, 0, TRIANGLE_RT_PX * 4);
    uint32_t* ttst = c->tab + 0x3D00;
    const uint32_t value = 0x200u + (uint32_t)k;
    tri_cov_table(ttst, c->map, TRIANGLE_RT_W, TRIANGLE_RT_PX, value, 1, 1, 1, 1);
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    pm4_emit(&b, pm4_type3(PM4_SET_CONTEXT_REG, 7));
    pm4_emit(&b, CTX_VIEWPORT0);
    pm4_emit_f(&b, 64.0f);
    pm4_emit_f(&b, 128.0f);
    pm4_emit_f(&b, -32.0f);
    pm4_emit_f(&b, 64.0f);
    pm4_emit_f(&b, 1.0f);
    pm4_emit_f(&b, 0.0f);
    {
        union {
            float f;
            uint32_t u;
        } vc = {k_tri_gb[k].gby}, hc = {k_tri_gb[k].gbx};
        /* PA_CL_GB_VERT_CLIP_ADJ, VERT_DISC_ADJ, HORZ_CLIP_ADJ, HORZ_DISC_ADJ */
        const uint32_t gb[4] = {vc.u, vc.u, hc.u, hc.u};
        pm4_set_context_regs(&b, 0x2FA, gb, 4);
    }
    pm4_set_context_reg(&b, 0x08D, 0); /* PA_SU_HARDWARE_SCREEN_OFFSET */
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET,
                        ((uint32_t)(uint16_t)k_tri_gb[k].oy << 16) |
                            (uint32_t)(uint16_t)k_tri_gb[k].ox);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_VIEWPORT_SCISSOR0, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_MODE_CONTROL, 0);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL,
                        (k_tri_gb[k].ox != 0 || k_tri_gb[k].oy != 0) ? (1u << 16) : 0u);
    tri_vs(&b, c->vs_full, TRI_VS_FULL_RSRC1, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 4);
    tri_ps(&b, c, ttst);
    pm4_draw_index_auto(&b, 3);
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    uint32_t n_map = 0, n_model[2] = {0, 0}, miss[2] = {0, 0};
    for (int y = 0; y < TRIANGLE_RT_H; y++)
        for (int x = 0; x < TRIANGLE_RT_W; x++) {
            const int got = c->map[y * TRIANGLE_RT_W + x] == value;
            n_map += (uint32_t)got;
            for (int o = 0; o < 2; o++) {
                const int want = tri_gb_model(k, x, y, o);
                n_model[o] += (uint32_t)want;
                miss[o] += (uint32_t)(got != want);
            }
        }
    int bb[4];
    tri_bbox(c->map, value, bb);
    tri_s("GB_");
    tri_u((unsigned)k);
    tri_s(": guard band x ");
    tri_u((unsigned)(k_tri_gb[k].gbx * 100.0f));
    tri_s("% y ");
    tri_u((unsigned)(k_tri_gb[k].gby * 100.0f));
    tri_s("% vertex window offset ");
    tri_i(k_tri_gb[k].ox);
    tri_s(",");
    tri_i(k_tri_gb[k].oy);
    tri_s("\n  pixels ");
    tri_u(n_map);
    tri_s(" bbox ");
    tri_rect(bb);
    tri_s("\n  clipped then offset: ");
    tri_u(n_model[0]);
    tri_s(" px, ");
    tri_u(miss[0]);
    tri_s(" differ; offset then clipped: ");
    tri_u(n_model[1]);
    tri_s(" px, ");
    tri_u(miss[1]);
    tri_s(" differ\n  summary ");
    tri_s(miss[0] == 0 ? "MODEL" : miss[1] == 0 ? "OFFSET FIRST" : "DIFF");
    tri_s("\n");
    return 0;
}

/* ==== GX: guard band behaviour ==================================================================
 */
#define TRI_F1 0x3F800000u
#define TRI_F2 0x40000000u
#define TRI_FBIG 0x47C35000u /* 100000.0 */
enum { TRI_GX_FULL, TRI_GX_TRI, TRI_GX_POINT, TRI_GX_VLINE, TRI_GX_HLINE };
struct TriGxCase {
    char id[24];
    uint8_t shape, vp_full;
    uint32_t gb[4]; /* PA_CL_GB_VERT_CLIP_ADJ, VERT_DISC_ADJ, HORZ_CLIP_ADJ, HORZ_DISC_ADJ */
    uint32_t vtx_cntl, hwso, clip_disable;
    int16_t ox;
    uint32_t size; /* point / line width in pixels */
    float v[3][2]; /* window coordinates (shape TRI: 3 vertices, POINT: centre, LINE: 2 ends) */
};
#define TRI_NGX 70
static struct TriGxCase g_tri_gx[TRI_NGX];
static int g_tri_ngx;
static uint32_t tri_fu(float f) {
    union {
        float f;
        uint32_t u;
    } v = {f};
    return v.u;
}
static float tri_uf(uint32_t u) {
    union {
        uint32_t u;
        float f;
    } v = {u};
    return v.f;
}
static struct TriGxCase* tri_gx_add(const char* id, int shape, int vp_full, uint32_t x_clip,
                                    uint32_t x_disc, uint32_t y_clip, uint32_t y_disc) {
    struct TriGxCase* g = &g_tri_gx[g_tri_ngx++];
    my_memset(g, 0, sizeof(*g));
    for (int i = 0; id[i] && i < 23; i++)
        g->id[i] = id[i];
    g->shape = (uint8_t)shape;
    g->vp_full = (uint8_t)vp_full;
    g->gb[0] = y_clip;
    g->gb[1] = y_disc;
    g->gb[2] = x_clip;
    g->gb[3] = x_disc;
    g->vtx_cntl = 0x2Du;
    g->size = 1;
    return g;
}
static void tri_gx_name(char* out, const char* p, int a, int b) {
    int n = 0;
    while (*p)
        out[n++] = *p++;
    char d[12];
    int k = 0;
    unsigned v = (unsigned)a;
    do {
        d[k++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (k)
        out[n++] = d[--k];
    if (b >= 0) {
        out[n++] = '_';
        v = (unsigned)b;
        do {
            d[k++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        while (k)
            out[n++] = d[--k];
    }
    out[n] = 0;
}
static void tri_gx_cases(void) {
    g_tri_ngx = 0;
    /* GL: guard band below 1 (the viewport triangle of tri_vs_full, viewport 64,32-192,96). */
    static const float gl[4][2] = {{0.5f, 0.5f}, {0.75f, 0.5f}, {0.5f, 1.0f}, {1.0f, 0.25f}};
    for (int i = 0; i < 4; i++) {
        char id[24];
        tri_gx_name(id, "GL_", i, -1);
        tri_gx_add(id, TRI_GX_FULL, 0, tri_fu(gl[i][0]), TRI_F1, tri_fu(gl[i][1]), TRI_F1);
    }
    /* GI: guard band values with no valid range: 0, -1, -0, NaN, +inf, -inf, mixed. */
    static const uint32_t gi[8][2] = {
        {0u, 0u},                   {0xBF800000u, 0xBF800000u}, {0x80000000u, 0x80000000u},
        {0x7FC00000u, 0x7FC00000u}, {0x7F800000u, 0x7F800000u}, {0xFF800000u, 0xFF800000u},
        {0u, TRI_F1},               {TRI_F1, 0x7FC00000u}};
    for (int i = 0; i < 8; i++) {
        char id[24];
        tri_gx_name(id, "GI_", i, -1);
        tri_gx_add(id, TRI_GX_FULL, 0, gi[i][0], TRI_F1, gi[i][1], TRI_F1);
    }
    /* GR: a triangle with one vertex far left, the viewport the whole target, QUANT_MODE 5 / 6 / 7
       (16.8 / 14.10 / 12.12 fixed point), guard band 1 (clipped at the target) or 100000. */
    static const int gr[3][4] = {
        {1000, 20000, 40000, 100000}, {1000, 6000, 10000, 40000}, {500, 1500, 3000, 10000}};
    for (int q = 0; q < 3; q++)
        for (int d = 0; d < 4; d++)
            for (int big = 0; big < 2; big++) {
                char id[24];
                tri_gx_name(id, big ? "GR_BIG_Q" : "GR_1_Q", 5 + q, gr[q][d]);
                const uint32_t gbv = big ? TRI_FBIG : TRI_F1;
                struct TriGxCase* g = tri_gx_add(id, TRI_GX_TRI, 1, gbv, gbv, gbv, gbv);
                g->vtx_cntl = (0x2Du & ~0x38u) | ((uint32_t)(5 + q) << 3);
                g->v[0][0] = -(float)gr[q][d];
                g->v[0][1] = 40.37f;
                g->v[1][0] = 250.37f;
                g->v[1][1] = 10.37f;
                g->v[2][0] = 250.37f;
                g->v[2][1] = 120.37f;
            }
    /* GR_H: 12.12, the far vertex right at x 3000, hardware screen offset 0 / 2048 px. */
    for (int h = 0; h < 2; h++) {
        char id[24];
        tri_gx_name(id, "GR_H", h ? 2048 : 0, -1);
        struct TriGxCase* g = tri_gx_add(id, TRI_GX_TRI, 1, TRI_FBIG, TRI_FBIG, TRI_FBIG, TRI_FBIG);
        g->vtx_cntl = (0x2Du & ~0x38u) | (7u << 3);
        g->hwso = h ? (2048u / 16u) : 0u;
        g->v[0][0] = 3000.0f;
        g->v[0][1] = 40.37f;
        g->v[1][0] = 5.37f;
        g->v[1][1] = 10.37f;
        g->v[2][0] = 5.37f;
        g->v[2][1] = 120.37f;
    }
    /* GR_O: 12.12, far vertex at x 2000, vertex window offset 0 / 100. */
    for (int o = 0; o < 2; o++) {
        char id[24];
        tri_gx_name(id, "GR_O", o ? 100 : 0, -1);
        struct TriGxCase* g = tri_gx_add(id, TRI_GX_TRI, 1, TRI_FBIG, TRI_FBIG, TRI_FBIG, TRI_FBIG);
        g->vtx_cntl = (0x2Du & ~0x38u) | (7u << 3);
        g->ox = (int16_t)(o ? 100 : 0);
        g->v[0][0] = 2000.0f;
        g->v[0][1] = 40.37f;
        g->v[1][0] = 5.37f;
        g->v[1][1] = 10.37f;
        g->v[2][0] = 5.37f;
        g->v[2][1] = 120.37f;
    }
    /* GC: PA_CL_CLIP_CNTL.CLIP_DISABLE with guard band 1 / 2 / 0.5. */
    static const uint32_t gc[3] = {TRI_F1, TRI_F2, 0x3F000000u};
    for (int i = 0; i < 3; i++) {
        char id[24];
        tri_gx_name(id, "GC_", i, -1);
        struct TriGxCase* g = tri_gx_add(id, TRI_GX_FULL, 0, gc[i], TRI_F1, gc[i], TRI_F1);
        g->clip_disable = 1;
    }
    /* GD: 16 px points centred 4 / 12 px right of the viewport (x 196 / 204, y 64) and one 4 px
       inside (188), lines 8 px wide: vertical at x 196 (y 40..90) and horizontal across the right
       edge (x 150..230, y 64); clip / discard guard band (1, 1), (1, 2), (2, 2). */
    static const uint32_t gd[3][2] = {{TRI_F1, TRI_F1}, {TRI_F1, TRI_F2}, {TRI_F2, TRI_F2}};
    static const int gdx[2] = {196, 204};
    for (int p = 0; p < 2; p++)
        for (int m = 0; m < 3; m++) {
            char id[24];
            tri_gx_name(id, "GD_P", gdx[p], m);
            struct TriGxCase* g =
                tri_gx_add(id, TRI_GX_POINT, 0, gd[m][0], gd[m][1], gd[m][0], gd[m][1]);
            g->size = 16;
            g->v[0][0] = (float)gdx[p];
            g->v[0][1] = 64.0f;
        }
    {
        struct TriGxCase* g =
            tri_gx_add("GD_P188_0", TRI_GX_POINT, 0, TRI_F1, TRI_F1, TRI_F1, TRI_F1);
        g->size = 16;
        g->v[0][0] = 188.0f;
        g->v[0][1] = 64.0f;
    }
    for (int m = 0; m < 3; m++) {
        char id[24];
        tri_gx_name(id, "GD_V196_", m, -1);
        struct TriGxCase* g =
            tri_gx_add(id, TRI_GX_VLINE, 0, gd[m][0], gd[m][1], gd[m][0], gd[m][1]);
        g->size = 8;
        g->v[0][0] = 196.0f;
        g->v[0][1] = 40.0f;
        g->v[1][0] = 196.0f;
        g->v[1][1] = 90.0f;
    }
    {
        struct TriGxCase* g =
            tri_gx_add("GD_H150_230", TRI_GX_HLINE, 0, TRI_F1, TRI_F1, TRI_F1, TRI_F1);
        g->size = 8;
        g->v[0][0] = 150.0f;
        g->v[0][1] = 64.0f;
        g->v[1][0] = 230.0f;
        g->v[1][1] = 64.0f;
    }
    /* GE: the discard guard band on its own (clip 2 unless named). GE_T*: a triangle right of the
       viewport (x 200..250), discard 1 / 2 / 0.5 / 0 / NaN / +inf; GE_S: a triangle across the
       right edge (x 180..250), discard 1; GE_F*: the viewport triangle, clip 1, discard 0 / NaN;
       GE_V*: an 8 px line at x 196, discard 1 / 0.5; GE_P*: 16 px points: centre 196 clip 0
       discard 2, centre 128 clip 0 discard 1, centre 128 clip 1 discard 0 / NaN, centre 250 clip 1
       discard +inf. */
    static const uint32_t ge_t[6] = {TRI_F1, TRI_F2, 0x3F000000u, 0u, 0x7FC00000u, 0x7F800000u};
    for (int i = 0; i < 6; i++) {
        char id[24];
        tri_gx_name(id, "GE_T", i, -1);
        struct TriGxCase* g = tri_gx_add(id, TRI_GX_TRI, 0, TRI_F2, ge_t[i], TRI_F2, ge_t[i]);
        g->v[0][0] = 200.37f;
        g->v[0][1] = 40.37f;
        g->v[1][0] = 250.37f;
        g->v[1][1] = 40.37f;
        g->v[2][0] = 225.37f;
        g->v[2][1] = 90.37f;
    }
    {
        struct TriGxCase* g = tri_gx_add("GE_S", TRI_GX_TRI, 0, TRI_F2, TRI_F1, TRI_F2, TRI_F1);
        g->v[0][0] = 180.37f;
        g->v[0][1] = 40.37f;
        g->v[1][0] = 250.37f;
        g->v[1][1] = 40.37f;
        g->v[2][0] = 215.37f;
        g->v[2][1] = 90.37f;
    }
    tri_gx_add("GE_F0", TRI_GX_FULL, 0, TRI_F1, 0u, TRI_F1, 0u);
    tri_gx_add("GE_FNAN", TRI_GX_FULL, 0, TRI_F1, 0x7FC00000u, TRI_F1, 0x7FC00000u);
    static const uint32_t ge_v[2] = {TRI_F1, 0x3F000000u};
    for (int i = 0; i < 2; i++) {
        char id[24];
        tri_gx_name(id, "GE_V", i, -1);
        struct TriGxCase* g = tri_gx_add(id, TRI_GX_VLINE, 0, TRI_F2, ge_v[i], TRI_F2, ge_v[i]);
        g->size = 8;
        g->v[0][0] = 196.0f;
        g->v[0][1] = 40.0f;
        g->v[1][0] = 196.0f;
        g->v[1][1] = 90.0f;
    }
    static const struct {
        int x;
        uint32_t clip, disc;
    } ge_p[5] = {{196, 0u, TRI_F2},
                 {128, 0u, TRI_F1},
                 {128, TRI_F1, 0u},
                 {128, TRI_F1, 0x7FC00000u},
                 {250, TRI_F1, 0x7F800000u}};
    for (int i = 0; i < 5; i++) {
        char id[24];
        tri_gx_name(id, "GE_P", i, -1);
        struct TriGxCase* g =
            tri_gx_add(id, TRI_GX_POINT, 0, ge_p[i].clip, ge_p[i].disc, ge_p[i].clip, ge_p[i].disc);
        g->size = 16;
        g->v[0][0] = (float)ge_p[i].x;
        g->v[0][1] = 64.0f;
    }
}

/* Viewport: 0 = 64,32-192,96 (x 128 +- 64, y 64 -+ 32), 1 = the target (x 128 +- 128, y 64 -+ 64). */
static void tri_gx_viewport(const struct TriGxCase* g, float* sx, float* cx, float* sy,
                            float* cy) {
    *sx = g->vp_full ? 128.0f : 64.0f;
    *cx = 128.0f;
    *sy = g->vp_full ? -64.0f : -32.0f;
    *cy = 64.0f;
}
/* The shape's window coordinates (tri_vs_full: NDC (-1,-1), (3,-1), (-1,3)). */
static void tri_gx_vertices(const struct TriGxCase* g, float v[3][2]) {
    float sx, cx, sy, cy;
    tri_gx_viewport(g, &sx, &cx, &sy, &cy);
    if (g->shape == TRI_GX_FULL) {
        static const float n[3][2] = {{-1.0f, -1.0f}, {3.0f, -1.0f}, {-1.0f, 3.0f}};
        for (int i = 0; i < 3; i++) {
            v[i][0] = cx + sx * n[i][0];
            v[i][1] = cy + sy * n[i][1];
        }
    } else {
        my_memcpy(v, g->v, sizeof(g->v));
    }
}
static double tri_edge(const float* a, const float* b, double x, double y) {
    return ((double)b[0] - a[0]) * (y - a[1]) - ((double)b[1] - a[1]) * (x - a[0]);
}
/* Whether the shape covers pixel centre (x, y) in window coordinates before the window offset. */
static int tri_gx_shape(const struct TriGxCase* g, const float v[3][2], double x, double y) {
    const double h = g->size * 0.5;
    switch (g->shape) {
    case TRI_GX_POINT:
        return x >= v[0][0] - h && x < v[0][0] + h && y >= v[0][1] - h && y < v[0][1] + h;
    case TRI_GX_VLINE:
        return x >= v[0][0] - h && x < v[0][0] + h && y >= v[0][1] && y < v[1][1];
    case TRI_GX_HLINE:
        return y >= v[0][1] - h && y < v[0][1] + h && x >= v[0][0] && x < v[1][0];
    default: {
        const double e0 = tri_edge(v[0], v[1], x, y), e1 = tri_edge(v[1], v[2], x, y),
                     e2 = tri_edge(v[2], v[0], x, y);
        return (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
    }
    }
}
/* Models: the pixels the shape covers clipped to the guard band (gx, gy; < 0 = not clipped),
   offset, in the target; kind 0 = clipped / none. */
#define TRI_GX_NM 7
static const char* const k_tri_gx_model[TRI_GX_NM] = {
    "CLIP_REG", "CLIP_1", "NOCLIP", "NONE", "CLIP_X1_ONLY", "CLIP_Y1_ONLY", "CLIP_REG_ABS"};
static int tri_gx_model(const struct TriGxCase* g, const float v[3][2], int m, int px, int py) {
    if (m == 3)
        return 0;
    float sx, cx, sy, cy;
    tri_gx_viewport(g, &sx, &cx, &sy, &cy);
    const double x = px + 0.5 - g->ox, y = py + 0.5;
    if (!tri_gx_shape(g, v, x, y))
        return 0;
    double gx = -1.0, gy = -1.0;
    const float rx = tri_uf(g->gb[2]), ry = tri_uf(g->gb[0]);
    switch (m) {
    case 0:
        gx = rx;
        gy = ry;
        if (!(gx > 0.0) || !(gy > 0.0))
            return -1;
        break;
    case 1:
        gx = gy = 1.0;
        break;
    case 2:
        return 1;
    case 4:
        gx = 1.0;
        break;
    case 5:
        gy = 1.0;
        break;
    default:
        gx = rx < 0 ? -rx : rx;
        gy = ry < 0 ? -ry : ry;
        if (!(gx > 0.0) || !(gy > 0.0))
            return -1;
        break;
    }
    const double nx = (x - cx) / sx, ny = (y - cy) / (sy < 0 ? -sy : sy);
    if (gx >= 0.0 && (nx > gx || nx < -gx))
        return 0;
    if (gy >= 0.0 && (ny > gy || ny < -gy))
        return 0;
    return 1;
}
static void tri_gx_float(uint32_t u) {
    const float f = tri_uf(u);
    if (u == 0x7F800000u)
        tri_s("+inf");
    else if (u == 0xFF800000u)
        tri_s("-inf");
    else if ((u & 0x7F800000u) == 0x7F800000u)
        tri_s("NaN");
    else {
        if (u & 0x80000000u)
            tri_s("-");
        const float a = f < 0 ? -f : f;
        tri_u((unsigned long long)a);
        tri_s(".");
        tri_u((unsigned long long)((a - (float)(unsigned long long)a) * 100.0f + 0.5f));
    }
}
static int tri_gx_case(struct TriangleContext* c, int k) {
    const struct TriGxCase* g = &g_tri_gx[k];
    my_memset(c->map, 0, TRIANGLE_RT_PX * 4);
    uint32_t* ttst = c->tab + 0x3D00;
    uint32_t* tvs = c->tab + 0x3B00;
    float* pos = (float*)(c->tab + 0x3B40);
    const uint32_t value = 0x300u + (uint32_t)k;
    tri_cov_table(ttst, c->map, TRIANGLE_RT_W, TRIANGLE_RT_PX, value, 1, 1, 1, 1);
    float sx, cx, sy, cy;
    tri_gx_viewport(g, &sx, &cx, &sy, &cy);
    float v[3][2];
    tri_gx_vertices(g, v);
    const int nv = g->shape == TRI_GX_POINT ? 1 : g->shape >= TRI_GX_VLINE ? 2 : 3;
    for (int i = 0; i < 3; i++) {
        pos[i * 4 + 0] = (v[i][0] - cx) / sx;
        pos[i * 4 + 1] = (v[i][1] - cy) / sy;
        pos[i * 4 + 2] = 0.0f;
        pos[i * 4 + 3] = 1.0f;
    }
    tri_vsharp(tvs, (uint64_t)(uintptr_t)pos, 0, 64, 0, 4, 4);
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    pm4_emit(&b, pm4_type3(PM4_SET_CONTEXT_REG, 7));
    pm4_emit(&b, CTX_VIEWPORT0);
    pm4_emit_f(&b, sx);
    pm4_emit_f(&b, cx);
    pm4_emit_f(&b, sy);
    pm4_emit_f(&b, cy);
    pm4_emit_f(&b, 1.0f);
    pm4_emit_f(&b, 0.0f);
    pm4_set_context_regs(&b, 0x2FA, g->gb, 4);
    pm4_set_context_reg(&b, 0x2F9, g->vtx_cntl); /* PA_SU_VTX_CNTL */
    pm4_set_context_reg(&b, 0x08D, g->hwso); /* PA_SU_HARDWARE_SCREEN_OFFSET */
    pm4_set_context_reg(&b, 0x280, (g->size * 8u) | ((g->size * 8u) << 16)); /* PA_SU_POINT_SIZE */
    pm4_set_context_reg(&b, 0x282, g->size * 8u); /* PA_SU_LINE_CNTL */
    pm4_set_context_reg(&b, CTX_CLIPPER_CONTROL, (1u << 19) | (g->clip_disable << 16));
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, (uint32_t)(uint16_t)g->ox);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_VIEWPORT_SCISSOR0, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_MODE_CONTROL, 0);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, g->ox != 0 ? (1u << 16) : 0u);
    if (g->shape == TRI_GX_FULL) {
        tri_vs(&b, c->vs_full, TRI_VS_FULL_RSRC1, 0);
    } else {
        tri_vs(&b, c->vs_pos, TRI_VS_POS_RSRC1, 2);
        tri_ptr_ud(&b, SH_VS_USER_DATA_0, tvs);
    }
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE,
                        g->shape == TRI_GX_POINT ? 1u : g->shape >= TRI_GX_VLINE ? 2u : 4u);
    tri_ps(&b, c, ttst);
    pm4_draw_index_auto(&b, (uint32_t)nv);
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r == 0)
        r = tri_wait(c);
    if (r < 0)
        return r;
    uint32_t n_map = 0, n_model[TRI_GX_NM], miss[TRI_GX_NM];
    int valid[TRI_GX_NM];
    for (int m = 0; m < TRI_GX_NM; m++)
        n_model[m] = miss[m] = 0, valid[m] = 1;
    for (int y = 0; y < TRIANGLE_RT_H; y++)
        for (int x = 0; x < TRIANGLE_RT_W; x++) {
            const int got = c->map[y * TRIANGLE_RT_W + x] == value;
            n_map += (uint32_t)got;
            for (int m = 0; m < TRI_GX_NM; m++) {
                const int want = tri_gx_model(g, v, m, x, y);
                if (want < 0) {
                    valid[m] = 0;
                    continue;
                }
                n_model[m] += (uint32_t)want;
                miss[m] += (uint32_t)(got != want);
            }
        }
    int bb[4];
    tri_bbox(c->map, value, bb);
    tri_s(g->id);
    tri_s(": guard band clip x ");
    tri_gx_float(g->gb[2]);
    tri_s(" y ");
    tri_gx_float(g->gb[0]);
    tri_s(" discard x ");
    tri_gx_float(g->gb[3]);
    tri_s(" y ");
    tri_gx_float(g->gb[1]);
    tri_s(" PA_SU_VTX_CNTL ");
    tri_x(g->vtx_cntl, 2);
    tri_s(" hw screen offset x ");
    tri_u(g->hwso * 16u);
    tri_s(g->clip_disable ? " CLIP_DISABLE" : "");
    tri_s(" window offset ");
    tri_i(g->ox);
    tri_s(" viewport ");
    tri_s(g->vp_full ? "0,0-256,128" : "64,32-192,96");
    tri_s(g->shape == TRI_GX_POINT ? " point size " : g->shape >= TRI_GX_VLINE ? " line width " : "");
    if (g->shape == TRI_GX_POINT || g->shape >= TRI_GX_VLINE)
        tri_u(g->size);
    tri_s("\n  vertices");
    for (int i = 0; i < nv; i++) {
        tri_s(" ");
        tri_i((long long)v[i][0]);
        tri_s(",");
        tri_i((long long)v[i][1]);
    }
    tri_s("\n  pixels ");
    tri_u(n_map);
    tri_s(" bbox ");
    tri_rect(bb);
    tri_s("\n ");
    for (int m = 0; m < TRI_GX_NM; m++) {
        if (!valid[m])
            continue;
        tri_s(" ");
        tri_s(k_tri_gx_model[m]);
        tri_s(" ");
        tri_u(n_model[m]);
        tri_s("/");
        tri_u(miss[m]);
    }
    tri_s(" (model px / differ)\n  summary");
    int any = 0;
    for (int m = 0; m < TRI_GX_NM; m++)
        if (valid[m] && miss[m] == 0) {
            tri_s(" ");
            tri_s(k_tri_gx_model[m]);
            any = 1;
        }
    if (!any)
        tri_s(" DIFF");
    tri_s("\n");
    return 0;
}

/* ==== I: index fetch against a write after the submit ===========================================
 */
#define TRI_DRAWS 3
struct TriIndexCase {
    char id[24];
    uint8_t pfp, packet, only_last, isize;
    uint32_t delay_us;
    uint32_t offset[TRI_DRAWS], count[TRI_DRAWS]; /* the draws after the wait, count 0: none */
};
#define TRI_NI 58
#define TRI_INDEX_BUDGET 0x3000u
static struct TriIndexCase g_tri_ic[TRI_NI];
static void tri_index_cases(void) {
    static const uint32_t rg[5][2] = {
        {26622, 6144}, {32763, 3}, {24574, 8192}, {16382, 16384}, {0, 6144}};
    int n = 0;
    for (int e = 0; e < 2; e++)
        for (int p = 0; p < 2; p++)
            for (int r = 0; r < 5; r++)
                for (int d = 0; d < 2; d++, n++) {
                    struct TriIndexCase* s = &g_tri_ic[n];
                    my_memset(s, 0, sizeof(*s));
                    int i = 0;
                    const char* a = e ? "I_PFP_" : "I_ME_";
                    while (*a)
                        s->id[i++] = *a++;
                    a = p ? "IDX2_" : "OFS2_";
                    while (*a)
                        s->id[i++] = *a++;
                    s->id[i++] = (char)('0' + r);
                    s->id[i++] = d ? 'd' : '-';
                    s->pfp = (uint8_t)e;
                    s->packet = (uint8_t)p;
                    s->offset[0] = rg[r][0];
                    s->count[0] = rg[r][1];
                    s->delay_us = d ? 2000u : 0u;
                    s->isize = 2;
                }
    static const struct {
        const char* id;
        uint8_t isize;
        uint32_t offset[TRI_DRAWS], count[TRI_DRAWS];
    } k_more[] = {
        {"I_RP", 2, {26622}, {6144}},
        {"I_P16_8000", 2, {16384}, {16384}},
        {"I_P16_8800", 2, {17408}, {12288}},
        {"I_P16_8FFE", 2, {18431}, {12288}},
        {"I_P32_4000", 4, {4096}, {8192}},
        {"I_P32_3FFC", 4, {4095}, {8192}},
        {"I_2DRAW", 2, {0, 16384}, {1024, 12288}},
        {"I_A16_8002", 2, {16385}, {12288}},
        {"I_A16_8402", 2, {16897}, {12288}},
        {"I_A32_8004", 4, {8193}, {6144}},
        {"I_2DRAW_U", 2, {1, 16384}, {1023, 12288}},
        {"I_3DRAW", 2, {0, 4096, 16384}, {1024, 1024, 12288}},
        {"I_R16_8040", 2, {16416}, {12288}},
        {"I_R16_8080", 2, {16448}, {12288}},
        {"I_R16_8100", 2, {16512}, {12288}},
        {"I_R16_8200", 2, {16640}, {12288}},
        {"I_R16_8300", 2, {16768}, {12288}},
        {"I_R16_83C0", 2, {16864}, {12288}},
    };
    for (unsigned m = 0; m < sizeof(k_more) / sizeof(k_more[0]); m++, n++) {
        struct TriIndexCase* s = &g_tri_ic[n];
        my_memset(s, 0, sizeof(*s));
        const char* a = k_more[m].id;
        for (int i = 0; *a; i++)
            s->id[i] = *a++;
        s->isize = k_more[m].isize;
        for (int d = 0; d < TRI_DRAWS; d++) {
            s->offset[d] = k_more[m].offset[d];
            s->count[d] = k_more[m].count[d];
        }
        s->only_last = m == 0;
    }
}
/* Budget model (doc at the top) with the start rounded to the nearest multiple of align bytes: how
   many indices of each draw are old. */
static void tri_budget_model(const struct TriIndexCase* s, uint32_t align,
                             uint32_t old[TRI_DRAWS]) {
    uint32_t left = TRI_INDEX_BUDGET;
    for (int d = 0; d < TRI_DRAWS; d++) {
        old[d] = 0;
        if (s->count[d] == 0 || s->pfp)
            continue;
        uint32_t start = s->offset[d] * s->isize;
        uint32_t end = start + s->count[d] * s->isize;
        uint32_t up = (start + align / 2) & ~(align - 1);
        uint32_t old_end = up + left < end ? up + left : end;
        old[d] = (old_end - start + s->isize - 1) / s->isize;
        left -= old_end > up ? old_end - up : 0;
    }
}
static void tri_wait_reg_mem(struct PM4Builder* b, volatile uint32_t* addr, int pfp) {
    uint64_t a = (uint64_t)(uintptr_t)addr;
    pm4_emit(b, pm4_type3(0x3C, 6));
    pm4_emit(b, (1u << 4) | 3u | (pfp ? 0x100u : 0u)); /* memory, equal, ENGINE */
    pm4_emit(b, (uint32_t)a & 0xFFFFFFFCu);
    pm4_emit(b, (uint32_t)(a >> 32) & 0xFFFFu);
    pm4_emit(b, 1);
    pm4_emit(b, 0xFFFFFFFFu);
    pm4_emit(b, 10);
}
static void tri_index_base(struct PM4Builder* b, const void* p) {
    uint64_t a = (uint64_t)(uintptr_t)p;
    pm4_emit(b, pm4_type3(0x26, 2));
    pm4_emit(b, (uint32_t)(a & 0xFFFFFFFEu));
    pm4_emit(b, (uint32_t)(a >> 32));
}
static uint32_t g_tri_gnm_ofs[9];
/* Counts and logs draw d's indices against the budget model with the start rounded up to 8 and
   to 2048 bytes. */
static void tri_index_report(struct TriangleContext* c, const struct TriIndexCase* s, int d,
                             uint32_t left) {
    const uint32_t offset = s->offset[d], count = s->count[d];
    uint32_t n_old = 0, n_new = 0, n_both = 0, n_none = 0;
    int first_new = -1, last_old = -1;
    tri_s("  runs");
    int runs = 0, prev = -1, run0 = 0;
    for (uint32_t j = 0; j <= count; j++) {
        int st = -2;
        if (j < count) {
            uint32_t i = offset + j;
            int o = c->flags[i] != 0, nw = c->flags[TRIANGLE_NEW + i] != 0;
            if (s->only_last && i != 32765)
                nw = 0;
            st = o | (nw << 1);
            n_old += st == 1;
            n_new += st == 2;
            n_both += st == 3;
            n_none += st == 0;
            if ((st & 2) && first_new < 0)
                first_new = (int)j;
            if (st & 1)
                last_old = (int)j;
        }
        if (st != prev) {
            if (prev >= 0 && runs < 16) {
                static const char* nm[4] = {"none", "old", "new", "both"};
                tri_s(" [");
                tri_u((unsigned)run0);
                tri_s("..");
                tri_u(j);
                tri_s(") ");
                tri_s(nm[prev]);
                runs++;
            }
            prev = st;
            run0 = (int)j;
        }
    }
    tri_s("\n  old ");
    tri_u(n_old);
    tri_s(" new ");
    tri_u(n_new);
    tri_s(" both ");
    tri_u(n_both);
    tri_s(" none ");
    tri_u(n_none);
    tri_s(" first_new ");
    tri_i(first_new);
    tri_s(" last_old ");
    tri_i(last_old);
    static const uint32_t k_align[4] = {16, 64, 256, 1024};
    uint32_t pm[4][TRI_DRAWS];
    for (int k = 0; k < 4; k++)
        tri_budget_model(s, k_align[k], pm[k]);
    const uint32_t start = offset * s->isize;
    const uint32_t old_end = start + n_old * s->isize;
    tri_s("\n  old up to byte ");
    tri_x(old_end, 4);
    if (!s->pfp && n_old != 0 && n_new != 0) {
        tri_s(", start as read (old end - budget left ");
        tri_x(left, 4);
        tri_s(") ");
        tri_x(old_end - left, 4);
    }
    tri_s("\n  budget model old, start to the nearest A:");
    for (int k = 0; k < 4; k++) {
        tri_s(" A ");
        tri_u(k_align[k]);
        tri_s(" ");
        tri_u(s->only_last ? count : pm[k][d]);
    }
    tri_s("\n  summary ");
    tri_s(n_none ? "MISSING" : n_new == 0 ? "ALL OLD" : n_old == 0 ? "ALL NEW" : "SPLIT");
    int any = 0;
    for (int k = 0; k < 4; k++) {
        const uint32_t m = s->only_last ? count : pm[k][d];
        if (n_none == 0 && n_both == 0 && n_old == m && n_new == (s->only_last ? 0 : count - m)) {
            tri_s(any ? " " : " MODEL A ");
            tri_u(k_align[k]);
            any = 1;
        }
    }
    tri_s(any ? "\n" : " DIFF\n");
}
static int tri_index_case(struct TriangleContext* c, int k) {
    const struct TriIndexCase* s = &g_tri_ic[k];
    uint32_t* ib32 = (uint32_t*)c->ib;
    if (s->isize == 4) {
        for (uint32_t i = 0; i < TRIANGLE_INDICES / 2; i++)
            ib32[i] = i;
    } else {
        for (uint32_t i = 0; i < TRIANGLE_INDICES; i++)
            c->ib[i] = (uint16_t)i;
    }
    my_memset(c->flags, 0, 65536 * 4);
    c->fence[16] = 0;
    c->fence[32] = 0;
    uint32_t* t = c->tab + 0x3C00;
    tri_vsharp(t, (uint64_t)(uintptr_t)c->flags, 0, 65536 * 4, 0, 4, 4);
    struct PM4Builder b;
    tri_begin(&b, c);
    tri_common(&b, c);
    pm4_set_context_reg(&b, CTX_WINDOW_OFFSET, 0);
    tri_scissor(&b, CTX_SCREEN_SCISSOR, 0, 0, TRIANGLE_RT_W, TRIANGLE_RT_H, 0);
    tri_scissor(&b, CTX_WINDOW_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    tri_scissor(&b, CTX_GENERIC_SCISSOR, 0, 0, TRIANGLE_OPEN, TRIANGLE_OPEN, 1);
    pm4_set_context_reg(&b, CTX_POLYGON_CONTROL, 0);
    tri_vs(&b, c->vs_index, TRI_VS_INDEX_RSRC1, 2);
    tri_ptr_ud(&b, SH_VS_USER_DATA_0, t);
    tri_ps(&b, c, c->tab + 0x3F00);
    tri_cov_table(c->tab + 0x3F00, c->scratch_map, TRIANGLE_RT_W, TRIANGLE_RT_PX, 0, 0, 0, 0, 0);
    pm4_set_uconfig_reg(&b, UCFG_PRIMITIVE_TYPE, 1);
    pm4_emit(&b, pm4_type3(0x2A, 1)); /* INDEX_TYPE: the app's setIndexSize(16, 0), or 32-bit */
    pm4_emit(&b, (1u << 10) | (s->isize == 4 ? 1u : 0u));
    pm4_write_data_dword(&b, c->fence + 32, 1); /* the CP has reached the wait */
    tri_wait_reg_mem(&b, c->fence + 16, s->pfp);
    if (s->packet == 0) {
        tri_index_base(&b, c->ib);
        if (pm4_have_space(&b, 9)) {
            sceGnmDrawIndexOffset(b.buf + b.off, 9, s->offset[0], s->count[0], 0);
            for (int i = 0; i < 9; i++)
                g_tri_gnm_ofs[i] = b.buf[b.off + i];
            b.off += 9;
        } else {
            b.overflow++;
        }
        for (int d = 1; d < TRI_DRAWS && s->count[d]; d++) {
            if (pm4_have_space(&b, 9)) {
                sceGnmDrawIndexOffset(b.buf + b.off, 9, s->offset[d], s->count[d], 0);
                b.off += 9;
            } else {
                b.overflow++;
            }
        }
    } else {
        pm4_draw_index_2(&b, s->count[0], (uint64_t)(uintptr_t)(c->ib + s->offset[0]), s->count[0]);
    }
    tri_end(&b, c);
    int r = tri_kick(c, &b);
    if (r < 0)
        return r;
    uint64_t t0 = sceKernelGetProcessTime();
    while (c->fence[32] != 1) {
        if (sceKernelGetProcessTime() - t0 > TRIANGLE_TIMEOUT_US) {
            c->fence[16] = 1; /* release it anyway */
            tri_wait(c);
            return -1;
        }
    }
    uint64_t tr = sceKernelGetProcessTime();
    if (s->delay_us)
        sceKernelUsleep(s->delay_us);
    uint64_t t1 = sceKernelGetProcessTime();
    if (s->only_last) {
        c->ib[32765] = (uint16_t)(TRIANGLE_NEW + 32765);
    } else {
        for (int d = 0; d < TRI_DRAWS; d++)
            for (uint32_t i = s->offset[d]; i < s->offset[d] + s->count[d]; i++) {
                if (s->isize == 4)
                    ib32[i] = TRIANGLE_NEW + i;
                else
                    c->ib[i] = (uint16_t)(TRIANGLE_NEW + i);
            }
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    c->fence[16] = 1;
    uint64_t t2 = sceKernelGetProcessTime();
    r = tri_wait(c);
    if (r < 0)
        return r;
    tri_s(s->id);
    tri_s(": engine ");
    tri_s(s->pfp ? "PFP" : "ME");
    tri_s(s->packet ? " DRAW_INDEX_2" : " DRAW_INDEX_OFFSET_2");
    tri_s(s->isize == 4 ? " 32-bit" : " 16-bit");
    tri_s(s->only_last ? " (last index changed)" : "");
    tri_s("\n  submit->wait reached ");
    tri_u(tr - t0);
    tri_s(" us, delay ");
    tri_u(t1 - tr);
    tri_s(" us, writes ");
    tri_u(t2 - t1);
    tri_s(" us\n");
    if (s->packet == 0) {
        tri_s("  sceGnmDrawIndexOffset dwords");
        for (int i = 0; i < 9; i++) {
            tri_s(" ");
            tri_x(g_tri_gnm_ofs[i], 8);
        }
        tri_s("\n");
    }
    uint32_t left = TRI_INDEX_BUDGET;
    for (int d = 0; d < TRI_DRAWS && s->count[d]; d++) {
        tri_s("  draw ");
        tri_u((unsigned)d);
        tri_s(": offset ");
        tri_u(s->offset[d]);
        tri_s(" (byte ");
        tri_x(s->offset[d] * s->isize, 4);
        tri_s(") count ");
        tri_u(s->count[d]);
        tri_s("\n");
        tri_index_report(c, s, d, left);
        uint32_t n_old = 0;
        for (uint32_t j = 0; j < s->count[d]; j++)
            n_old += c->flags[s->offset[d] + j] != 0;
        const uint32_t start = s->offset[d] * s->isize, old_end = start + n_old * s->isize;
        left = old_end - start < left ? left - (old_end - start) : 0;
    }
    tri_s("\n");
    return 0;
}

/* ==== RP: the app's frame ======================================================================
 */
static int g_tri_neo;
static void tri_ctx(struct PM4Builder* b, uint32_t reg, uint32_t v) {
    pm4_set_context_reg(b, reg - 0xA000u, v);
}
static int tri_gnm(struct PM4Builder* b, uint32_t dw) {
    if (!pm4_have_space(b, dw)) {
        b->overflow++;
        return 0;
    }
    return 1;
}
/* The app's command buffer (main.cpp 1666-1813) with its render target at fb. */
static void tri_rp_build(struct PM4Builder* b, struct TriangleContext* c, void* fb) {
    pm4_init(b, c->dcb, TRIANGLE_DCB_DW);
    {
        int w = sceGnmDrawInitDefaultHardwareState350(b->buf + b->off, 0x100);
        if (w > 0)
            b->off += (uint32_t)w;
    }
    {
        uint32_t base = (uint32_t)((uint64_t)(uintptr_t)fb >> 8);
        uint32_t r[14] = {base,
                          (DISPLAY_W / 8) - 1,
                          (DISPLAY_W * DISPLAY_H / 64) - 1,
                          0,
                          CB_INFO_DISPLAY_SRGB,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0,
                          0xFF0000u,
                          0,
                          0};
        pm4_set_context_regs(b, CTX_CB_COLOR0_BASE, r, 14);
        pm4_emit(b, 0xC0001000u);
        pm4_emit(b, (uint32_t)DISPLAY_W | ((uint32_t)DISPLAY_H << 16));
    }
    tri_ctx(b, 0xA08E, 0xF);
    {
        float sc[3] = {DISPLAY_W * 0.5f, (0.0f - DISPLAY_H) * 0.5f, 0.5f};
        float of[3] = {DISPLAY_W * 0.5f, DISPLAY_H * 0.5f, 0.5f};
        uint32_t z[2] = {0x00000000u, 0x3F800000u};
        pm4_set_context_regs(b, 0xB4, z, 2);
        pm4_emit(b, pm4_type3(PM4_SET_CONTEXT_REG, 7));
        pm4_emit(b, 0x10F);
        pm4_emit_f(b, sc[0]);
        pm4_emit_f(b, of[0]);
        pm4_emit_f(b, sc[1]);
        pm4_emit_f(b, of[1]);
        pm4_emit_f(b, sc[2]);
        pm4_emit_f(b, of[2]);
    }
    tri_ctx(b, 0xA206, 0x43F);
    tri_scissor(b, CTX_SCREEN_SCISSOR, 0, 0, DISPLAY_W, DISPLAY_H, 0);
    tri_ctx(b, 0xA080, 100u);
    tri_scissor(b, CTX_GENERIC_SCISSOR, 0, 100, DISPLAY_W, DISPLAY_H, 0);
    tri_scissor(b, CTX_WINDOW_SCISSOR, 0, 0, DISPLAY_W - 100, DISPLAY_H, 1);
    tri_ctx(b, 0xA292, 2);
    tri_scissor(b, CTX_VIEWPORT_SCISSOR0, 0, 0, DISPLAY_W, DISPLAY_H - 100, 1);
    tri_ctx(b, 0xA08D, (32u << 16) | 60u);
    {
        const uint32_t gb[4] = {0x42700000u, 0x3F800000u, 0x42000000u, 0x3F800000u};
        pm4_set_context_regs(b, 0x2FA, gb, 4);
    }
    if (tri_gnm(b, 29 + 40)) {
        sceGnmSetEmbeddedVsShader(b->buf + b->off, 29, 0, 0);
        b->off += 29;
        sceGnmSetEmbeddedPsShader(b->buf + b->off, 40, 0);
        b->off += 40;
    }
    pm4_emit(b, pm4_type3(PM4_SET_UCONFIG_REG, 2));
    pm4_emit(b, ((uint32_t)(g_tri_neo == 1) << 28) | 0x242u);
    pm4_emit(b, 17); /* RECT_LIST */
    if (tri_gnm(b, 7)) {
        sceGnmDrawIndexAuto(b->buf + b->off, 7, 3, 0);
        b->off += 7;
    }
    /* waitForGraphicsWrites(0, 1, 0, WB_INV_L1_L2, FLUSH_INV_CB, stall disabled) */
    pm4_emit(b, 0xC0055800u);
    pm4_emit(b, (1u << 31) | (0x02000000u & 0x7FFFFFFFu) | ((0x38u & 0x30u) << 18) |
                    ((0x38u & 0xBu) << 15));
    pm4_emit(b, 1);
    pm4_emit(b, 0);
    pm4_emit(b, 0);
    pm4_emit(b, 0);
    pm4_emit(b, 10);
    {
        uint64_t v = (uint64_t)(uintptr_t)c->rp_vs, p = (uint64_t)(uintptr_t)c->rp_ps;
        uint32_t vs[7] = {
            (uint32_t)(v >> 8), (uint32_t)(v >> 40), 0x002C0002u, 0x00000008u, 0, 4, 0};
        uint32_t ps[12] = {
            (uint32_t)(p >> 8), (uint32_t)(p >> 40), 0x002C0000u, 0, 0, 4, 2, 2, 1, 0, 0x10u, 0xF};
        if (tri_gnm(b, 29 + 40)) {
            sceGnmSetVsShader(b->buf + b->off, 29, vs, 0);
            b->off += 29;
            sceGnmSetPsShader350(b->buf + b->off, 40, ps);
            b->off += 40;
        }
    }
    tri_ctx(b, 0xA191, 0);
    tri_ptr_ud(b, SH_VS_USER_DATA_0, c->rp_fetch);
    tri_ptr_ud(b, SH_VS_USER_DATA_0 + 2, c->rp_vsharps);
    pm4_set_sh_regs(b, SH_PS_USER_DATA_0, c->rp_test_vsharp, 4);
    pm4_emit(b, pm4_type3(PM4_SET_UCONFIG_REG, 2));
    pm4_emit(b, ((uint32_t)(g_tri_neo == 1) << 28) | 0x242u);
    pm4_emit(b, 4);
    if (tri_gnm(b, 7)) {
        sceGnmDrawIndexAuto(b->buf + b->off, 7, 3, 0);
        b->off += 7;
    }
    pm4_emit(b, 0xC0055800u);
    pm4_emit(b, (1u << 31) | (0x02000000u & 0x7FFFFFFFu) | ((0x38u & 0x30u) << 18) |
                    ((0x38u & 0xBu) << 15));
    pm4_emit(b, 1);
    pm4_emit(b, 0);
    pm4_emit(b, 0);
    pm4_emit(b, 0);
    pm4_emit(b, 10);
    pm4_emit(b, pm4_type3(0x2A, 1));
    pm4_emit(b, 1u << 10);
    tri_wait_reg_mem(b, c->rp_wait, 0);
    tri_index_base(b, c->rp_index);
    if (tri_gnm(b, 9)) {
        sceGnmDrawIndexOffset(b->buf + b->off, 9, 32766 - 6144, 6144, 0);
        b->off += 9;
    }
    tri_end(b, c);
}
static void tri_rp_setup(struct TriangleContext* c) {
    my_memcpy(c->rp_vertices, k_rp_vertices, sizeof(k_rp_vertices));
    my_memcpy(c->rp_vindex, k_rp_vindex, sizeof(k_rp_vindex));
    uint64_t v = (uint64_t)(uintptr_t)c->rp_vertices;
    tri_vsharp(c->rp_vsharps, v + 1, 20, 5, TRI_DST_XY01, 7, 11);
    tri_vsharp(c->rp_vsharps + 4, v + 8, 20, 5, TRI_DST_XYZ0, 7, 13);
    /* its PS V# (11_11_10 FLOAT, one record); the pixel shader does not read it */
    c->rp_test[0] = 0;
    tri_vsharp(c->rp_test_vsharp, (uint64_t)(uintptr_t)c->rp_test, 4, 1, TRI_DST_XYZ0, 7, 7);
    my_memset(c->rp_index, 0, 0x10000);
    c->rp_index[10921 * 3 + 0] = 1;
    c->rp_index[10921 * 3 + 1] = 4;
    c->rp_index[10921 * 3 + 2] = 3;
    *c->rp_wait = 0;
}
/* Draws the frame into fb; 0 done, -1 timeout, -2 not submitted. */
static int tri_rp_draw(struct TriangleContext* c, void* fb, int fill) {
    uint32_t* p = (uint32_t*)fb;
    for (long i = 0; fill && i < (long)DISPLAY_W * DISPLAY_H; i++)
        p[i] = 0xFFFFFFFFu;
    tri_rp_setup(c);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    struct PM4Builder b;
    tri_rp_build(&b, c, fb);
    int r = tri_kick(c, &b);
    if (r < 0)
        return r;
    c->rp_vindex[6] = 0xF;
    c->rp_index[10921 * 3 + 2] = 0xF;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    *c->rp_wait = 1;
    return tri_wait(c);
}
static int tri_is_black(uint32_t v) {
    return (v & 0x00FFFFFFu) == 0;
}
static int tri_is_colour(uint32_t v) {
    uint32_t r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, bl = v & 0xFF;
    return !(r == g && g == bl);
}
static void tri_rp_report(const uint32_t* p) {
    int bb[4] = {DISPLAY_W, DISPLAY_H, 0, 0}, cb[4] = {DISPLAY_W, DISPLAY_H, 0, 0};
    uint32_t nw = 0, nb = 0, nc = 0, no = 0;
    for (int y = 0; y < DISPLAY_H; y++)
        for (int x = 0; x < DISPLAY_W; x++) {
            uint32_t v = p[(long)y * DISPLAY_W + x];
            int* r = 0;
            if (v == 0xFFFFFFFFu)
                nw++;
            else if (tri_is_black(v))
                nb++, r = bb;
            else if (tri_is_colour(v))
                nc++, r = cb;
            else
                no++;
            if (r) {
                if (x < r[0])
                    r[0] = x;
                if (y < r[1])
                    r[1] = y;
                if (x + 1 > r[2])
                    r[2] = x + 1;
                if (y + 1 > r[3])
                    r[3] = y + 1;
            }
        }
    tri_s("pixels: white ");
    tri_u(nw);
    tri_s(" black ");
    tri_u(nb);
    tri_s(" coloured ");
    tri_u(nc);
    tri_s(" other ");
    tri_u(no);
    tri_s("\nblack bbox ");
    tri_rect(bb);
    tri_s(" (model 100,100-1820,980)\ncoloured bbox ");
    tri_rect(cb);
    tri_s("\n");
    static const int rows[3] = {300, 630, 900}, cols[3] = {600, 960, 1360};
    for (int k = 0; k < 3; k++) {
        int y = rows[k], first = -1, last = -1, cf = -1, cl = -1;
        for (int x = 0; x < DISPLAY_W; x++) {
            uint32_t v = p[(long)y * DISPLAY_W + x];
            if (v != 0xFFFFFFFFu) {
                if (first < 0)
                    first = x;
                last = x;
            }
            if (tri_is_colour(v)) {
                if (cf < 0)
                    cf = x;
                cl = x;
            }
        }
        tri_s("row ");
        tri_u((unsigned)y);
        tri_s(": not white ");
        tri_i(first);
        tri_s("..");
        tri_i(last);
        tri_s(" coloured ");
        tri_i(cf);
        tri_s("..");
        tri_i(cl);
        tri_s("\n");
    }
    for (int k = 0; k < 3; k++) {
        int x = cols[k], first = -1, last = -1, cf = -1, cl = -1;
        for (int y = 0; y < DISPLAY_H; y++) {
            uint32_t v = p[(long)y * DISPLAY_W + x];
            if (v != 0xFFFFFFFFu) {
                if (first < 0)
                    first = y;
                last = y;
            }
            if (tri_is_colour(v)) {
                if (cf < 0)
                    cf = y;
                cl = y;
            }
        }
        tri_s("column ");
        tri_u((unsigned)x);
        tri_s(": not white ");
        tri_i(first);
        tri_s("..");
        tri_i(last);
        tri_s(" coloured ");
        tri_i(cf);
        tri_s("..");
        tri_i(cl);
        tri_s("\n");
    }
    /* triangle 1 centroid (960, 630), triangle 2 (1360, 450), the rect's corners, outside */
    static const int sp[9][2] = {{960, 630},  {1360, 450}, {100, 100},   {99, 99},   {1819, 979},
                                 {1820, 980}, {10, 10},    {1000, 1050}, {1900, 500}};
    tri_s("samples");
    for (int k = 0; k < 9; k++) {
        tri_s(" (");
        tri_u((unsigned)sp[k][0]);
        tri_s(",");
        tri_u((unsigned)sp[k][1]);
        tri_s(")=");
        tri_x(p[(long)sp[k][1] * DISPLAY_W + sp[k][0]], 8);
    }
    tri_s("\n");
}
static void tri_show(int video) {
    sceVideoOutSubmitFlip(video, 0, 1, 0);
    for (int i = 0; i < TRIANGLE_SHOW_S * 10; i++)
        sceKernelUsleep(100000);
}

/* ==== RPB: the app's frame with its index buffer over the frame's first 16 KiB ===================
 */
/* In a reserved range: frame at +0x10000 (registered, then filled white, as the app does), the
   index buffer's second half mapped at +0x4000 and its first half fixed at +0xC000, over the
   frame's first 16 KiB - the layout shadPS4 gives the app. Then the app's frame, shown 10 s. */
static int tri_rp_break(struct TriangleContext* c, int video) {
    tri_s("### RPB: the app's frame with its index buffer over the frame's first 16 KiB\n");
    void* range = 0;
    int r_res = sceKernelReserveVirtualRange(&range, 0x810000, 0, 0x10000);
    long fp = 0, ip = 0;
    int r_fa = -1, r_fm = -1, r_ia = -1, r_im = -1, r_fix = -1, set = -1;
    void *f = 0, *iv = 0, *t = 0;
    if (r_res == 0) {
        r_fa = sceKernelAllocateMainDirectMemory(0x7F8000, 0x10000, 3, &fp);
        if (r_fa == 0) {
            f = (uint8_t*)range + 0x10000;
            r_fm = sceKernelMapDirectMemory(&f, 0x7F8000, 0x33, 0x10, fp, 0x10000);
        }
    }
    if (r_fm == 0) {
        uint8_t attr[48];
        my_memset(attr, 0, sizeof(attr));
        sceVideoOutSetBufferAttribute(attr, 0x80000000, 1, 0, DISPLAY_W, DISPLAY_H, DISPLAY_W);
        set = sceVideoOutRegisterBuffers(video, 3, &f, 1, attr);
        uint32_t* p = (uint32_t*)f;
        for (long i = 0; i < (long)DISPLAY_W * DISPLAY_H; i++)
            p[i] = 0xFFFFFFFFu;
        r_ia = sceKernelAllocateMainDirectMemory(0x10000, 0x4000, 0, &ip);
    }
    if (r_ia == 0) {
        iv = (uint8_t*)range + 0x4000;
        r_im = sceKernelMapDirectMemory(&iv, 0x8000, 0x33, 0x10, ip + 0x8000, 0x4000);
        t = (uint8_t*)range + 0xC000;
        if (r_im == 0)
            r_fix = sceKernelMapDirectMemory(&t, 0x8000, 0x33, 0x10, ip, 0x4000);
    }
    tri_kd("reserve", r_res);
    tri_kv("at", (uint64_t)(uintptr_t)range);
    tri_kd("frame", r_fm);
    tri_kv("at", (uint64_t)(uintptr_t)f);
    tri_kd("register", set);
    tri_kd("index_second_half", r_im);
    tri_kv("at", (uint64_t)(uintptr_t)iv);
    tri_kd("first_half_fixed", r_fix);
    tri_kv("at", (uint64_t)(uintptr_t)t);
    tri_s("\n");
    int r = 0;
    if (set >= 0 && r_fix == 0) {
        uint16_t* saved = c->rp_index;
        c->rp_index = (uint16_t*)iv;
        r = tri_rp_draw(c, f, 0);
        c->rp_index = saved;
        if (r == 0) {
            const uint32_t* p = (const uint32_t*)f;
            for (int row = 0; row < 4; row++) {
                tri_s("  row ");
                tri_u((unsigned)row);
                tri_s(" through the frame's address:");
                for (int i = 0; i < 4; i++) {
                    tri_s(" ");
                    tri_x(p[row * DISPLAY_W + i], 8);
                }
                tri_s("\n");
            }
            tri_rp_report(p);
            tri_flush();
            sceVideoOutSubmitFlip(video, set, 1, 0);
            for (int i = 0; i < TRIANGLE_SHOW_S * 10; i++)
                sceKernelUsleep(100000);
            sceVideoOutSubmitFlip(video, 0, 1, 0);
            sceKernelUsleep(200000);
        }
    } else {
        tri_s("summary RPB: NOT SET UP\n");
    }
    if (set >= 0)
        sceVideoOutUnregisterBuffers(video, set);
    if (r_fix == 0)
        sceKernelMunmap(t, 0x8000);
    if (r_im == 0)
        sceKernelMunmap(iv, 0x8000);
    if (r_fm == 0)
        sceKernelMunmap(f, 0x7F8000);
    if (r_ia == 0)
        sceKernelReleaseDirectMemory(ip, 0x10000);
    if (r_fa == 0)
        sceKernelReleaseDirectMemory(fp, 0x7F8000);
    tri_s("\n");
    return r;
}

/* ==== run ======================================================================================
 */
#define TRI_STEP_MEM 0
#define TRI_STEP_F0 1
#define TRI_STEP_MC (TRI_STEP_F0 + TRI_NFMT + 1)
#define TRI_STEP_RAW (TRI_STEP_MC + 1)
#define TRI_STEP_S0 (TRI_STEP_RAW + 1)
#define TRI_STEP_GB0 (TRI_STEP_S0 + TRI_NS)
#define TRI_STEP_GX0 (TRI_STEP_GB0 + TRI_NG)
#define TRI_STEP_I0 (TRI_STEP_GX0 + TRI_NGX)
#define TRI_STEP_RP (TRI_STEP_I0 + TRI_NI)
#define TRI_STEP_RPB (TRI_STEP_RP + 1)
#define TRI_STEPS (TRI_STEP_RPB + 1)
static void tri_step_name(int k) {
    if (k == TRI_STEP_MEM)
        tri_s("MEM");
    else if (k == TRI_STEP_MC)
        tri_s("MC");
    else if (k == TRI_STEP_RAW)
        tri_s("RAW");
    else if (k < TRI_STEP_MC) {
        tri_s("F_");
        tri_s(k - TRI_STEP_F0 < TRI_NFMT ? k_tri_fmt[k - TRI_STEP_F0].name : "RP");
    } else if (k < TRI_STEP_GB0)
        tri_s(g_tri_sc[k - TRI_STEP_S0].id);
    else if (k < TRI_STEP_GX0) {
        tri_s("GB_");
        tri_u((unsigned)(k - TRI_STEP_GB0));
    } else if (k < TRI_STEP_I0)
        tri_s(g_tri_gx[k - TRI_STEP_GX0].id);
    else if (k < TRI_STEP_RP)
        tri_s(g_tri_ic[k - TRI_STEP_I0].id);
    else if (k == TRI_STEP_RP)
        tri_s("RP");
    else
        tri_s("RPB");
}
/* Returns 0, or -1 when the GPU hung (the caller stops the app). */
static int triangle_run(int video, void* fb0) {
    struct TriangleState st;
    if (!tri_paths()) {
        trace_msg("triangle: no folder takes a file (log / state)\n");
        return 0;
    }
    tri_state_load(&st);
    tri_scissor_cases();
    tri_index_cases();
    tri_gx_cases();
    g_tri_neo = sceKernelIsNeoMode();
    struct TriangleContext* c = &g_tri;
    if (!triangle_alloc(c)) {
        trace_msg("triangle: allocation failed\n");
        return 0;
    }
    int fresh = st.next == 0 && st.inflight < 0;
    if (st.next < TRI_STEPS || st.inflight >= 0) {
        g_tri_fd = sceKernelOpen(g_tri_log_path, fresh ? 0x601 : 0x209, 0x1FF);
        if (g_tri_fd < 0) {
            trace_msg("triangle: log open failed\n");
            return 0;
        }
        tri_s(
            fresh
                ? "# OpenOrbis Gnm Triangle (red_prig) rebuilt on ShadCube4, build " TRIANGLE_BUILD
                  "\n\n"
                : "\n## resumed\n\n");
        if (st.inflight >= 0) {
            tri_s("### ");
            tri_step_name(st.inflight);
            tri_s(": CRASHED or HUNG - the app ended before its fence; skipped\nsummary ");
            tri_step_name(st.inflight);
            tri_s(": CRASHED\n\n");
            if (st.inflight == TRI_STEP_RP)
                st.rp_bad = 1;
            st.next = st.inflight + 1;
            st.inflight = -1;
            tri_state_save(&st);
        }
        tri_flush();
        for (int k = st.next; k < TRI_STEPS; k++) {
            st.inflight = k;
            st.next = k;
            tri_state_save(&st);
            int r = 0;
            if (k == TRI_STEP_MEM) {
                tri_mem_report(st.mem);
            } else if (k == TRI_STEP_MC) {
                r = tri_mc_step(c);
            } else if (k == TRI_STEP_RAW) {
                r = tri_raw_step(c);
            } else if (k < TRI_STEP_MC) {
                if (k == TRI_STEP_F0)
                    tri_s("### F: vertex fetch with a V# base 0..3 bytes past a dword\n\n");
                r = tri_fetch_group(c, k - TRI_STEP_F0);
            } else if (k < TRI_STEP_GB0) {
                if (k == TRI_STEP_S0)
                    tri_s("### S: scissors and window offset (256 x 128)\n\n");
                r = tri_scissor_case(c, k - TRI_STEP_S0);
            } else if (k < TRI_STEP_GX0) {
                if (k == TRI_STEP_GB0)
                    tri_s("### GB: guard band and vertex window offset (viewport 64,32-192,96)"
                          "\n\n");
                r = tri_gb_case(c, k - TRI_STEP_GB0);
            } else if (k < TRI_STEP_I0) {
                if (k == TRI_STEP_GX0)
                    tri_s("### GX: guard band behaviour (256 x 128 target)\n\n");
                r = tri_gx_case(c, k - TRI_STEP_GX0);
            } else if (k < TRI_STEP_RP) {
                if (k == TRI_STEP_I0)
                    tri_s("### I: index fetch against a CPU write after the submit\n\n");
                r = tri_index_case(c, k - TRI_STEP_I0);
            } else if (k == TRI_STEP_RP) {
                tri_s("### RP: the app's frame in fb 0\n");
                r = tri_rp_draw(c, fb0, 1);
                if (r == 0)
                    tri_rp_report((const uint32_t*)fb0);
            } else {
                r = tri_rp_break(c, video);
            }
            if (r < 0) {
                tri_s(r == -1 ? "TIMEOUT: no fence after 2 s - GPU hung; close the app and launch "
                                "it again\nsummary "
                              : "NOT SUBMITTED\nsummary ");
                tri_step_name(k);
                tri_s(r == -1 ? ": HUNG\n\n" : ": NOT SUBMITTED\n\n");
                if (k == TRI_STEP_RP)
                    st.rp_bad = 1;
                st.inflight = -1;
                st.next = k + 1;
                tri_state_save(&st);
                tri_flush();
                if (r == -1)
                    return -1;
                continue;
            }
            st.inflight = -1;
            st.next = k + 1;
            tri_state_save(&st);
            tri_flush();
            if (k == TRI_STEP_RP)
                tri_show(video);
        }
        tri_s("## all steps done\n");
        tri_flush();
        sceKernelClose(g_tri_fd);
        g_tri_fd = -1;
        return 0;
    }
    trace_msg("triangle: all steps done earlier; delete triangle.state to run them again\n");
    if (st.rp_bad)
        return 0;
    st.inflight = TRI_STEP_RP;
    tri_state_save(&st);
    int r = tri_rp_draw(c, fb0, 1);
    st.inflight = -1;
    if (r == -1) {
        st.rp_bad = 1;
        tri_state_save(&st);
        return -1;
    }
    tri_state_save(&st);
    if (r == 0)
        tri_show(video);
    return 0;
}
