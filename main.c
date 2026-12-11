/* Voxel game original para Dreamcast (KallistiOS). Sin material de terceros. */
#include <kos.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

KOS_INIT_FLAGS(INIT_DEFAULT);

#define WW 64
#define WH 32
#define WD 64
#define CS 16
#define NCX (WW / CS)
#define NCZ (WD / CS)
#define SEA 9
#define RDIST 26.0f      /* distancia de dibujo: bajar si va lento */
#define MAXQ 4500        /* quads maximos por cuadro */
#define NEAR 0.15f
#define FOCAL 380.0f

enum { AIR, GRASS, DIRT, STONE, SAND, WOOD, LEAVES, WATER, PLANK, COBBLE, SNOW, BRICK, COAL, GOLD, DIAMOND, NBLK };
static const uint32_t base_col[NBLK] = { 0, 0x58A838, 0x8B5A2B, 0x808080, 0xE0D08A,
    0x6B4A2A, 0x2F8A2F, 0x3060E0, 0xC09A5A, 0x6A6A6A,
    0xF0F4FF, 0xA84434, 0x808080, 0x808080, 0x808080 };
static const int hotbar[10] = { GRASS, DIRT, STONE, COBBLE, PLANK, WOOD, LEAVES, SAND, BRICK, SNOW };

static uint8_t world[WW][WH][WD];

