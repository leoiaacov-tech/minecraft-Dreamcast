/* VOXEL DREAMCAST v2 - juego de bloques original (KallistiOS). Sin material de terceros.
   2 jugadores en pantalla dividida, oclusion ambiental suave, agua/cristal/hojas translucidos,
   nubes, sol, luna, estrellas, atardeceres, biomas (pradera, desierto, nieve), cuevas y minerales. */
#include <kos.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

KOS_INIT_FLAGS(INIT_DEFAULT);

#define WW 96
#define WH 40
#define WD 96
#define CS 16
#define NCX (WW / CS)
#define NCZ (WD / CS)
#define SEA 12
#define NEAR 0.12f
#define FOCAL 380.0f

enum { AIR, GRASS, DIRT, STONE, SAND, WOOD, LEAVES, WATER, PLANK, COBBLE, SNOW, BRICK,
       COAL, GOLD, DIAMOND, GLASS, CACTUS, BASALT, NBLK };
enum { T_GSIDE = NBLK, T_RINGS, T_WHITE };
static const int hotbar[10] = { DIRT, STONE, COBBLE, PLANK, WOOD, BRICK, GLASS, SAND, LEAVES, SNOW };

static uint8_t world[WW][WH][WD];
static int hmap[WW][WD];

/* ---------- ruido ---------- */
static uint32_t hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static float rnd(int x, int y, int z) { return (hash3(x, y, z) & 0xFFFF) / 65535.0f; }
static float sm(float t) { return t * t * (3.0f - 2.0f * t); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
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
static int opq(int b) { return b != AIR && b != WATER && b != LEAVES && b != GLASS; }

static void loading(float f);

static void gen_world(void) {
    memset(world, 0, sizeof world);
    for (int x = 0; x < WW; x++) {
        if ((x & 7) == 0) loading(0.35f * x / WW);
        for (int z = 0; z < WD; z++) {
            float n = noise2(x * 0.04f, z * 0.04f) * 0.55f + noise2(x * 0.09f + 50, z * 0.09f + 50) * 0.30f
                      + noise2(x * 0.22f + 9, z * 0.22f + 9) * 0.15f;
            float mt = noise2(x * 0.025f + 200, z * 0.025f + 200);
            if (mt > 0.55f) n += (mt - 0.55f) * 1.7f;
            int h = 7 + (int)(n * 16);
            if (h < 2) h = 2;
            if (h > WH - 8) h = WH - 8;
            hmap[x][z] = h;
            int desert = noise2(x * 0.03f + 500, z * 0.03f + 500) > 0.66f && h <= SEA + 7;
            for (int y = 0; y <= h; y++) {
                int b;
                if (y == 0) b = BASALT;
                else if (y < h - 3) b = STONE;
                else if (y < h) b = (desert || h <= SEA + 1) ? SAND : DIRT;
                else b = (desert || h <= SEA + 1) ? SAND : (h >= 24 ? SNOW : GRASS);
                if (y >= 3 && y < h - 2 && noise3(x * 0.09f, y * 0.12f, z * 0.09f) > 0.72f) b = AIR;
                if (b == STONE) {
                    uint32_t o = hash3(x / 2, y / 2, z / 2) % 100;
                    if (o < 4) b = COAL;
                    else if (o < 6 && y < 10) b = GOLD;
                    else if (o == 6 && y < 7) b = DIAMOND;
                }
                world[x][y][z] = (uint8_t)b;
            }
            for (int y = h + 1; y <= SEA; y++) world[x][y][z] = WATER;
        }
    }
    for (int x = 3; x < WW - 3; x++)
        for (int z = 3; z < WD - 3; z++) {
            int h = hmap[x][z];
            if (h <= SEA + 1) continue;
            int b = world[x][h][z];
            uint32_t r = hash3(x, 7, z) % 60;
            if (b == GRASS && r == 0) {
                int th = 4 + (int)(hash3(x, 8, z) & 1);
                for (int y = h + 1; y <= h + th; y++) world[x][y][z] = WOOD;
                for (int dy = th - 2; dy <= th + 1; dy++) {
                    int rad = dy >= th ? 1 : 2;
                    for (int dx = -rad; dx <= rad; dx++)
                        for (int dz = -rad; dz <= rad; dz++) {
                            if (rad == 2 && abs(dx) == 2 && abs(dz) == 2) continue;
                            if (world[x + dx][h + dy][z + dz] == AIR) world[x + dx][h + dy][z + dz] = LEAVES;
                        }
                }
            } else if (b == SNOW && r == 0) {
                int th = 5;
                for (int y = h + 1; y <= h + th; y++) world[x][y][z] = WOOD;
                for (int dy = 2; dy <= th + 2; dy++) {
                    int rad = (th + 3 - dy) / 2;
                    if (rad > 2) rad = 2;
                    for (int dx = -rad; dx <= rad; dx++)
                        for (int dz = -rad; dz <= rad; dz++) {
                            if (rad == 2 && abs(dx) == 2 && abs(dz) == 2) continue;
                            if (world[x + dx][h + dy][z + dz] == AIR) world[x + dx][h + dy][z + dz] = LEAVES;
                        }
                }
            } else if (b == SAND && hash3(x, 9, z) % 70 == 0) {
                int ch = 2 + (int)(hash3(x, 10, z) & 1);
                for (int y = h + 1; y <= h + ch; y++) world[x][y][z] = CACTUS;
            }
        }
}

/* ---------- texturas 16x16 generadas (3 atlas 128x128) ---------- */
static pvr_ptr_t tex565, tex1555, tex4444;
static uint16_t p565[128 * 128] __attribute__((aligned(32)));
static uint16_t p1555[128 * 128] __attribute__((aligned(32)));
static uint16_t p4444[128 * 128] __attribute__((aligned(32)));

static int clampi(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static void tile_px(int t, int x, int y, int *R, int *G, int *B, int *A) {
    float n = rnd(x, t, y), n2 = rnd(x / 2, t + 40, y / 2);
    uint32_t c = 0x808080;
    float v = 0.9f + 0.2f * n;
    *A = 255;
    switch (t) {
    case GRASS: c = 0x5CA83A; v = 0.82f + 0.3f * n; if (n2 > 0.7f) c = 0x6DBB45; break;
    case T_GSIDE: {
        int gh = 3 + (int)(hash3(x, 1, 1) % 3);
        if (y < gh) { c = 0x5CA83A; v = 0.8f + 0.3f * n; }
        else { c = 0x8B5A2B; v = 0.75f + 0.4f * n; if (n2 > 0.75f) v *= 0.7f; }
    } break;
    case DIRT: c = 0x8B5A2B; v = 0.75f + 0.4f * n; if (n2 > 0.72f) v *= 0.7f; else if (n2 < 0.15f) c = 0x9A6B3A; break;
    case STONE: c = 0x8A8A8A; v = 0.82f + 0.28f * n; if (n2 > 0.8f) v *= 0.82f; break;
    case SAND: c = 0xE2D394; v = 0.9f + 0.15f * n; break;
    case WOOD: c = 0x6B4A2A; v = 0.8f + 0.3f * n; if (x % 4 == 0 || (x % 4 == 1 && n > 0.6f)) v *= 0.65f; break;
    case T_RINGS: {
        int d = abs(x * 2 - 15) > abs(y * 2 - 15) ? abs(x * 2 - 15) : abs(y * 2 - 15);
        c = (d >= 13) ? 0x6B4A2A : 0xC09A5A;
        v = 0.9f + 0.2f * n;
        if (d % 6 == 1) v *= 0.7f;
    } break;
    case LEAVES: c = 0x2F8A2F; v = 0.7f + 0.5f * n; if (n2 > 0.7f) c = 0x3FA03A;
        if (n > 0.84f) { *A = 0; c = 0x1E5A1E; } break;
    case WATER: c = 0x2F62E0; v = 0.95f + (((x + y * 3) % 11 == 0) ? 0.2f : 0.0f) + (((x * 2 + y) % 13 == 0) ? 0.1f : 0.0f); break;
    case PLANK: c = 0xC09A5A; v = 0.9f + 0.2f * n; if (y % 4 == 3) v *= 0.62f; if (x == ((y / 4) * 5 + 2) % 16) v *= 0.75f; break;
    case COBBLE: {
        int cx = (x + (y / 5) * 2) / 5;
        v = 0.55f + 0.7f * rnd(cx, 9, y / 5);
        c = 0x777777;
        if (y % 5 == 4 || (x + (y / 5) * 2) % 5 == 4) v *= 0.6f;
    } break;
    case SNOW: c = 0xF2F6FF; v = 0.93f + 0.1f * n; if (n2 > 0.8f) c = 0xD8E6FF; break;
    case BRICK: c = 0xA84434; v = 0.85f + 0.25f * n;
        if (y % 4 == 3 || ((x + ((y / 4) & 1) * 4) % 8) == 0) { c = 0xC8C0B8; v = 0.9f + 0.1f * n; } break;
    case COAL: case GOLD: case DIAMOND:
        c = 0x8A8A8A; v = 0.82f + 0.28f * n;
        if (rnd(x / 2, t, y / 2) > 0.68f) { c = t == COAL ? 0x222222 : t == GOLD ? 0xFFD830 : 0x40F0E8; v = 1.0f + 0.2f * n; }
        break;
    case GLASS:
        if (x == 0 || y == 0 || x == 15 || y == 15) { c = 0xD8F4FF; v = 1; }
        else if ((x + y == 10 || x + y == 11) && x > 3 && x < 9) { c = 0xFFFFFF; v = 1; }
        else { c = 0xBFE8FF; v = 1; *A = 0; }
        break;
    case CACTUS: c = 0x2E7D32; v = 0.8f + 0.3f * n; if (x % 4 == 0) v *= 0.7f; if (rnd(x, 5, y) > 0.9f) { c = 0xD8E8B0; v = 1; } break;
    case BASALT: c = 0x3A3440; v = 0.7f + 0.5f * n; break;
    case T_WHITE: c = 0xFFFFFF; v = 1; break;
    default: break;
    }
    *R = clampi((int)(((c >> 16) & 255) * v));
    *G = clampi((int)(((c >> 8) & 255) * v));
    *B = clampi((int)((c & 255) * v));
}

static void make_atlas(void) {
    for (int t = 0; t <= T_WHITE; t++)
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                int r, g, b, a;
                tile_px(t, x, y, &r, &g, &b, &a);
                int i = ((t / 8) * 16 + y) * 128 + (t % 8) * 16 + x;
                p565[i] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
                p1555[i] = (a >= 128 ? 0x8000 : 0) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
                p4444[i] = ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
            }
    tex565 = pvr_mem_malloc(sizeof p565);   pvr_txr_load(p565, tex565, sizeof p565);
    tex1555 = pvr_mem_malloc(sizeof p1555); pvr_txr_load(p1555, tex1555, sizeof p1555);
    tex4444 = pvr_mem_malloc(sizeof p4444); pvr_txr_load(p4444, tex4444, sizeof p4444);
}
static int tile_of(int b, int f) {
    if (b == GRASS) return f == 2 ? GRASS : f == 3 ? DIRT : T_GSIDE;
    if (b == WOOD && (f == 2 || f == 3)) return T_RINGS;
    return b;
}

/* ---------- mallas por chunk (3 pasadas: opaco, recorte, translucido) ---------- */
typedef struct { uint8_t x, y, z, f, t, ao; } Quad;
typedef struct { Quad *q[3]; int n[3], cap[3], dirty; } Chunk;
static Chunk chunks[NCX][NCZ];

static const int8_t corners[6][4][3] = {
    {{1,0,0},{1,1,0},{1,1,1},{1,0,1}}, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}},
    {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}},
    {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, {{0,0,0},{0,1,0},{1,1,0},{1,0,0}} };
