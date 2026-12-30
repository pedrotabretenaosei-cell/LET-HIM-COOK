#include <genesis.h>
#include "resources.h"
#include "level.h"
#define SG(v) ((v) > 0 ? 1 : (v) < 0 ? -1 : 0)
#define POOL 32
#define SIN(a) sintab[(a) & 255]
#define COS(a) sintab[((a) + 64) & 255]
enum { GEM, CRATE, SPRING, BOT, CHECK, GOAL };
typedef struct { s32 x, y; s16 vx, vy, t; } Loose;
static s32 x, y, theta; static s16 gsp, vx, vy, camx, camy, loaded, inv, bag, lives, check, look;
static u16 score, tick; static u8 alive[NOBJ], spr_t[NOBJ], over;
static s16 botx[NOBJ]; static s8 botv[NOBJ]; static Loose loose[24];
static bool air, ball, dash, hurt, looping, jumped, flip, mute; static s16 charge, ldir;
static Sprite *hero, *pool[POOL]; static u16 used;
static s16 sfxf, sfxd, sfxt;

static void sfx(s16 f, s16 d, s16 t){ sfxf = f; sfxd = d; sfxt = t; }
static void audio(void){
  if (sfxt > 0 && !mute){ PSG_setFrequency(0, sfxf); PSG_setEnvelope(0, 2); sfxf += sfxd; sfxt--; }
  else PSG_setEnvelope(0, 15);
}
static s16 column_h(s16 i){ return lh[i < 0 ? 0 : i > 539 ? 539 : i]; }
static s16 ground(s16 px){
  s16 i = (px - 4) >> 3, a = column_h(i), b = column_h(i + 1);
  if (a == 999 || b == 999) return column_h(px >> 3);
  return a + (((b - a) * ((px - 4) & 7)) >> 3);
}
static void cell(u16 t, s16 col, s16 row){ VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL2,0,0,0,t), col & 63, row & 63); }
static void column(s16 col){
  s16 h = column_h(col), r, dx = col * 8 + 4 - LOOPX;
  VDP_clearTileMapRect(BG_A, col & 63, 0, 1, 64);
  if (h < 999){
    cell(TILE_USER_INDEX + (h & 7), col, h >> 3);
    for (r = (h >> 3) + 1; r < 48; r++) cell(TILE_USER_INDEX + ((r & 3) ? 8 : 9), col, r);
  }
  if (abs(dx) < 68) for (r = 8; r < 26; r++){
    s32 dy = r * 8 + 4 - 144, d = (s32)dx * dx + dy * dy;
    if (d >= 56L*56 && d <= 68L*68) cell(TILE_USER_INDEX + 10, col, r);
  }
}
static void spawn(void){
  x = (s32)check << 8; y = (s32)(ground(check) - 14) << 8;
  gsp = vx = vy = 0; air = ball = dash = hurt = looping = jumped = FALSE; inv = 60; look = 0;
  camx = max(0, check - 160); camy = clamp((y >> 8) - 96, -100, 130);
  for (loaded = 0; loaded < 48; loaded++) column((camx >> 3) + loaded);
  loaded = (camx >> 3) + 48; memset(loose, 0, sizeof(loose));
}
static void reset(void){
  u16 i;
  for (i = 0; i < NOBJ; i++){ alive[i] = 1; botx[i] = obj[i][1]; botv[i] = 1; }
  lives = 3; bag = 0; score = 0; over = 0; check = 60;
  VDP_clearTextArea(0, 0, 40, 2); spawn();
}
static void die(void){ sfx(500, -15, 25); bag = 0; if (--lives <= 0) over = 1; else spawn(); }
static void damage(s16 from){
  s16 i, n;
  if (inv) return;
  if (!bag){ die(); return; }
  n = min(bag, 24);
  for (i = 0; i < n; i++){
    s16 a = (i * 128 + 64) / n, s = (i & 1) ? 4 : 2;
    loose[i].x = x; loose[i].y = y - (6 << 8); loose[i].vx = COS(a) * s; loose[i].vy = -SIN(a) * s; loose[i].t = 260;
  }
  bag = 0; vx = (x >> 8) < from ? -512 : 512; vy = -1024; inv = 150;
  air = hurt = TRUE; ball = dash = looping = jumped = FALSE; sfx(500, -15, 25);
}
static void loopStep(void){
  gsp -= (28 * SIN(theta >> 8)) >> 8; theta += gsp;
  s16 a = (theta >> 8) & 255;
  x = (s32)(LOOPX + ((SIN(a) * 42) >> 8)) << 8; y = (s32)(144 + ((COS(a) * 42) >> 8)) << 8;
  if (COS(a) < 0 && abs(gsp) < 640){
    vx = ((s32)gsp * COS(a)) >> 8; vy = -(((s32)gsp * SIN(a)) >> 8); air = TRUE; looping = FALSE;
  } else if (abs(theta) >= 65536 || theta * ldir <= 0){
    looping = FALSE; x = (s32)(LOOPX + 2 * (gsp ? SG(gsp) : ldir)) << 8; y = (s32)186 << 8;
  }
}
static void groundStep(u16 joy, u16 hit){
  s16 dir = (joy & BUTTON_RIGHT ? 1 : 0) - (joy & BUTTON_LEFT ? 1 : 0);
  s16 i = (x >> 11), sn = lsn[i], cs = lcs[i];
  bool down = joy & BUTTON_DOWN, jump = hit & (BUTTON_A | BUTTON_B | BUTTON_C);
  if (dash){
    if (jump){ charge = min(2048, charge + 512); sfx(200, 40, 10); }
    if (!down){ dash = FALSE; ball = TRUE; gsp = (flip ? -1 : 1) * (1792 + charge / 2); sfx(200, 60, 12); }
    return;
  }
  if (down && abs(gsp) < 150 && jump){ dash = TRUE; charge = 0; gsp = 0; return; }
  if (down && abs(gsp) > 256) ball = TRUE;
  if (abs(gsp) > 12 || abs(sn) > 64){
    s16 k = ball ? (SG(gsp) == SG(sn) ? 77 : 20) : 32;
    gsp += (k * sn) >> 8;
  }
  if (dir && SG(gsp) == -dir) gsp += dir * (ball ? 31 : 128);
  else if (dir && !ball){ flip = dir < 0; if (gsp * dir < 1536) gsp = dir * min(1536, gsp * dir + 12); }
  if (!dir || ball){ s16 f = ball ? 6 : 12; gsp = abs(gsp) <= f ? 0 : gsp - SG(gsp) * f; }
  gsp = clamp(gsp, -3072, 3072);
  if (abs(gsp) > 25) flip = gsp < 0;
  if (abs(gsp) < 128) ball = FALSE;
  if (jump){
    vx = ((s32)gsp * cs + 1664L * sn) >> 8; vy = ((s32)gsp * sn - 1664L * cs) >> 8;
    air = ball = jumped = TRUE; sfx(250, 40, 10); return;
  }
  s16 px = x >> 8; s32 nx = x + (((s32)gsp * cs) >> 8), ey = y + (((s32)gsp * sn) >> 8);
  s16 h = ground(nx >> 8); x = nx;
  if (h == 999 || ((s32)(h - 14) << 8) - ey > 1536){ air = TRUE; vx = ((s32)gsp * cs) >> 8; vy = ((s32)gsp * sn) >> 8; y = ey; return; }
  y = (s32)(h - 14) << 8;
  if (px != LOOPX && (px - LOOPX) * ((s16)(nx >> 8) - LOOPX) <= 0 && abs(gsp) >= 1280){ looping = TRUE; theta = 0; ldir = SG(gsp); }
}
static void airStep(u16 joy){
  s16 dir = (joy & BUTTON_RIGHT ? 1 : 0) - (joy & BUTTON_LEFT ? 1 : 0);
  if (dir && !hurt){ flip = dir < 0; if (vx * dir < 1536) vx = dir * min(1536, vx * dir + 24); }
  if (jumped && !(joy & (BUTTON_A | BUTTON_B | BUTTON_C)) && vy < -896) vy = -896;
  vy = min(3072, vy + 56);
  s16 og = ground(x >> 8), oy = y >> 8;
  x += vx; y += vy;
  s16 h = ground(x >> 8);
  if (h < 999 && (y >> 8) + 14 >= h){
    if (og == 999 && oy + 14 > h + 10){ x -= vx; vx = 0; }
    else if (vy >= 0){
      s16 i = (x >> 11);
      gsp = hurt ? 0 : (((s32)vx * lcs[i]) + (((s32)vy * lsn[i] * 3) / 5)) >> 8;
      y = (s32)(h - 14) << 8; air = ball = jumped = hurt = FALSE;
    }
  }
}
static void show(s16 wx, s16 wy, u16 anim, bool hf){
  s16 sx = wx - camx - 16, sy = wy - camy;
  if (used >= POOL || sx < -32 || sx > 320 || sy < -32 || sy > 224) return;
  Sprite *s = pool[used++];
  SPR_setVisibility(s, VISIBLE); SPR_setAnim(s, anim); SPR_setHFlip(s, hf); SPR_setPosition(s, sx, sy);
}
static void objects(void){
  u16 i; s16 px = x >> 8, py = y >> 8;
  for (i = 0; i < NOBJ; i++){
    s16 type = obj[i][0], ox = obj[i][1], oy = obj[i][2];
    if (!alive[i]) continue;
    if (type == BOT){
      botx[i] += (tick & 1) ? botv[i] : 0;
      if (abs(botx[i] - ox) > 60 || ground(botx[i] + botv[i] * 14) == 999) botv[i] = -botv[i];
      ox = botx[i]; oy = ground(ox);
    }
    if (abs(ox - camx - 160) > 200) continue;
    s16 dx = abs(px - ox), dy = abs(py - (type == GEM ? oy : oy - 12));
    if (type == GEM){
      if (dx < 18 && dy < 20){ alive[i] = 0; bag++; score += 10; sfx(1200, 120, 6); continue; }
      show(ox, oy - 16, 0, FALSE);
    } else if (type == CRATE){
      if (dx < 22 && dy < 25){
        if (ball || dash){ alive[i] = 0; bag += 10; score += 100; if (air && vy > 0) vy = -vy; sfx(300, -15, 12); continue; }
        x = (s32)(ox + (px < ox ? -22 : 22)) << 8; gsp = vx = 0;
      }
      show(ox, oy - 32, 1, FALSE);
    } else if (type == SPRING){
      if (spr_t[i]) spr_t[i]--;
      if (!looping && dx < 20 && abs(py - (oy - 10)) < 16 && (!air || vy >= 0)){
        if (!air) vx = gsp;
        vy = -2432; y -= 26L << 8; air = TRUE; ball = jumped = hurt = dash = FALSE; spr_t[i] = 12; sfx(150, 60, 18);
      }
      show(ox, oy - 32, spr_t[i] ? 3 : 2, FALSE);
    } else if (type == BOT){
      if (dx < 22 && dy < 20){
        if (ball || dash){ alive[i] = 0; score += 200; if (air) vy = vy > 0 ? -max(1024, vy) : vy; sfx(300, -15, 12); continue; }
        damage(ox);
      }
      show(ox, oy - 32, 4, botv[i] < 0);
    } else if (type == CHECK){
      if (px > ox && check < ox){ check = ox; sfx(523, 30, 18); }
      show(ox, oy - 32, check >= ox ? 6 : 5, FALSE);
    } else {
      if (px > ox){ over = 2; score += bag * 100; sfx(659, 20, 30); }
      show(ox, oy - 32, 7, FALSE);
    }
  }
  for (i = 0; i < 24; i++){
    Loose *q = &loose[i];
    if (!q->t) continue;
    q->t--; q->vy += 36; q->x += q->vx; q->y += q->vy;
    s16 qx = q->x >> 8, qy = q->y >> 8, h = ground(qx);
    if (h < 999 && qy > h - 6 && qy < h + 14 && q->vy > 0){ q->y = (s32)(h - 6) << 8; q->vy = -(q->vy * 3 / 4); }
    if (q->t < 230 && abs(px - qx) < 18 && abs(py - qy) < 20){ q->t = 0; bag++; sfx(1200, 120, 6); continue; }
    if (q->t > 60 || (q->t & 4)) show(qx, qy - 16, 0, FALSE);
  }
}
static void camera(u16 joy){
  s16 sx = (x >> 8) - camx;
  if (sx < 144) camx += max(-16, sx - 144); else if (sx > 160) camx += min(16, sx - 160);
  camx = clamp(camx, 0, 3980);
  look = (!air && !looping && !dash && abs(gsp) < 25 && (joy & BUTTON_DOWN)) ? min(88, look + 2) : max(0, look - 2);
  s16 sy = (y >> 8) - camy, m = abs(gsp) >= 2048 ? 16 : 6;
  if (!air || looping) camy += clamp(sy - (96 - look), -m, m);
  else if (sy < 64) camy += max(-16, sy - 64); else if (sy > 128) camy += min(16, sy - 128);
  camy = clamp(camy, -100, 130);
  while (loaded < (camx >> 3) + 48) column(loaded++);
  while (loaded > (camx >> 3) + 48){ loaded--; column(loaded - 48); }
}
static void graphics(void){
  static const u32 colors[] = {0xA8432A, 0xC9B23C, 0x8A3226, 0xE0A13C, 0x8A3F6B, 0xF0785A, 0x2F7F9E, 0x8FD8EA};
  u32 t[8]; u16 i, r, c;
  for (i = 0; i < 8; i++) PAL_setColor(33 + i, RGB24_TO_VDPCOLOR(colors[i]));
  VDP_setBackgroundColor(38);
  for (i = 0; i < 8; i++){
    for (r = 0; r < 8; r++) t[r] = r < i ? 0 : r < i + 3 ? 0x22222222 : 0x11111111;
    VDP_loadTileData(t, TILE_USER_INDEX + i, 1, CPU);
  }
  for (i = 8; i < 14; i++){
    static const u8 col[] = {1, 3, 4, 5, 7, 8};
    for (r = 0; r < 8; r++) t[r] = 0x11111111UL * col[i - 8];
    if (i == 13) for (r = 0; r < 8; r++) t[r] = (r == 3) ? 0x88887777 : 0x77777777;
    VDP_loadTileData(t, TILE_USER_INDEX + i, 1, CPU);
  }
  for (c = 0; c < 64; c++){
    s16 top = 13 + abs((c & 15) - 8);
    for (r = top; r < 28; r++) VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL2,0,0,0,TILE_USER_INDEX + (r < 22 ? 11 : (r + c) % 5 ? 12 : 13)), c, r);
  }
}
static void parallax(void){
  static s16 a[28], b[28]; u16 r;
  for (r = 0; r < 28; r++){ a[r] = -camx; b[r] = r < 22 ? -(camx >> 2) : -(camx >> 1) - (tick >> 2); }
  VDP_setHorizontalScrollTile(BG_A, 0, a, 28, DMA_QUEUE);
  VDP_setHorizontalScrollTile(BG_B, 0, b, 28, DMA_QUEUE);
  VDP_setVerticalScroll(BG_A, camy);
}
static void image(const Image *im, VDPPlane plane, u16 pal, u16 index, u16 tx, u16 ty){
  PAL_setPalette(pal, im->palette->data, DMA);
  VDP_drawImageEx(plane, im, TILE_ATTR_FULL(pal,0,0,0,index), tx, ty, FALSE, TRUE);
}
static void opening(void){
  s16 t; Sprite *s;
  PAL_setPalette(PAL1, corredor.palette->data, DMA);
  image(&logo, BG_A, PAL2, TILE_USER_INDEX, 12, 8);
  s = SPR_addSprite(&corredor, -48, 140, TILE_ATTR(PAL1, TRUE, FALSE, FALSE));
  for (t = 0; t < 200 && !(JOY_readJoypad(JOY_1) & BUTTON_START); t++){
    SPR_setPosition(s, t * 2 - 48, 140); SPR_update(); SYS_doVBlankProcess();
  }
  SPR_releaseSprite(s); VDP_clearPlane(BG_A, TRUE);
  while (JOY_readJoypad(JOY_1) & BUTTON_START) SYS_doVBlankProcess();
  PAL_setPalette(PAL1, titulo.palette->data, DMA);
  image(&anel, BG_B, PAL2, TILE_USER_INDEX, 10, 2);
  image(&nome, BG_A, PAL3, TILE_USER_INDEX + 400, 7, 22);
  s = SPR_addSprite(&titulo, 112, 48, TILE_ATTR(PAL1, TRUE, FALSE, FALSE));
  VDP_drawText("APERTE START", 14, 27);
  while (!(JOY_readJoypad(JOY_1) & BUTTON_START)){ SPR_update(); SYS_doVBlankProcess(); }
  SPR_releaseSprite(s); SPR_update();
  VDP_clearPlane(BG_A, TRUE); VDP_clearPlane(BG_B, TRUE);
}
int main(bool hard){
  u16 i, old = 0; char txt[41];
  VDP_setScreenWidth320(); VDP_setPlaneSize(64, 64, TRUE);
  VDP_setScrollingMode(HSCROLL_TILE, VSCROLL_PLANE);
  VDP_setWindowVPos(FALSE, 2); VDP_setTextPlane(WINDOW);
  SPR_initEx(700); PSG_reset();
  opening();
  PAL_setPalette(PAL1, heroi.palette->data, DMA); PAL_setPalette(PAL3, itens.palette->data, DMA);
  graphics();
  hero = SPR_addSprite(&heroi, 0, 0, TILE_ATTR(PAL1, TRUE, FALSE, FALSE));
  for (i = 0; i < POOL; i++) pool[i] = SPR_addSprite(&itens, -32, -32, TILE_ATTR(PAL3, FALSE, FALSE, FALSE));
  reset();
  while (TRUE){
    u16 joy = JOY_readJoypad(JOY_1), hit = joy & ~old; old = joy; tick++;
    if (hit & BUTTON_START) mute = !mute;
    if (over){
      VDP_drawText(over == 1 ? "FIM DE JOGO - APERTE A          " : "FASE CONCLUIDA! APERTE A        ", 4, 1);
      if (hit & BUTTON_A) reset();
    } else {
      if (inv) inv--;
      if (looping) loopStep(); else if (!air) groundStep(joy, hit); else airStep(joy);
      if (x < (10L << 8)) x = 10L << 8;
      if ((y >> 8) > 340) die();
      camera(joy);
    }
    used = 0; objects();
    for (i = used; i < POOL; i++) SPR_setVisibility(pool[i], HIDDEN);
    if (!(tick & 7)){ sprintf(txt, "GEMAS %3d  VIDAS %d  PONTOS %5u", bag, lives, score); VDP_drawText(txt, 1, 0); }
    SPR_setAnim(hero, hurt ? 4 : (ball || dash) ? 3 : air ? 2 : abs(gsp) > 25 ? 1 : 0);
    SPR_setHFlip(hero, flip);
    SPR_setPosition(hero, (x >> 8) - camx - 24, (y >> 8) - camy - 24);
    SPR_setVisibility(hero, (inv && !hurt && (inv & 4)) ? HIDDEN : VISIBLE);
    parallax(); audio(); SPR_update(); SYS_doVBlankProcess();
  }
  return 0;
}