/* ---------- ruido ---------- */
static uint32_t hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static float rnd(int x, int y, int z) { return (hash3(x, y, z) & 0xFFFF) / 65535.0f; }
static float sm(float t) { return t * t * (3.0f - 2.0f * t); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float noise2(float x, float z) {
    int xi = (int)floorf(x), zi = (int)floorf(z);
    float fx = sm(x - xi), fz = sm(z - zi);
    return lerpf(lerpf(rnd(xi, 0, zi), rnd(xi + 1, 0, zi), fx),
                 lerpf(rnd(xi, 0, zi + 1), rnd(xi + 1, 0, zi + 1), fx), fz);
}
static float noise3(float x, float y, float z) {
    int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
    float fx = sm(x - xi), fy = sm(y - yi), fz = sm(z - zi);
    float c[2];
    for (int k = 0; k < 2; k++) {
        float a = lerpf(rnd(xi, yi, zi + k), rnd(xi + 1, yi, zi + k), fx);
        float b = lerpf(rnd(xi, yi + 1, zi + k), rnd(xi + 1, yi + 1, zi + k), fx);
        c[k] = lerpf(a, b, fy);
    }
    return lerpf(c[0], c[1], fz);
}

/* ---------- mundo ---------- */
static int getb(int x, int y, int z) {
    if (y >= WH) return AIR;
    if (x < 0 || x >= WW || z < 0 || z >= WD || y < 0) return STONE;
    return world[x][y][z];
}
static int solid(int x, int y, int z) { int b = getb(x, y, z); return b != AIR && b != WATER; }

static int hmap[WW][WD];
static void gen_world(void) {
    memset(world, 0, sizeof world);
    for (int x = 0; x < WW; x++)
        for (int z = 0; z < WD; z++) {
            float n = noise2(x * 0.05f, z * 0.05f) * 0.6f + noise2(x * 0.11f + 50, z * 0.11f + 50) * 0.3f
                      + noise2(x * 0.25f + 9, z * 0.25f + 9) * 0.1f;
            int h = 6 + (int)(n * 14);
            if (h < 2) h = 2;
            if (h > WH - 8) h = WH - 8;
            hmap[x][z] = h;
            for (int y = 0; y <= h; y++) {
                int b;
                if (y == 0) b = STONE;
                else if (y < h - 3) b = STONE;
                else if (y < h) b = DIRT;
                else b = (h <= SEA + 1) ? SAND : GRASS;
                if (y >= 3 && y < h - 2 && noise3(x * 0.09f, y * 0.12f, z * 0.09f) > 0.7f) b = AIR;
                if (b == STONE && y > 0) {
                    uint32_t o = hash3(x / 2, y / 2, z / 2) % 100;
                    if (o < 4) b = COAL;
                    else if (o < 6 && y < 9) b = GOLD;
                    else if (o == 6 && y < 6) b = DIAMOND;
                }
                if (b == GRASS && h >= 16) b = SNOW;
                world[x][y][z] = (uint8_t)b;
            }
            for (int y = h + 1; y <= SEA; y++) world[x][y][z] = WATER;
        }
    for (int x = 3; x < WW - 3; x++)
        for (int z = 3; z < WD - 3; z++) {
            int h = hmap[x][z];
            if (h > SEA + 1 && world[x][h][z] == GRASS && hash3(x, 7, z) % 50 == 0) {
                for (int y = h + 1; y <= h + 4; y++) world[x][y][z] = WOOD;
                for (int dx = -2; dx <= 2; dx++)
                    for (int dz = -2; dz <= 2; dz++)
                        for (int dy = 3; dy <= 5; dy++) {
                            if (dy == 5 && (abs(dx) == 2 || abs(dz) == 2)) continue;
                            if (abs(dx) == 2 && abs(dz) == 2) continue;
                            if (world[x + dx][h + dy][z + dz] == AIR) world[x + dx][h + dy][z + dz] = LEAVES;
                        }
            }
        }
}

/* ---------- texturas 16x16 generadas (atlas 128x128) ---------- */
enum { T_GSIDE = NBLK, T_RINGS, T_WHITE };
static pvr_ptr_t atlas;
static uint16_t pix[128 * 128];
static void make_atlas(void) {
    for (int t = 0; t <= T_WHITE; t++)
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                uint32_t c = t < NBLK ? base_col[t] : 0xFFFFFF;
                float v = 0.82f + 0.3f * rnd(x, t, y);
                if (t == T_GSIDE) c = base_col[y < 3 + (int)(hash3(x, 1, 1) % 3) ? GRASS : DIRT];
                if (t == T_RINGS) {
                    int d = abs(x * 2 - 15) > abs(y * 2 - 15) ? abs(x * 2 - 15) : abs(y * 2 - 15);
                    c = (d >= 13) ? base_col[WOOD] : base_col[PLANK];
                    if (d % 6 == 1) v *= 0.7f;
                }
                if (t == WOOD && (x % 4 == 0)) v *= 0.65f;
                if (t == PLANK && (y % 4 == 3 || (x == (y / 4) * 5 + 2))) v *= 0.6f;
                if (t == COBBLE) v = 0.6f + 0.7f * rnd((x + y / 5) / 4, 9, y / 4);
                if (t == BRICK && (y % 4 == 3 || (x + (y / 4) * 4) % 8 == 0)) { c = 0xC8C0B8; v = 1; }
                if (t == LEAVES && rnd(x, 3, y) > 0.7f) v *= 0.55f;
                if (t == WATER) v = 0.95f + ((x + y * 3) % 11 == 0 ? 0.25f : 0);
                if (t >= COAL && t <= DIAMOND && rnd(x / 2, t, y / 2) > 0.72f)
                    c = t == COAL ? 0x202020 : t == GOLD ? 0xFFD830 : 0x40F0E8;
                if (t == T_WHITE) v = 1;
                int r = ((c >> 16) & 255) * v, g = ((c >> 8) & 255) * v, b = (c & 255) * v;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                pix[((t / 8) * 16 + y) * 128 + (t % 8) * 16 + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
            }
    atlas = pvr_mem_malloc(sizeof pix);
    pvr_txr_load(pix, atlas, sizeof pix);
}
static int tile_of(int b, int f) {
    if (b == GRASS) return f == 2 ? GRASS : f == 3 ? DIRT : T_GSIDE;
    if (b == WOOD && (f == 2 || f == 3)) return T_RINGS;
    return b;
}

/* ---------- mallas por chunk ---------- */
typedef struct { uint8_t x, y, z, f, t; } Quad;
typedef struct { Quad *q; int n, cap, dirty; } Chunk;
static Chunk chunks[NCX][NCZ];

static const int8_t corners[6][4][3] = {
    {{1,0,0},{1,1,0},{1,1,1},{1,0,1}}, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
    {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,0,0},{0,1,0},{1,1,0},{1,0,0}} };