static const int8_t nrm[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
static const float shade[6] = { 0.82f, 0.82f, 1.0f, 0.5f, 0.66f, 0.66f };
static const float aotab[4] = { 0.50f, 0.68f, 0.85f, 1.0f };

static void addq(Chunk *ch, int p, int x, int y, int z, int f, int t, int ao) {
    if (ch->n[p] == ch->cap[p]) {
        ch->cap[p] = ch->cap[p] ? ch->cap[p] * 2 : 512;
        ch->q[p] = (Quad *)realloc(ch->q[p], ch->cap[p] * sizeof(Quad));
    }
    Quad *q = &ch->q[p][ch->n[p]++];
    q->x = x; q->y = y; q->z = z; q->f = f; q->t = t; q->ao = ao;
}

static int calc_ao(int x, int y, int z, int f) {
    int r = 0, na = f >> 1, t1 = (na + 1) % 3, t2 = (na + 2) % 3;
    for (int k = 0; k < 4; k++) {
        const int8_t *p = corners[f][k];
        int s1 = p[t1] ? 1 : -1, s2 = p[t2] ? 1 : -1;
        int base[3] = { x + nrm[f][0], y + nrm[f][1], z + nrm[f][2] };
        int a[3] = { base[0], base[1], base[2] }, b[3] = { base[0], base[1], base[2] }, c[3] = { base[0], base[1], base[2] };
        a[t1] += s1; b[t2] += s2; c[t1] += s1; c[t2] += s2;
        int sa = solid(a[0], a[1], a[2]), sb = solid(b[0], b[1], b[2]), sc = solid(c[0], c[1], c[2]);
        int ao = (sa && sb) ? 0 : 3 - (sa + sb + sc);
        r |= ao << (2 * k);
    }
    return r;
}

static void build_chunk(int cx, int cz) {
    Chunk *ch = &chunks[cx][cz];
    ch->n[0] = ch->n[1] = ch->n[2] = 0;
    for (int x = cx * CS; x < cx * CS + CS; x++)
        for (int z = cz * CS; z < cz * CS + CS; z++)
            for (int y = 0; y < WH; y++) {
                int b = world[x][y][z];
                if (b == AIR) continue;
                int pass = b == WATER ? 2 : (b == LEAVES || b == GLASS) ? 1 : 0;
                for (int f = 0; f < 6; f++) {
                    int nb = getb(x + nrm[f][0], y + nrm[f][1], z + nrm[f][2]);
                    int vis;
                    if (pass == 0) vis = !opq(nb);
                    else if (b == LEAVES) vis = (nb == AIR || nb == WATER || nb == GLASS);
                    else if (b == GLASS) vis = (nb == AIR || nb == WATER || nb == LEAVES);
                    else vis = (nb == AIR || nb == LEAVES || nb == GLASS);
                    if (vis) addq(ch, pass, x, y, z, f, tile_of(b, f), pass == 0 ? calc_ao(x, y, z, f) : 0xFF);
                }
            }
    ch->dirty = 0;
}
static void mark_dirty(int x, int z) {
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            int nx = x + dx, nz = z + dz;
            if (nx < 0 || nx >= WW || nz < 0 || nz >= WD) continue;
            chunks[nx / CS][nz / CS].dirty = 1;
        }
}

