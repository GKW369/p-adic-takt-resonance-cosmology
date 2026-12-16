/*
* ==============================================================================
 * pTRC Framework - Discrete 1-Bit Integer Physics & AI Inference Engine
 * Copyright (c) 2026 Kurt Guido Wirminghaus. All Rights Reserved.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program (see the LICENSE file in the root directory).
 * If not, see <https://gnu.org>.
 * ============================================================================== */
     
     #define _POSIX_C_SOURCE 200809L
#include "ptrc_game_collision.h"
#include <dlfcn.h>
#include <stddef.h>
#include <string.h>

typedef unsigned int GLenum; typedef unsigned int GLuint; typedef int GLint;
typedef int GLsizei; typedef ptrdiff_t GLsizeiptr; typedef char GLchar;

typedef struct {
    void *visual; unsigned long visualid; int screen, depth, c_class;
    unsigned long red_mask, green_mask, blue_mask; int colormap_size, bits_per_rgb;
} glx_xvis_t;

typedef struct {
    int background_pixmap; unsigned long background_pixel, border_pixmap, border_pixel;
    int bit_gravity, win_gravity, backing_store; unsigned long backing_planes, backing_pixel;
    int save_under; long event_mask, do_not_propagate_mask; int override_redirect;
    unsigned long colormap, cursor;
} glx_xswa_t;

static void *gl_lib = NULL, *x11_lib = NULL, *gl_ctx = NULL;
static unsigned long gl_child_win = 0UL;
static int gl_mapped = 0;
static GLuint prog = 0, vao = 0, vbo = 0;
static uint32_t s_cnt = 0;

/* Gekreuzter holografischer Plichta-Spiegel: Modulo-24 & Primorial-210 Licht/Schatten/Kontur */
static const char *VS =
    "#version 330 core\n"
    "layout(location=0) in ivec3 pos;\n"
    "layout(location=1) in uint st;\n"
    "uniform ivec4 cam;\n"
    "out vec3 col;\n"
    "void main(){\n"
    "  int x=pos.x-960, y=pos.y-540, z=pos.z-540;\n"
    "  if(cam.y!=0){ int rx=(x*cam.x-z*cam.y)>>10, rz=(x*cam.y+z*cam.x)>>10; x=rx; z=rz; }\n"
    "  if(cam.w!=0){ int ry=(y*cam.z-z*cam.w)>>10, rz=(y*cam.w+z*cam.z)>>10; y=ry; z=rz; }\n"
    "  float wz=float(z+540);\n"
    "  float p=max(100.0, 1080.0+wz);\n"
    "  gl_Position=vec4((float(x+960)*1080.0+wz*960.0)/(p*960.0)-1.0, 1.0-(float(y+540)*1080.0+wz*540.0)/(p*540.0), clamp(wz/1200.0,-0.99,0.99), 1.0);\n"
    "  float td=clamp(1.0-wz/1150.0, 0.14, 1.0);\n"
    "  uint m=(st>>5u)&3u;\n"
    "  float h=((st&0x80u)!=0u)?0.72:1.15;\n"
    "  if(st==0xFFu){ col=vec3(0.22,0.52,0.82)*td; }\n"
    "  else if(st==0xFEu){ col=vec3(0.84,0.52,0.12)*td; }\n"
    "  else if(st>=0xF0u && st<=0xFDu){ col=vec3(0.46,0.50,0.57)*td*(0.20+0.80*float(st-0xF0u)/13.0); }\n"
    "  else if(m==0u){ col=vec3(1.0,0.04,0.68+0.20*td)*td*h; }\n"
    "  else{ col=vec3(0.24,0.68,0.98)*td*h; }\n"
    "}";

static const char *FS =
    "#version 330 core\n"
    "in vec3 col; out vec4 frag;\n"
    "void main(){ frag=vec4(col,1.0); }";

typedef struct { int16_t x, y, z; uint8_t st, pad; } gpu_vtx_t;
static gpu_vtx_t VBUF[PTRC_WIND_AGENTS * 7U + 655360U + 32U];
static int16_t SRAW[655360 * 3];
extern uint32_t ptrc_gc_copy_sphere(int16_t *out, uint32_t max_pts);