static const int8_t nrm[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
static const float shade[6] = { 0.8f, 0.8f, 1.0f, 0.5f, 0.65f, 0.65f };

static void addq(Chunk *ch, int x, int y, int z, int f, int t) {
    if (ch->n == ch->cap) {
        ch->cap = ch->cap ? ch->cap * 2 : 1024;
        ch->q = (Quad *)realloc(ch->q, ch->cap * sizeof(Quad));
    }
    Quad *q = &ch->q[ch->n++];
    q->x = x; q->y = y; q->z = z; q->f = f; q->t = t;
}

static void build_chunk(int cx, int cz) {
    Chunk *ch = &chunks[cx][cz];
    ch->n = 0;
    for (int x = cx * CS; x < cx * CS + CS; x++)
        for (int z = cz * CS; z < cz * CS + CS; z++)
            for (int y = 0; y < WH; y++) {
                int b = world[x][y][z];
                if (b == AIR) continue;
                for (int f = 0; f < 6; f++) {
                    int nb = getb(x + nrm[f][0], y + nrm[f][1], z + nrm[f][2]);
                    int vis = (b == WATER) ? (nb == AIR) : (nb == AIR || nb == WATER);
                    if (vis) addq(ch, x, y, z, f, tile_of(b, f));
                }
            }
    ch->dirty = 0;
}

static void mark_dirty(int x, int z) {
    int cx = x / CS, cz = z / CS;
    chunks[cx][cz].dirty = 1;
    if (x % CS == 0 && cx > 0) chunks[cx - 1][cz].dirty = 1;
    if (x % CS == CS - 1 && cx < NCX - 1) chunks[cx + 1][cz].dirty = 1;
    if (z % CS == 0 && cz > 0) chunks[cx][cz - 1].dirty = 1;
    if (z % CS == CS - 1 && cz < NCZ - 1) chunks[cx][cz + 1].dirty = 1;
}

/* ---------- jugador ---------- */
static float px, py, pz, vx, vy, vz, yaw, pitch;
static int onground, flying, slot;

static int collide(float x, float y, float z) {
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 2; k++) {
                float ax = x + (i ? 0.3f : -0.3f), ay = y + j * 0.89f, az = z + (k ? 0.3f : -0.3f);
                if (solid((int)floorf(ax), (int)floorf(ay), (int)floorf(az))) return 1;
            }
    return 0;
}

static int raycast(float ox, float oy, float oz, float dx, float dy, float dz,
                   int *hx, int *hy, int *hz, int *bx, int *by, int *bz) {
    int lx = (int)floorf(ox), ly = (int)floorf(oy), lz = (int)floorf(oz);
    for (float t = 0.0f; t < 5.0f; t += 0.04f) {
        int ix = (int)floorf(ox + dx * t), iy = (int)floorf(oy + dy * t), iz = (int)floorf(oz + dz * t);
        if (ix == lx && iy == ly && iz == lz) continue;
        if (ix < 0 || ix >= WW || iy < 0 || iy >= WH || iz < 0 || iz >= WD) return 0;
        if (solid(ix, iy, iz)) {
            *hx = ix; *hy = iy; *hz = iz; *bx = lx; *by = ly; *bz = lz;
            return 1;
        }
        lx = ix; ly = iy; lz = iz;
    }
    return 0;
}

/* ---------- dibujo ---------- */
static void sendv(float x, float y, float z, float u, float tv, uint32_t argb, uint32_t oargb, int eol) {
    pvr_vertex_t v;
    v.flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v.x = x; v.y = y; v.z = z; v.u = u; v.v = tv;
    v.argb = argb; v.oargb = oargb;
    pvr_prim(&v, sizeof(v));
}
static void quad2d_t(float x0, float y0, float x1, float y1, float z, uint32_t argb, int t) {
    float u0 = (t % 8) / 8.0f + 0.001f, v0 = (t / 8) / 8.0f + 0.001f, u1 = u0 + 0.123f, v1 = v0 + 0.123f;
    sendv(x0, y0, z, u0, v0, argb, 0, 0);
    sendv(x1, y0, z, u1, v0, argb, 0, 0);
    sendv(x0, y1, z, u0, v1, argb, 0, 0);
    sendv(x1, y1, z, u1, v1, argb, 0, 1);
}
static void quad2d(float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    quad2d_t(x0, y0, x1, y1, z, argb, T_WHITE);
}
static float sky_r, sky_g, sky_b;