/* ---------- jugadores ---------- */
typedef struct {
    float x, y, z, vx, vy, vz, yaw, pitch, cdown;
    int onground, flying, slot, active, hit, hx, hy, hz, bx, by, bz, prev_l, prev_r;
    uint32_t prev_btn;
} Player;
static Player pl[2];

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

static void update_player(Player *p, cont_state_t *st, float dt, const Player *other) {
    float mvx = 0, mvz = 0;
    int want_break = 0, want_place = 0, jump = 0;
    if (st) {
        if (st->buttons & CONT_DPAD_LEFT) p->yaw -= 2.4f * dt;
        if (st->buttons & CONT_DPAD_RIGHT) p->yaw += 2.4f * dt;
        if (st->buttons & CONT_DPAD_UP) p->pitch += 1.6f * dt;
        if (st->buttons & CONT_DPAD_DOWN) p->pitch -= 1.6f * dt;
        p->pitch = clampf(p->pitch, -1.5f, 1.5f);
        float jx = st->joyx / 128.0f, jy = -st->joyy / 128.0f;
        if (fabsf(jx) < 0.1f) jx = 0;
        if (fabsf(jy) < 0.1f) jy = 0;
        mvx = jx; mvz = jy;
        jump = (st->buttons & CONT_A) != 0;
        want_break = (st->buttons & CONT_X) != 0;
        want_place = (st->buttons & CONT_B) != 0;
        if ((st->buttons & CONT_Y) && !(p->prev_btn & CONT_Y)) p->flying = !p->flying;
        int l = st->ltrig > 128, r = st->rtrig > 128;
        if (l && !p->prev_l) p->slot = (p->slot + 9) % 10;
        if (r && !p->prev_r) p->slot = (p->slot + 1) % 10;
        p->prev_l = l; p->prev_r = r;
        p->prev_btn = st->buttons;
    }
    float sy = sinf(p->yaw), cy = cosf(p->yaw), cp = cosf(p->pitch), sp = sinf(p->pitch);
    int inwater = getb((int)floorf(p->x), (int)floorf(p->y + 0.5f), (int)floorf(p->z)) == WATER;
    float spd = p->flying ? 9.0f : (inwater ? 2.5f : 4.3f);
    if (p->flying) {
        p->vx = (sy * cp * mvz + cy * mvx) * spd;
        p->vz = (cy * cp * mvz - sy * mvx) * spd;
        p->vy = sp * mvz * spd + (jump ? 6.0f : 0.0f);
    } else {
        p->vx = (sy * mvz + cy * mvx) * spd;
        p->vz = (cy * mvz - sy * mvx) * spd;
        if (inwater) { p->vy -= 6.0f * dt; if (p->vy < -2.5f) p->vy = -2.5f; if (jump) p->vy = 3.5f; }
        else { p->vy -= 25.0f * dt; if (jump && p->onground) p->vy = 8.0f; }
        if (p->vy < -40.0f) p->vy = -40.0f;
    }
    if (!p->flying && p->onground && (p->vx != 0 || p->vz != 0)) {
        float ax = p->x + p->vx * 0.08f, az = p->z + p->vz * 0.08f;
        if (collide(ax, p->y + 0.05f, az) && !collide(ax, p->y + 1.1f, az)) p->vy = 8.0f;
    }
    float nx = p->x + p->vx * dt;
    if (!collide(nx, p->y, p->z)) p->x = nx;
    float nz = p->z + p->vz * dt;
    if (!collide(p->x, p->y, nz)) p->z = nz;
    float ny = p->y + p->vy * dt;
    if (!collide(p->x, ny, p->z)) { p->y = ny; p->onground = 0; }
    else { p->onground = p->vy < 0; p->vy = 0; }
    if (p->y < -20.0f) { p->y = WH; p->vy = 0; }

    float ex = p->x, ey = p->y + 1.6f, ez = p->z;
    p->hit = raycast(ex, ey, ez, sy * cp, sp, cy * cp, &p->hx, &p->hy, &p->hz, &p->bx, &p->by, &p->bz);
    p->cdown -= dt;
    if (p->hit && (want_break || want_place) && p->cdown <= 0) {
        if (want_break && world[p->hx][p->hy][p->hz] != WATER && p->hy > 0) {
            world[p->hx][p->hy][p->hz] = AIR;
            mark_dirty(p->hx, p->hz);
            p->cdown = 0.2f;
        } else if (want_place && p->bx >= 0 && p->bx < WW && p->bz >= 0 && p->bz < WD && p->by >= 0 && p->by < WH) {
            int old = world[p->bx][p->by][p->bz];
            world[p->bx][p->by][p->bz] = (uint8_t)hotbar[p->slot];
            if (collide(p->x, p->y, p->z) || (other && other->active && collide(other->x, other->y, other->z)))
                world[p->bx][p->by][p->bz] = (uint8_t)old;
            else { mark_dirty(p->bx, p->bz); p->cdown = 0.2f; }
        }
    }
}