void ptrc_gpu_gl_set_visible(void *dpy, int visible) {
    static int (*pXMapWindow)(void*, unsigned long) = NULL;
    static int (*pXUnmapWindow)(void*, unsigned long) = NULL;
    static int (*pXFlush)(void*) = NULL;
    if (!dpy || !gl_child_win) return;
    if (!x11_lib) x11_lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!x11_lib) return;
    if (!pXMapWindow) *(void**)(&pXMapWindow) = dlsym(x11_lib, "XMapWindow");
    if (!pXUnmapWindow) *(void**)(&pXUnmapWindow) = dlsym(x11_lib, "XUnmapWindow");
    if (!pXFlush) *(void**)(&pXFlush) = dlsym(x11_lib, "XFlush");
    if (visible && !gl_mapped && pXMapWindow) { pXMapWindow(dpy, gl_child_win); gl_mapped = 1; }
    if (!visible && gl_mapped && pXUnmapWindow) { pXUnmapWindow(dpy, gl_child_win); gl_mapped = 0; }
    if (pXFlush) pXFlush(dpy);
}

int ptrc_gpu_gl_render(void *dpy, unsigned long parent_win, ptrc_gc_world_t *w, uint32_t width, uint32_t height, int32_t yu, int32_t yv, int32_t pu, int32_t pv, int32_t ru, int32_t rv) {
    static void *(*pglXGetProc)(const char *) = NULL;
    static int (*pglXMakeCur)(void *, unsigned long, void *) = NULL;
    static void (*pglXSwap)(void *, unsigned long) = NULL;
    static void (*pglClear)(GLenum) = NULL, (*pglEnable)(GLenum) = NULL, (*pglViewport)(GLint, GLint, GLsizei, GLsizei) = NULL;
    static void (*pglGenBuffers)(GLsizei, GLuint *) = NULL, (*pglBindBuffer)(GLenum, GLuint) = NULL, (*pglBufferData)(GLenum, GLsizeiptr, const void *, GLenum) = NULL;
    static void (*pglGenVertexArrays)(GLsizei, GLuint *) = NULL, (*pglBindVertexArray)(GLuint) = NULL, (*pglVertexAttribIPointer)(GLuint, GLint, GLenum, GLsizei, const void *) = NULL;
    static void (*pglEnableVertexAttribArray)(GLuint) = NULL, (*pglShaderSource)(GLuint, GLsizei, const GLchar *const*, const GLint *) = NULL, (*pglCompileShader)(GLuint) = NULL;
    static GLuint (*pglCreateShader)(GLenum) = NULL, (*pglCreateProgram)(void) = NULL;
    static void (*pglAttachShader)(GLuint, GLuint) = NULL, (*pglLinkProgram)(GLuint) = NULL, (*pglUseProgram)(GLuint) = NULL;
    static GLint (*pglGetUniformLocation)(GLuint, const GLchar *) = NULL;
    static void (*pglUniform4i)(GLint, GLint, GLint, GLint, GLint) = NULL, (*pglUniform1i)(GLint, GLint) = NULL, (*pglDrawArrays)(GLenum, GLint, GLsizei) = NULL;

    if (!dpy || !parent_win) return 0;
    if (!gl_lib) {
        gl_lib = dlopen("libGL.so.1", RTLD_LAZY | RTLD_LOCAL);
        x11_lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!gl_lib || !x11_lib) return 0;

        *(void **)(&pglXGetProc) = dlsym(gl_lib, "glXGetProcAddressARB");
        *(void **)(&pglXMakeCur) = dlsym(gl_lib, "glXMakeCurrent");
        *(void **)(&pglXSwap) = dlsym(gl_lib, "glXSwapBuffers");
        void **(*pglXChooseFB)(void*, int, const int*, int*) = NULL;
        glx_xvis_t *(*pglXGetVis)(void*, void*) = NULL;
        void *(*pglXNewCtx)(void*, void*, int, void*, int) = NULL;
        unsigned long (*pXCreateColormap)(void*, unsigned long, void*, int) = NULL;
        unsigned long (*pXCreateWindow)(void*, unsigned long, int, int, unsigned int, unsigned int, unsigned int, int, unsigned int, void*, unsigned long, glx_xswa_t*) = NULL;
        int (*pXMapWindow)(void*, unsigned long) = NULL;

        *(void **)(&pglXChooseFB) = dlsym(gl_lib, "glXChooseFBConfig");
        *(void **)(&pglXGetVis) = dlsym(gl_lib, "glXGetVisualFromFBConfig");
        *(void **)(&pglXNewCtx) = dlsym(gl_lib, "glXCreateNewContext");
        *(void **)(&pXCreateColormap) = dlsym(x11_lib, "XCreateColormap");
        *(void **)(&pXCreateWindow) = dlsym(x11_lib, "XCreateWindow");
        *(void **)(&pXMapWindow) = dlsym(x11_lib, "XMapWindow");

        int nfb = 0;
        const int att[] = {0x8010, 1, 0x8011, 1, 0x8012, 1, 12, 16, 5, 1, 0};
        void **fbs = (pglXChooseFB && pglXGetVis && pglXNewCtx) ? pglXChooseFB(dpy, 0, att, &nfb) : NULL;
        glx_xvis_t *vi = (fbs && nfb > 0) ? pglXGetVis(dpy, fbs[0]) : NULL;
        if (!vi || !pXCreateColormap || !pXCreateWindow) return 0;

        glx_xswa_t swa;
        memset(&swa, 0, sizeof(swa));
        swa.colormap = pXCreateColormap(dpy, parent_win, vi->visual, 0);
        swa.background_pixel = 0x010101UL;
        uint32_t sub_h = (height > 44U) ? (height - 44U) : height;
        gl_child_win = pXCreateWindow(dpy, parent_win, 0, 44, width, sub_h, 0U, vi->depth, 1U, vi->visual, (1UL << 1) | (1UL << 3) | (1UL << 13), &swa);
        if (!gl_child_win) return 0;
        if (pXMapWindow) { pXMapWindow(dpy, gl_child_win); gl_mapped = 1; }

        gl_ctx = pglXNewCtx(dpy, fbs[0], 0x8014, NULL, 1);
        if (!gl_ctx || !pglXMakeCur(dpy, gl_child_win, gl_ctx)) { gl_ctx = NULL; return 0; }

        *(void **)(&pglClear) = pglXGetProc("glClear");
        *(void **)(&pglEnable) = pglXGetProc("glEnable");
        *(void **)(&pglViewport) = pglXGetProc("glViewport");
        *(void **)(&pglGenBuffers) = pglXGetProc("glGenBuffers");
        *(void **)(&pglBindBuffer) = pglXGetProc("glBindBuffer");
        *(void **)(&pglBufferData) = pglXGetProc("glBufferData");
        *(void **)(&pglGenVertexArrays) = pglXGetProc("glGenVertexArrays");
        *(void **)(&pglBindVertexArray) = pglXGetProc("glBindVertexArray");
        *(void **)(&pglVertexAttribIPointer) = pglXGetProc("glVertexAttribIPointer");
        *(void **)(&pglEnableVertexAttribArray) = pglXGetProc("glEnableVertexAttribArray");
        *(void **)(&pglCreateShader) = pglXGetProc("glCreateShader");
        *(void **)(&pglShaderSource) = pglXGetProc("glShaderSource");
        *(void **)(&pglCompileShader) = pglXGetProc("glCompileShader");
        *(void **)(&pglCreateProgram) = pglXGetProc("glCreateProgram");
        *(void **)(&pglAttachShader) = pglXGetProc("glAttachShader");
        *(void **)(&pglLinkProgram) = pglXGetProc("glLinkProgram");
        *(void **)(&pglUseProgram) = pglXGetProc("glUseProgram");
        *(void **)(&pglGetUniformLocation) = pglXGetProc("glGetUniformLocation");
        *(void **)(&pglUniform4i) = pglXGetProc("glUniform4i");
        *(void **)(&pglUniform1i) = pglXGetProc("glUniform1i");
        *(void **)(&pglDrawArrays) = pglXGetProc("glDrawArrays");

        GLuint vs = pglCreateShader(0x8B31), fs = pglCreateShader(0x8B30);
        pglShaderSource(vs, 1, &VS, NULL); pglCompileShader(vs);
        pglShaderSource(fs, 1, &FS, NULL); pglCompileShader(fs);
        prog = pglCreateProgram(); pglAttachShader(prog, vs); pglAttachShader(prog, fs); pglLinkProgram(prog);
        pglGenVertexArrays(1, &vao); pglBindVertexArray(vao);
        pglGenBuffers(1, &vbo); pglBindBuffer(0x8892, vbo);
        pglEnableVertexAttribArray(0); pglVertexAttribIPointer(0, 3, 0x1402, 8, (void *)0);
        pglEnableVertexAttribArray(1); pglVertexAttribIPointer(1, 1, 0x1401, 8, (void *)6);
        pglEnable(0x0B71);
        s_cnt = ptrc_gc_copy_sphere(SRAW, 262144U);
    }
    if (!gl_ctx || !gl_child_win) return 0;
    ptrc_gpu_gl_set_visible(dpy, 1);

    uint32_t sub_h = (height > 44U) ? (height - 44U) : height;
    pglXMakeCur(dpy, gl_child_win, gl_ctx);
    pglViewport(0, 0, (GLsizei)width, (GLsizei)sub_h);
    pglClear(0x4100);
    pglUseProgram(prog);
    pglUniform4i(pglGetUniformLocation(prog, "cam"), yu, yv, pu, pv);
    pglUniform1i(pglGetUniformLocation(prog, "takt"), (GLint)(w->sim.takt_counter % 24ULL));

    /* Exaktes 1-6-3-3 Kuboktaeder-Gitter: 1 Zentrum + 6 Aequator + 3 Oben + 3 Unten */
    static const int8_t H12[12][3] = {
        {1,0,0},{-1,0,0},{0,-1,0},{0,1,0},{0,0,1},{0,0,-1},
        {1,0,0},{-1,0,0},{0,-1,0},{0,1,0},{0,0,1},{0,0,-1}
    };
    static const int16_t BOX_E[24][3] = {
        {1,1,1},{1919,1,1},{1,1079,1},{1919,1079,1},{1,1,1079},{1919,1,1079},{1,1079,1079},{1919,1079,1079},
        {1,1,1},{1,1079,1},{1919,1,1},{1919,1079,1},{1,1,1079},{1,1079,1079},{1919,1,1079},{1919,1079,1079},
        {1,1,1},{1,1,1079},{1919,1,1},{1919,1,1079},{1,1079,1},{1,1079,1079},{1919,1079,1},{1919,1079,1079}
    };
    uint32_t vn = 0U;
    for (uint32_t e = 0U; e < 24U; e++) {
        VBUF[vn++] = (gpu_vtx_t){BOX_E[e][0], BOX_E[e][1], BOX_E[e][2], 0xFFU, 0U};
    }
    int32_t bx = (-yv * pu) >> 10, by = -pv, bz = (-yu * pu) >> 10;
    uint32_t p_start = vn;
    for (uint32_t a = 0U; a < PTRC_WIND_AGENTS; a++) {
        if (w->sim.agents[a].impulse) {
            int16_t cx = w->sim.agents[a].x, cy = w->sim.agents[a].y, cz = w->sim.agents[a].z;
            int32_t ox = (int32_t)cx - 640, oy = (int32_t)cy - 540, oz = (int32_t)cz - 540;
            int32_t dd = (ox * bx + oy * by + oz * bz) >> 10;
            if (dd < -20) {
                int32_t px = ox - ((dd * bx) >> 10), py = oy - ((dd * by) >> 10), pz = oz - ((dd * bz) >> 10);
                if (px * px + py * py + pz * pz < 42000) continue;
            }
            uint8_t sb = (uint8_t)(w->sim.agents[a].state_byte & 0x7FU);
            VBUF[vn++] = (gpu_vtx_t){cx, cy, cz, sb, 0U};
            uint32_t sh = (dd > 240) ? 6U : ((dd > -60) ? 3U : 0U);
            for (uint32_t k = 0U; k < sh; k++) VBUF[vn++] = (gpu_vtx_t){(int16_t)(cx+H12[k][0]), (int16_t)(cy+H12[k][1]), (int16_t)(cz+H12[k][2]), (uint8_t)(sb|0x80U), 0U};
        }
    }
    static uint32_t cached_sph = 0U;
    if (cached_sph == 0U) {
        for (int32_t dz = -215; dz <= 215; dz += 1) {
            for (int32_t dy = -215; dy <= 215; dy += 1) {
                int32_t yz2 = dz * dz + dy * dy;
                if (yz2 > 46225) continue;
                for (int32_t dx = -215; dx <= 215; dx += 1) {
                    int32_t q = yz2 + dx * dx;
                    if (q > 46225 || q < 45796 || cached_sph >= 655350U) continue;
                    SRAW[cached_sph * 3U + 0U] = (int16_t)dx;
                    SRAW[cached_sph * 3U + 1U] = (int16_t)dy;
                    SRAW[cached_sph * 3U + 2U] = (int16_t)dz;
                    cached_sph++;
                }
            }
        }
    }
    (void)s_cnt; (void)ru; (void)rv;
    static const uint8_t GKW[6][7] = {
        {0x1E,0x21,0x20,0x27,0x21,0x21,0x1E}, {0x22,0x24,0x28,0x30,0x28,0x24,0x22},
        {0x22,0x22,0x22,0x2A,0x2A,0x36,0x22}, {0x1E,0x21,0x01,0x0E,0x01,0x21,0x1E},
        {0x1E,0x20,0x20,0x3E,0x21,0x21,0x1E}, {0x1E,0x21,0x21,0x1F,0x01,0x01,0x1E}
    };
    /* Langsamer, majestätischer Lauf von RECHTS (+190) nach LINKS (-190): G taucht rechts auf! */
    (void)ru; (void)rv;
    int32_t su, sv;
    static const int16_t Q64[65] = {1024,1024,1023,1021,1019,1016,1013,1009,1004,999,993,987,980,972,964,955,946,936,926,915,903,891,878,865,851,837,822,807,792,775,759,742,724,706,688,669,650,630,610,590,569,548,526,505,483,460,438,415,392,369,345,321,297,273,249,224,200,175,150,125,100,75,50,25,0};
    uint32_t fine = (uint32_t)((2048ULL - (w->sim.takt_counter & 2047ULL)) & 2047ULL);
    uint32_t a0 = fine >> 3U, a1 = (a0 + 1U) & 255U;
    int32_t frac = (int32_t)(fine & 7U);
    uint32_t q0 = a0 >> 6U, i0 = a0 & 63U, q1 = a1 >> 6U, i1 = a1 & 63U;
    int32_t c0 = Q64[i0], s0 = Q64[64U - i0], c1 = Q64[i1], s1 = Q64[64U - i1];
    int32_t u0 = (q0==0U)?c0:(q0==1U)?-s0:(q0==2U)?-c0:s0, v0 = (q0==0U)?s0:(q0==1U)?c0:(q0==2U)?-s0:-c0;
    int32_t u1 = (q1==0U)?c1:(q1==1U)?-s1:(q1==2U)?-c1:s1, v1 = (q1==0U)?s1:(q1==1U)?c1:(q1==2U)?-s1:-c1;
    su = u0 + (((u1 - u0) * frac) >> 3);
    sv = v0 + (((v1 - v0) * frac) >> 3);
    for (uint32_t s = 0U; s < cached_sph; s++) {
        int32_t dx = SRAW[s * 3U], dy = SRAW[s * 3U + 1U], dz = SRAW[s * 3U + 2U];
        if ((dx * bx + dy * by + dz * bz) < -8192) continue;
        int32_t lit = 7 + ((-dx * 165 - dy * 145 - dz * 205) >> 13);
        if (lit < 1) lit = 1; else if (lit > 13) lit = 13;
        uint8_t st = (uint8_t)(0xF0U + (uint8_t)lit);
        int32_t rx = (dx * su + dz * sv) >> 10, rz = (-dx * sv + dz * su) >> 10;
        int32_t rx2 = rx * rx; int32_t arc_x = (rx * (4622500 - 31 * rx2)) / (4622500 - 64 * rx2);
        int32_t tx = arc_x + 126;
        if (rz < 0 && dy >= -21 && dy < 21 && tx >= 0 && tx < 252) {
            int32_t ux = tx / 6, row = (dy + 21) / 6, ch = ux / 7, col = ux % 7;
            if (ch >= 0 && ch < 6 && col < 6 && (GKW[ch][row] & (1U << (5 - col)))) st = 0xFEU;
        }
        VBUF[vn++] = (gpu_vtx_t){(int16_t)(640 + dx), (int16_t)(540 + dy), (int16_t)(540 + dz), st, 0U};
    }
    pglBindVertexArray(vao);
    pglBindBuffer(0x8892, vbo);
    pglBufferData(0x8892, (GLsizeiptr)(vn * sizeof(gpu_vtx_t)), VBUF, 0x88E0);
    pglDrawArrays(0x0001, 0, 24);
    pglDrawArrays(0x0000, (GLint)p_start, (GLsizei)(vn - p_start));
    pglXSwap(dpy, gl_child_win);
    return 1;
}