typedef struct { float x, y, z, u, v; } V3;
static int clip_near(const V3 *in, V3 *out) {
    int n = 0;
    for (int i = 0; i < 4; i++) {
        const V3 *a = &in[i], *b = &in[(i + 1) & 3];
        int ia = a->z >= NEAR, ib = b->z >= NEAR;
        if (ia) out[n++] = *a;
        if (ia != ib) {
            float t = (NEAR - a->z) / (b->z - a->z);
            out[n].x = a->x + (b->x - a->x) * t;
            out[n].y = a->y + (b->y - a->y) * t;
            out[n].z = NEAR;
            out[n].u = a->u + (b->u - a->u) * t;
            out[n].v = a->v + (b->v - a->v) * t;
            n++;
        }
    }
    return n;
}

static int draw_world(float ex, float ey, float ez, float light) {
    float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pitch), cp = cosf(pitch);
    float fw[3] = { sy * cp, sp, cy * cp }, rt[3] = { cy, 0, -sy }, up[3] = { -sy * sp, cp, -cy * sp };
    int drawn = 0;
    for (int cx = 0; cx < NCX; cx++)
        for (int cz = 0; cz < NCZ; cz++) {
            Chunk *ch = &chunks[cx][cz];
            if (ch->dirty) build_chunk(cx, cz);
            float mx = cx * CS + CS * 0.5f - ex, mz = cz * CS + CS * 0.5f - ez;
            if (mx * mx + mz * mz > (RDIST + 12) * (RDIST + 12)) continue;
            if (mx * fw[0] + mz * fw[2] < -14.0f * cp && (mx * mx + mz * mz) > 400.0f) continue;
            for (int i = 0; i < ch->n && drawn < MAXQ; i++) {
                Quad *q = &ch->q[i];
                float dx = q->x + 0.5f - ex, dz = q->z + 0.5f - ez;
                if (dx * dx + dz * dz > RDIST * RDIST) continue;
                float d;
                switch (q->f) {
                case 0: d = ex - (q->x + 1); break;
                case 1: d = q->x - ex; break;
                case 2: d = ey - (q->y + 1); break;
                case 3: d = q->y - ey; break;
                case 4: d = ez - (q->z + 1); break;
                default: d = q->z - ez; break;
                }
                if (d <= 0) continue;
                V3 cam[4], cl[8];
                for (int k = 0; k < 4; k++) {
                    float wx = q->x + corners[q->f][k][0] - ex, wy = q->y + corners[q->f][k][1] - ey,
                          wz = q->z + corners[q->f][k][2] - ez;
                    /* v hacia abajo en las caras laterales */
                    const int8_t *p = corners[q->f][k];
                    float tu = q->f < 2 ? p[2] : p[0], tv = (q->f == 2 || q->f == 3) ? p[2] : 1 - p[1];
                    cam[k].u = (q->t % 8 + 0.01f + tu * 0.98f) / 8.0f;
                    cam[k].v = (q->t / 8 + 0.01f + tv * 0.98f) / 8.0f;
                    cam[k].x = wx * rt[0] + wy * rt[1] + wz * rt[2];
                    cam[k].y = wx * up[0] + wy * up[1] + wz * up[2];
                    cam[k].z = wx * fw[0] + wy * fw[1] + wz * fw[2];
                }
                int n = clip_near(cam, cl);
                if (n < 3) continue;
                float X[8], Y[8], Z[8];
                int offl = 1, offr = 1, offt = 1, offb = 1;
                for (int k = 0; k < n; k++) {
                    float iz = 1.0f / cl[k].z;
                    X[k] = 320.0f + cl[k].x * iz * FOCAL;
                    Y[k] = 240.0f - cl[k].y * iz * FOCAL;
                    Z[k] = iz;
                    if (X[k] >= 0) offl = 0;
                    if (X[k] <= 640) offr = 0;
                    if (Y[k] >= 0) offt = 0;
                    if (Y[k] <= 480) offb = 0;
                }
                if (offl || offr || offt || offb) continue;
                float fog = (sqrtf(dx * dx + dz * dz) - RDIST * 0.55f) / (RDIST * 0.45f);
                if (fog < 0) fog = 0;
                if (fog > 1) fog = 1;
                int k0 = (int)(255 * light * shade[q->f] * (1 - fog));
                uint32_t argb = 0xFF000000u | (k0 << 16) | (k0 << 8) | k0;
                uint32_t oc = ((int)(255 * sky_r * fog) << 16) | ((int)(255 * sky_g * fog) << 8)
                              | (int)(255 * sky_b * fog);
                /* tira: 0,1,n-1,2,n-2,... */
                int order[8], m = 0, lo = 1, hi = n - 1;
                order[m++] = 0;
                while (lo <= hi) {
                    order[m++] = lo++;
                    if (lo <= hi) order[m++] = hi--;
                }
                for (int k = 0; k < m; k++) sendv(X[order[k]], Y[order[k]], Z[order[k]], cl[order[k]].u, cl[order[k]].v, argb, oc, k == m - 1);
                drawn++;
            }
        }
    return drawn;
}