/* ---------- dibujo basico ---------- */
static pvr_poly_hdr_t hdr_op, hdr_pt, hdr_tr;

static void sendv(float x, float y, float z, float u, float tv, uint32_t argb, uint32_t oargb, int eol) {
    pvr_vertex_t v;
    v.flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v.x = x; v.y = y; v.z = z; v.u = u; v.v = tv;
    v.argb = argb; v.oargb = oargb;
    pvr_prim(&v, sizeof(v));
}
static void quad2d_g(float x0, float y0, float x1, float y1, float z, uint32_t top, uint32_t bot, int t) {
    float u0 = (t % 8) / 8.0f + 0.01f, v0 = (t / 8) / 8.0f + 0.01f, u1 = u0 + 0.1f, v1 = v0 + 0.1f;
    sendv(x0, y0, z, u0, v0, top, 0, 0);
    sendv(x1, y0, z, u1, v0, top, 0, 0);
    sendv(x0, y1, z, u0, v1, bot, 0, 0);
    sendv(x1, y1, z, u1, v1, bot, 0, 1);
}
static void quad2d(float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    quad2d_g(x0, y0, x1, y1, z, argb, argb, T_WHITE);
}
static uint32_t pack(float r, float g, float b) {
    return 0xFF000000u | ((int)(clampf(r, 0, 1) * 255) << 16) | ((int)(clampf(g, 0, 1) * 255) << 8) | (int)(clampf(b, 0, 1) * 255);
}
static void loading(float f) {
    pvr_set_bg_color(0.04f, 0.05f, 0.09f);
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_op, sizeof(hdr_op));
    quad2d(116, 216, 524, 264, 10.0f, 0xFF303030);
    quad2d(122, 222, 122 + 396 * f, 258, 11.0f, 0xFF58C038);
    pvr_list_finish();
    pvr_scene_finish();
}

/* ---------- vista (camara + viewport) ---------- */
typedef struct {
    int x0, y0, w, h;
    float cx, cy, tx, ty, cp, pitch;
    float ex, ey, ez, rt[3], up[3], fw[3];
    float fogd, fr, fg, fb, tr, tg, tb;
    int uw;
    const Player *pl;
} View;

/* estado global de cielo/luz */
static float g_lr, g_lg, g_lb, g_hr, g_hg, g_hb, g_zr, g_zg, g_zb, g_c, g_sa, g_ca, g_cloud;
static float stars[40][3];

static void setup_view(View *v, const Player *p, int x0, int y0, int w, int h, float fogd) {
    v->x0 = x0; v->y0 = y0; v->w = w; v->h = h;
    v->cx = x0 + w * 0.5f; v->cy = y0 + h * 0.5f;
    v->tx = (w * 0.5f) / FOCAL; v->ty = (h * 0.5f) / FOCAL;
    v->ex = p->x; v->ey = p->y + 1.6f; v->ez = p->z;
    float sy = sinf(p->yaw), cyw = cosf(p->yaw), sp = sinf(p->pitch), cp = cosf(p->pitch);
    v->fw[0] = sy * cp; v->fw[1] = sp; v->fw[2] = cyw * cp;
    v->rt[0] = cyw; v->rt[1] = 0; v->rt[2] = -sy;
    v->up[0] = -sy * sp; v->up[1] = cp; v->up[2] = -cyw * sp;
    v->cp = cp; v->pitch = p->pitch; v->pl = p;
    v->uw = getb((int)floorf(v->ex), (int)floorf(v->ey), (int)floorf(v->ez)) == WATER;
    if (v->uw) {
        v->fogd = 14.0f; v->fr = 0.08f; v->fg = 0.22f; v->fb = 0.5f; v->tr = 0.6f; v->tg = 0.8f; v->tb = 1.0f;
    } else {
        v->fogd = fogd; v->fr = g_hr; v->fg = g_hg; v->fb = g_hb; v->tr = v->tg = v->tb = 1.0f;
    }
}

typedef struct { float x, y, z, u, v, k; } V3;
static int clip_plane(const V3 *in, int n, V3 *out, float a, float b, float c, float d) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const V3 *p = &in[i], *q = &in[(i + 1) % n];
        float dp = a * p->x + b * p->y + c * p->z + d, dq = a * q->x + b * q->y + c * q->z + d;
        if (dp >= 0) out[m++] = *p;
        if ((dp >= 0) != (dq >= 0)) {
            float t = dp / (dp - dq);
            V3 *o = &out[m++];
            o->x = p->x + (q->x - p->x) * t; o->y = p->y + (q->y - p->y) * t; o->z = p->z + (q->z - p->z) * t;
            o->u = p->u + (q->u - p->u) * t; o->v = p->v + (q->v - p->v) * t; o->k = p->k + (q->k - p->k) * t;
        }
    }
    return m;
}

/* Envia un quad (4 puntos en mundo) recortado al viewport. */
static void emit_poly(const View *vw, const float w[4][3], const float *u, const float *v, const float *k,
                      float cr, float cg, float cb, int alpha, float fog) {
    V3 A[12], B[12];
    int orm = 0, andm = 0x1F;
    for (int i = 0; i < 4; i++) {
        float dx = w[i][0] - vw->ex, dy = w[i][1] - vw->ey, dz = w[i][2] - vw->ez;
        A[i].x = dx * vw->rt[0] + dy * vw->rt[1] + dz * vw->rt[2];
        A[i].y = dx * vw->up[0] + dy * vw->up[1] + dz * vw->up[2];
        A[i].z = dx * vw->fw[0] + dy * vw->fw[1] + dz * vw->fw[2];
        A[i].u = u[i]; A[i].v = v[i]; A[i].k = k[i];
        int m = 0;
        if (A[i].z < NEAR) m |= 1;
        if (A[i].x + A[i].z * vw->tx < 0) m |= 2;
        if (-A[i].x + A[i].z * vw->tx < 0) m |= 4;
        if (A[i].y + A[i].z * vw->ty < 0) m |= 8;
        if (-A[i].y + A[i].z * vw->ty < 0) m |= 16;
        orm |= m; andm &= m;
    }
    if (andm) return;
    V3 *src = A, *dst = B;
    int n = 4;
    if (orm) {
#define CLIP(a, b, c, d) do { n = clip_plane(src, n, dst, a, b, c, d); if (n < 3) return; V3 *t_ = src; src = dst; dst = t_; } while (0)
        CLIP(0, 0, 1, -NEAR);
        CLIP(1, 0, vw->tx, 0);
        CLIP(-1, 0, vw->tx, 0);
        CLIP(0, 1, vw->ty, 0);
        CLIP(0, -1, vw->ty, 0);
#undef CLIP
    }
    float X[12], Y[12], Z[12];
    float L = vw->x0, R = vw->x0 + vw->w, T = vw->y0, Bm = vw->y0 + vw->h;
    for (int i = 0; i < n; i++) {
        float iz = 1.0f / src[i].z;
        X[i] = clampf(vw->cx + src[i].x * iz * FOCAL, L, R);
        Y[i] = clampf(vw->cy - src[i].y * iz * FOCAL, T, Bm);
        Z[i] = iz;
    }
    uint32_t oc = ((int)(255 * vw->fr * fog) << 16) | ((int)(255 * vw->fg * fog) << 8) | (int)(255 * vw->fb * fog);
    float inv = 1.0f - fog;
    int order[12], m = 0, lo = 1, hi = n - 1;
    order[m++] = 0;
    while (lo <= hi) {
        order[m++] = lo++;
        if (lo <= hi) order[m++] = hi--;
    }
    for (int j = 0; j < m; j++) {
        int i = order[j];
        float kk = src[i].k * inv;
        int r = (int)(255 * cr * kk), g = (int)(255 * cg * kk), b = (int)(255 * cb * kk);
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        uint32_t argb = ((uint32_t)alpha << 24) | (r << 16) | (g << 8) | b;
        sendv(X[i], Y[i], Z[i], src[i].u, src[i].v, argb, oc, j == m - 1);
    }
}

static void quad2d_vp(const View *vw, float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    float L = vw->x0, R = vw->x0 + vw->w, T = vw->y0, Bm = vw->y0 + vw->h;
    if (x0 < L) x0 = L;
    if (x1 > R) x1 = R;
    if (y0 < T) y0 = T;
    if (y1 > Bm) y1 = Bm;
    if (x1 <= x0 || y1 <= y0) return;
    quad2d(x0, y0, x1, y1, z, argb);
}
static int project_dir(const View *vw, const float d[3], float *sx, float *sy) {
    float x = d[0] * vw->rt[0] + d[1] * vw->rt[1] + d[2] * vw->rt[2];
    float y = d[0] * vw->up[0] + d[1] * vw->up[1] + d[2] * vw->up[2];
    float z = d[0] * vw->fw[0] + d[1] * vw->fw[1] + d[2] * vw->fw[2];
    if (z < 0.05f) return 0;
    *sx = vw->cx + x / z * FOCAL;
    *sy = vw->cy - y / z * FOCAL;
    return 1;
}

/* cielo: degradado, sol, luna, estrellas (lista opaca) */
static void draw_sky(const View *vw) {
    if (vw->uw) {
        quad2d(vw->x0, vw->y0, vw->x0 + vw->w, vw->y0 + vw->h, 0.0002f, pack(vw->fr, vw->fg, vw->fb));
        return;
    }
    float hy = clampf(vw->cy + tanf(vw->pitch) * FOCAL, vw->y0, vw->y0 + vw->h);
    uint32_t zen = pack(g_zr, g_zg, g_zb), hor = pack(g_hr, g_hg, g_hb);
    if (hy > vw->y0) quad2d_g(vw->x0, vw->y0, vw->x0 + vw->w, hy, 0.0002f, zen, hor, T_WHITE);
    if (hy < vw->y0 + vw->h) quad2d(vw->x0, hy, vw->x0 + vw->w, vw->y0 + vw->h, 0.0002f, hor);
    float sx, sy;
    if (g_c < 0.5f) {
        float a = (0.5f - g_c) * 2.0f;
        for (int i = 0; i < 40; i++)
            if (project_dir(vw, stars[i], &sx, &sy)) {
                int gv = (int)(255 * a * (0.5f + 0.5f * rnd(i, 3, 3)));
                quad2d_vp(vw, sx, sy, sx + 2.5f, sy + 2.5f, 0.0003f, 0xFF000000u | (gv << 16) | (gv << 8) | gv);
            }
    }
    float sd[3] = { g_ca * 0.9f, g_sa, 0.35f };
    float ln = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
    sd[0] /= ln; sd[1] /= ln; sd[2] /= ln;
    if (g_sa > -0.2f && project_dir(vw, sd, &sx, &sy))
        quad2d_vp(vw, sx - 16, sy - 16, sx + 16, sy + 16, 0.0005f, 0xFFFFF0A8);
    float md[3] = { -sd[0], -sd[1], -sd[2] };
    if (-g_sa > -0.2f && project_dir(vw, md, &sx, &sy))
        quad2d_vp(vw, sx - 11, sy - 11, sx + 11, sy + 11, 0.0005f, 0xFFD8E0F0);
}