static void draw_hud(void) {
    quad2d(316, 238, 324, 242, 60.0f, 0xFFFFFFFF);
    quad2d(318, 234, 322, 246, 60.0f, 0xFFFFFFFF);
    for (int i = 0; i < 10; i++) {
        float x0 = 113 + i * 42, y0 = 430;
        uint32_t border = (i == slot) ? 0xFFFFFFFF : 0xFF202020;
        quad2d(x0 - 3, y0 - 3, x0 + 35, y0 + 35, 50.0f, border);
        quad2d_t(x0, y0, x0 + 32, y0 + 32, 51.0f, 0xFFFFFFFF, hotbar[i]);
    }
}

/* ---------- main ---------- */
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pvr_init_params_t params = { { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0 },
                                 1024 * 1024 };
    pvr_init(&params);

    pvr_poly_cxt_t cxt;
    pvr_poly_hdr_t hdr;
    make_atlas();
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     128, 128, atlas, PVR_FILTER_NONE);
    cxt.gen.specular = PVR_SPECULAR_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);

    gen_world();
    for (int a = 0; a < NCX; a++)
        for (int b = 0; b < NCZ; b++) chunks[a][b].dirty = 1;

    px = WW / 2 + 0.5f; pz = WD / 2 + 0.5f;
    py = hmap[WW / 2][WD / 2] + 2.0f;
    yaw = 0; pitch = -0.2f;

    float tod = 0.2f;
    uint64_t last = timer_ms_gettime64();
    float cdown = 0;
    uint32_t prev_btn = 0;
    int prev_l = 0, prev_r = 0;

    for (;;) {
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;

        maple_device_t *cont = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = cont ? (cont_state_t *)maple_dev_status(cont) : NULL;
        float mvx = 0, mvz = 0, mvy = 0;
        int want_break = 0, want_place = 0, jump = 0;
        if (st) {
            if (st->buttons & CONT_DPAD_LEFT) yaw -= 2.4f * dt;
            if (st->buttons & CONT_DPAD_RIGHT) yaw += 2.4f * dt;
            if (st->buttons & CONT_DPAD_UP) pitch += 1.6f * dt;
            if (st->buttons & CONT_DPAD_DOWN) pitch -= 1.6f * dt;
            if (pitch > 1.5f) pitch = 1.5f;
            if (pitch < -1.5f) pitch = -1.5f;
            float jx = st->joyx / 128.0f, jy = -st->joyy / 128.0f;
            if (fabsf(jx) < 0.1f) jx = 0;
            if (fabsf(jy) < 0.1f) jy = 0;
            mvx = jx; mvz = jy;
            jump = (st->buttons & CONT_A) != 0;
            want_break = (st->buttons & CONT_X) != 0;
            want_place = (st->buttons & CONT_B) != 0;
            if ((st->buttons & CONT_Y) && !(prev_btn & CONT_Y)) flying = !flying;
            int l = st->ltrig > 128, r = st->rtrig > 128;
            if (l && !prev_l) slot = (slot + 9) % 10;
            if (r && !prev_r) slot = (slot + 1) % 10;
            prev_l = l; prev_r = r;
            prev_btn = st->buttons;
        }

        float sy = sinf(yaw), cy = cosf(yaw), cp = cosf(pitch), sp = sinf(pitch);
        int inwater = getb((int)floorf(px), (int)floorf(py + 0.5f), (int)floorf(pz)) == WATER;
        float spd = flying ? 9.0f : (inwater ? 2.5f : 4.3f);
        if (flying) {
            vx = (sy * cp * mvz + cy * mvx) * spd;
            vz = (cy * cp * mvz - sy * mvx) * spd;
            vy = sp * mvz * spd + (jump ? 6.0f : 0.0f);
        } else {
            vx = (sy * mvz + cy * mvx) * spd;
            vz = (cy * mvz - sy * mvx) * spd;
            if (inwater) { vy -= 6.0f * dt; if (vy < -2.5f) vy = -2.5f; if (jump) vy = 3.5f; }
            else { vy -= 25.0f * dt; if (jump && onground) vy = 8.0f; }
            if (vy < -40.0f) vy = -40.0f;
        }
        (void)mvy;
        /* auto-salto al chocar con un escalon de 1 bloque */
        if (!flying && onground && (vx != 0 || vz != 0)) {
            float ax = px + vx * 0.08f, az = pz + vz * 0.08f;
            if (collide(ax, py + 0.05f, az) && !collide(ax, py + 1.1f, az)) vy = 8.0f;
        }
        float nx = px + vx * dt;
        if (!collide(nx, py, pz)) px = nx;
        float nz = pz + vz * dt;
        if (!collide(px, py, nz)) pz = nz;
        float ny = py + vy * dt;
        if (!collide(px, ny, pz)) { py = ny; onground = 0; }
        else { onground = vy < 0; vy = 0; }
        if (py < -20.0f) { py = WH; vy = 0; }

        /* romper / poner */
        float ex = px, ey = py + 1.6f, ez = pz;
        float dxl = sy * cp, dyl = sp, dzl = cy * cp;
        cdown -= dt;
        if ((want_break || want_place) && cdown <= 0) {
            int hx, hy, hz, bx, by, bz;
            if (raycast(ex, ey, ez, dxl, dyl, dzl, &hx, &hy, &hz, &bx, &by, &bz)) {
                if (want_break && world[hx][hy][hz] != WATER && hy > 0) {
                    world[hx][hy][hz] = AIR;
                    mark_dirty(hx, hz);
                    cdown = 0.2f;
                } else if (want_place && bx >= 0 && bx < WW && bz >= 0 && bz < WD && by >= 0 && by < WH) {
                    int old = world[bx][by][bz];
                    world[bx][by][bz] = (uint8_t)hotbar[slot];
                    if (collide(px, py, pz)) world[bx][by][bz] = (uint8_t)old;
                    else { mark_dirty(bx, bz); cdown = 0.2f; }
                }
            }
        }

        /* dia y noche */
        tod += dt / 150.0f;
        float a = tod * 6.2831853f;
        float c = 0.5f + 0.7f * sinf(a);
        if (c < 0) c = 0;
        if (c > 1) c = 1;
        float light = 0.35f + 0.65f * c;
        sky_r = lerpf(0.02f, 0.45f, c); sky_g = lerpf(0.03f, 0.70f, c); sky_b = lerpf(0.08f, 1.0f, c);
        pvr_set_bg_color(sky_r, sky_g, sky_b);

        pvr_wait_ready();
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&hdr, sizeof(hdr));
        draw_world(ex, ey, ez, light);
        draw_hud();
        pvr_list_finish();
        pvr_scene_finish();
    }
    return 0;
}