/* mundo: una pasada (0 opaco, 1 recorte, 2 translucido) */
static int draw_pass(const View *vw, int pass, int budget, int alpha) {
    int order[NCX * NCZ], nc = 0;
    float dd[NCX * NCZ];
    float lim = vw->fogd + 14.0f;
    for (int cx = 0; cx < NCX; cx++)
        for (int cz = 0; cz < NCZ; cz++) {
            float mx = cx * CS + CS * 0.5f - vw->ex, mz = cz * CS + CS * 0.5f - vw->ez;
            float d2 = mx * mx + mz * mz;
            if (d2 > lim * lim) continue;
            if (d2 > 400.0f && mx * vw->fw[0] + mz * vw->fw[2] < -14.0f * vw->cp) continue;
            int i = nc++;
            while (i > 0 && dd[i - 1] > d2) { dd[i] = dd[i - 1]; order[i] = order[i - 1]; i--; }
            dd[i] = d2; order[i] = cx * NCZ + cz;
        }
    int drawn = 0;
    float fd2 = vw->fogd * vw->fogd;
    for (int ci = 0; ci < nc; ci++) {
        const Chunk *ch = &chunks[order[ci] / NCZ][order[ci] % NCZ];
        const Quad *q = ch->q[pass];
        int nq = ch->n[pass];
        for (int i = 0; i < nq && drawn < budget; i++) {
            const Quad *s = &q[i];
            float cxq = s->x + 0.5f - vw->ex, cyq = s->y + 0.5f - vw->ey, czq = s->z + 0.5f - vw->ez;
            float hd2 = cxq * cxq + czq * czq;
            if (hd2 > fd2) continue;
            float d;
            switch (s->f) {
            case 0: d = vw->ex - (s->x + 1); break;
            case 1: d = s->x - vw->ex; break;
            case 2: d = vw->ey - (s->y + 1); break;
            case 3: d = s->y - vw->ey; break;
            case 4: d = vw->ez - (s->z + 1); break;
            default: d = s->z - vw->ez; break;
            }
            if (d <= 0 && pass != 2) continue;
            if (cxq * vw->fw[0] + cyq * vw->fw[1] + czq * vw->fw[2] < -1.8f) continue;
            float fog = clampf((sqrtf(hd2) - vw->fogd * 0.55f) / (vw->fogd * 0.45f), 0, 1);
            float w[4][3], u[4], v[4], kk[4];
            const int8_t (*cs)[3] = corners[s->f];
            for (int k = 0; k < 4; k++) {
                w[k][0] = s->x + cs[k][0]; w[k][1] = s->y + cs[k][1]; w[k][2] = s->z + cs[k][2];
                float tu = s->f < 2 ? cs[k][2] : cs[k][0];
                float tv = (s->f == 2 || s->f == 3) ? cs[k][2] : 1 - cs[k][1];
                u[k] = (s->t % 8 + 0.01f + tu * 0.98f) * 0.125f;
                v[k] = (s->t / 8 + 0.01f + tv * 0.98f) * 0.125f;
                kk[k] = shade[s->f] * aotab[(s->ao >> (2 * k)) & 3];
            }
            emit_poly(vw, w, u, v, kk, g_lr * vw->tr, g_lg * vw->tg, g_lb * vw->tb, alpha, fog);
            drawn++;
        }
    }
    return drawn;
}

/* cuerpo del otro jugador (cajas de colores) */
static void draw_box(const View *vw, const Player *o, float ox, float oy, float oz, float hx, float hy, float hz,
                     uint32_t col, float fog) {
    float sy = sinf(o->yaw), cy = cosf(o->yaw);
    float tu = (T_WHITE % 8 + 0.5f) * 0.125f, tv = (T_WHITE / 8 + 0.5f) * 0.125f;
    float cr = ((col >> 16) & 255) / 255.0f * g_lr, cg = ((col >> 8) & 255) / 255.0f * g_lg, cb = (col & 255) / 255.0f * g_lb;
    for (int f = 0; f < 6; f++) {
        float w[4][3], u[4], v[4], k[4];
        for (int j = 0; j < 4; j++) {
            const int8_t *c = corners[f][j];
            float lx = ox + (c[0] * 2 - 1) * hx, ly = oy + (c[1] * 2 - 1) * hy, lz = oz + (c[2] * 2 - 1) * hz;
            w[j][0] = o->x + lx * cy + lz * sy;
            w[j][1] = o->y + ly;
            w[j][2] = o->z - lx * sy + lz * cy;
            u[j] = tu; v[j] = tv; k[j] = shade[f];
        }
        emit_poly(vw, w, u, v, k, cr * vw->tr, cg * vw->tg, cb * vw->tb, 255, fog);
    }
}
static void draw_player_model(const View *vw, const Player *o, int idx) {
    float dx = o->x - vw->ex, dz = o->z - vw->ez;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist > vw->fogd) return;
    float fog = clampf((dist - vw->fogd * 0.55f) / (vw->fogd * 0.45f), 0, 1);
    uint32_t shirt = idx == 0 ? 0xC03030 : 0x3050C8, skin = 0xE0B090, pants = 0x39408A;
    draw_box(vw, o, -0.12f, 0.35f, 0, 0.11f, 0.35f, 0.11f, pants, fog);
    draw_box(vw, o, 0.12f, 0.35f, 0, 0.11f, 0.35f, 0.11f, pants, fog);
    draw_box(vw, o, 0, 1.05f, 0, 0.25f, 0.35f, 0.13f, shirt, fog);
    draw_box(vw, o, -0.36f, 1.05f, 0, 0.10f, 0.35f, 0.11f, skin, fog);
    draw_box(vw, o, 0.36f, 1.05f, 0, 0.10f, 0.35f, 0.11f, skin, fog);
    draw_box(vw, o, 0, 1.65f, 0, 0.2f, 0.2f, 0.2f, skin, fog);
    draw_box(vw, o, 0, 1.82f, 0, 0.21f, 0.05f, 0.21f, 0x4A3020, fog);
    draw_box(vw, o, -0.09f, 1.68f, 0.2f, 0.04f, 0.04f, 0.02f, 0x101010, fog);
    draw_box(vw, o, 0.09f, 1.68f, 0.2f, 0.04f, 0.04f, 0.02f, 0x101010, fog);
}

/* nubes (lista translucida) */
static void draw_clouds(const View *vw) {
    const float cell = 8.0f, cyl = WH + 6.0f;
    int ci = (int)floorf(vw->ex / cell), cj = (int)floorf(vw->ez / cell);
    float tu = (T_WHITE % 8 + 0.5f) * 0.125f, tv = (T_WHITE / 8 + 0.5f) * 0.125f;
    for (int i = -5; i <= 5; i++)
        for (int j = -5; j <= 5; j++) {
            int gi = ci + i, gj = cj + j;
            if (noise2(gi * 0.37f + g_cloud, gj * 0.37f) < 0.58f) continue;
            float x0 = gi * cell, z0 = gj * cell;
            float dx = x0 + 4 - vw->ex, dz = z0 + 4 - vw->ez, dy = cyl - vw->ey;
            if (dx * vw->fw[0] + dy * vw->fw[1] + dz * vw->fw[2] < -6.0f) continue;
            float fog = clampf((sqrtf(dx * dx + dz * dz) - 20.0f) / 25.0f, 0, 1);
            float w[4][3] = { {x0, cyl, z0}, {x0 + cell, cyl, z0}, {x0 + cell, cyl, z0 + cell}, {x0, cyl, z0 + cell} };
            float u[4] = { tu, tu, tu, tu }, v[4] = { tv, tv, tv, tv }, k[4] = { 1, 1, 1, 1 };
            emit_poly(vw, w, u, v, k, g_lr, g_lg, g_lb, 170, fog);
        }
}
/* resaltado del bloque apuntado */
static void draw_highlight(const View *vw) {
    const Player *p = vw->pl;
    if (!p->hit) return;
    float tu = (T_WHITE % 8 + 0.5f) * 0.125f, tv = (T_WHITE / 8 + 0.5f) * 0.125f;
    for (int f = 0; f < 6; f++) {
        float d;
        switch (f) {
        case 0: d = vw->ex - (p->hx + 1); break;
        case 1: d = p->hx - vw->ex; break;
        case 2: d = vw->ey - (p->hy + 1); break;
        case 3: d = p->hy - vw->ey; break;
        case 4: d = vw->ez - (p->hz + 1); break;
        default: d = p->hz - vw->ez; break;
        }
        if (d <= 0) continue;
        float w[4][3], u[4] = { tu, tu, tu, tu }, v[4] = { tv, tv, tv, tv }, k[4] = { 1, 1, 1, 1 };
        for (int j = 0; j < 4; j++) {
            w[j][0] = p->hx - 0.002f + corners[f][j][0] * 1.004f;
            w[j][1] = p->hy - 0.002f + corners[f][j][1] * 1.004f;
            w[j][2] = p->hz - 0.002f + corners[f][j][2] * 1.004f;
        }
        emit_poly(vw, w, u, v, k, 1, 1, 1, 70, 0);
    }
}

static void draw_hud(const View *vw, int slot) {
    quad2d(vw->cx - 8, vw->cy - 1, vw->cx + 8, vw->cy + 1, 60.0f, 0xFFFFFFFF);
    quad2d(vw->cx - 1, vw->cy - 8, vw->cx + 1, vw->cy + 8, 60.0f, 0xFFFFFFFF);
    float s = vw->h > 300 ? 32.0f : 22.0f, step = s + 7.0f;
    float x0 = vw->cx - (10 * step - 7.0f) * 0.5f, y0 = vw->y0 + vw->h - s - 10.0f;
    for (int i = 0; i < 10; i++) {
        float x = x0 + i * step;
        uint32_t border = (i == slot) ? 0xFFFFFFFF : 0xFF202020;
        float bw = (i == slot) ? 3.0f : 2.0f;
        quad2d(x - bw, y0 - bw, x + s + bw, y0 + s + bw, 50.0f, border);
        float tx = (hotbar[i] % 8) / 8.0f + 0.001f, ty = (hotbar[i] / 8) / 8.0f + 0.001f;
        sendv(x, y0, 51.0f, tx, ty, 0xFFFFFFFF, 0, 0);
        sendv(x + s, y0, 51.0f, tx + 0.123f, ty, 0xFFFFFFFF, 0, 0);
        sendv(x, y0 + s, 51.0f, tx, ty + 0.123f, 0xFFFFFFFF, 0, 0);
        sendv(x + s, y0 + s, 51.0f, tx + 0.123f, ty + 0.123f, 0xFFFFFFFF, 0, 1);
    }
}

/* ---------- main ---------- */
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pvr_init_params_t params = { { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16 },
                                 1280 * 1024 };
    pvr_init(&params);

    make_atlas();
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, 128, 128, tex565, PVR_FILTER_NONE);
    cxt.gen.specular = PVR_SPECULAR_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_op, &cxt);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_PT_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, 128, 128, tex1555, PVR_FILTER_NONE);
    cxt.gen.specular = PVR_SPECULAR_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.alpha = PVR_ALPHA_ENABLE;
    cxt.txr.alpha = PVR_TXRALPHA_ENABLE;
    pvr_poly_compile(&hdr_pt, &cxt);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, 128, 128, tex4444, PVR_FILTER_NONE);
    cxt.gen.specular = PVR_SPECULAR_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_tr, &cxt);

    loading(0.0f);
    gen_world();
    for (int a = 0; a < NCX; a++)
        for (int b = 0; b < NCZ; b++) {
            build_chunk(a, b);
            loading(0.35f + 0.65f * (a * NCZ + b + 1) / (float)(NCX * NCZ));
        }
    for (int i = 0; i < 40; i++) {
        float a = rnd(i, 1, 1) * 6.2831853f, e = 0.08f + 0.92f * rnd(i, 2, 2), r = sqrtf(1 - e * e);
        stars[i][0] = cosf(a) * r; stars[i][1] = e; stars[i][2] = sinf(a) * r;
    }

    /* aparicion: tierra firme mas cercana al centro */
    int bx = WW / 2, bz = WD / 2, bd = 1 << 30;
    for (int x = 4; x < WW - 4; x++)
        for (int z = 4; z < WD - 4; z++)
            if (hmap[x][z] > SEA + 1 && world[x][hmap[x][z]][z] != CACTUS) {
                int d = (x - WW / 2) * (x - WW / 2) + (z - WD / 2) * (z - WD / 2);
                if (d < bd) { bd = d; bx = x; bz = z; }
            }
    memset(pl, 0, sizeof pl);
    pl[0].x = bx + 0.5f; pl[0].z = bz + 0.5f; pl[0].y = hmap[bx][bz] + 2.0f;
    pl[0].pitch = -0.2f; pl[0].active = 1;
    pl[1] = pl[0]; pl[1].active = 0;

    float tod = 0.1f;
    g_cloud = 0;
    uint64_t last = timer_ms_gettime64();
    uint32_t p2_prev_start = 0;

    for (;;) {
        uint64_t now = timer_ms_gettime64();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;

        maple_device_t *c0 = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        maple_device_t *c1 = maple_enum_type(1, MAPLE_FUNC_CONTROLLER);
        cont_state_t *s0 = c0 ? (cont_state_t *)maple_dev_status(c0) : NULL;
        cont_state_t *s1 = c1 ? (cont_state_t *)maple_dev_status(c1) : NULL;

        /* A+B+X+Y+Start en el mando 1 = salir */
        if (s0) {
            uint32_t all = CONT_A | CONT_B | CONT_X | CONT_Y | CONT_START;
            if ((s0->buttons & all) == all) exit(0);
        }
        /* Start en el mando 2 = entra/sale el jugador 2 */
        if (s1) {
            if ((s1->buttons & CONT_START) && !(p2_prev_start & CONT_START)) {
                pl[1].active = !pl[1].active;
                if (pl[1].active) {
                    pl[1].x = pl[0].x + 1.0f; pl[1].y = pl[0].y + 0.5f; pl[1].z = pl[0].z;
                    pl[1].yaw = pl[0].yaw; pl[1].pitch = pl[0].pitch; pl[1].vy = 0;
                    pl[1].prev_btn = s1->buttons;
                }
            }
            p2_prev_start = s1->buttons;
        }
        update_player(&pl[0], s0, dt, &pl[1]);
        if (pl[1].active) update_player(&pl[1], s1, dt, &pl[0]);

        /* dia y noche */
        tod += dt / 420.0f;
        float a = tod * 6.2831853f;
        g_sa = sinf(a); g_ca = cosf(a);
        float c = clampf(0.5f + 0.8f * g_sa, 0, 1);
        g_c = c;
        float dusk = clampf(1.0f - fabsf(g_sa) * 3.2f, 0, 1) * 0.7f;
        g_hr = lerpf(lerpf(0.02f, 0.72f, c), 1.0f, dusk);
        g_hg = lerpf(lerpf(0.03f, 0.84f, c), 0.55f, dusk);
        g_hb = lerpf(lerpf(0.08f, 1.00f, c), 0.30f, dusk);
        g_zr = lerpf(0.01f, 0.22f, c); g_zg = lerpf(0.015f, 0.48f, c); g_zb = lerpf(0.05f, 0.95f, c);
        g_lr = lerpf(0.40f, 1.0f, c); g_lg = lerpf(0.45f, 1.0f, c); g_lb = lerpf(0.75f, 1.0f, c);
        g_cloud += dt * 0.03f;
        pvr_set_bg_color(g_hr, g_hg, g_hb);

        for (int i = 0; i < NCX; i++)
            for (int j = 0; j < NCZ; j++)
                if (chunks[i][j].dirty) build_chunk(i, j);

        View views[2];
        int nv = 1, b0, b1, b2;
        if (pl[1].active) {
            setup_view(&views[0], &pl[0], 0, 0, 640, 238, 22.0f);
            setup_view(&views[1], &pl[1], 0, 242, 640, 238, 22.0f);
            nv = 2; b0 = 2300; b1 = 600; b2 = 450;
        } else {
            setup_view(&views[0], &pl[0], 0, 0, 640, 480, 30.0f);
            b0 = 4200; b1 = 1200; b2 = 900;
        }

        pvr_wait_ready();
        pvr_scene_begin();

        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&hdr_op, sizeof(hdr_op));
        for (int i = 0; i < nv; i++) {
            draw_sky(&views[i]);
            draw_pass(&views[i], 0, b0, 255);
            if (nv == 2) draw_player_model(&views[i], &pl[1 - i], 1 - i);
            draw_hud(&views[i], pl[i].slot);
        }
        if (nv == 2) quad2d(0, 238, 640, 242, 70.0f, 0xFF000000);
        pvr_list_finish();

        pvr_list_begin(PVR_LIST_PT_POLY);
        pvr_prim(&hdr_pt, sizeof(hdr_pt));
        for (int i = 0; i < nv; i++) draw_pass(&views[i], 1, b1, 255);
        pvr_list_finish();

        pvr_list_begin(PVR_LIST_TR_POLY);
        pvr_prim(&hdr_tr, sizeof(hdr_tr));
        for (int i = 0; i < nv; i++) {
            draw_pass(&views[i], 2, b2, 165);
            draw_clouds(&views[i]);
            draw_highlight(&views[i]);
            if (views[i].uw)
                quad2d_vp(&views[i], views[i].x0, views[i].y0, views[i].x0 + views[i].w, views[i].y0 + views[i].h,
                          40.0f, 0x601040A0);
        }
        pvr_list_finish();

        pvr_scene_finish();
    }
    return 0;
}
