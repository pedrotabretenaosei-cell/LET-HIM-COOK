/* Tatu Turbo - jogo base para Mega Drive (SGDK 2.x). Unidades: 256 = 1 pixel. */
#include <genesis.h>

#define LARG 4400
#define HERO TILE_USER_INDEX
#define CRIS (HERO+80)
#define BICHO (CRIS+4)
#define MOLA (BICHO+4)
#define FLAG (MOLA+4)
#define CHAO (FLAG+8)

/* ---------- Fase ---------- */
static const s16 M[][2]={{0,170},{300,170},{420,140},{540,170},{700,190},{900,150},{1000,150},
{1150,200},{1500,200},{1640,140},{1700,140},{1701,190},{1900,190},{2100,130},{2180,130},{2181,400},
{2270,400},{2271,160},{2500,160},{2700,200},{3100,200},{3250,150},{3400,180},{3700,180},
{3850,130},{3980,170},{4400,170}};
static const s16 GX[][2]={{220,6},{760,4},{1020,5},{1950,5},{2550,8},{3450,5},{3900,6}};
static const s16 EX[]={620,1100,2000,2450,3150,3650};
static const s16 SX[]={1680,3720};

static s16 gy(s32 x){
  u16 i=1;
  if(x<0)x=0;
  while(i<26 && M[i][0]<x)i++;
  s32 a=M[i-1][0],b=M[i-1][1],c=M[i][0],d=M[i][1];
  if(b>300||d>300)return 400;
  s32 t=(x-a)*256/(c-a); if(t>256)t=256;
  s32 s=(t*t*(768-2*t))>>16; /* suaviza a ladeira */
  return b+(((d-b)*s)>>8);
}

/* ---------- Arte desenhada por código ---------- */
static u8 px[32][32];
static void limpa(void){memset(px,0,sizeof(px));}
static void ret(s16 x,s16 y,s16 w,s16 h,u8 c){
  for(s16 j=y;j<y+h;j++)for(s16 i=x;i<x+w;i++)if(i>=0&&i<32&&j>=0&&j<32)px[j][i]=c;
}
static void disco(s16 x,s16 y,s16 r,u8 c){
  for(s16 j=-r;j<=r;j++)for(s16 i=-r;i<=r;i++)if(i*i+j*j<=r*r)ret(x+i,y+j,1,1,c);
}
/* sprites usam tiles em colunas */
static void envia(u16 ind,u16 w,u16 h){
  u32 t[8];
  for(u16 tx=0;tx<w;tx++)for(u16 ty=0;ty<h;ty++){
    for(u16 r=0;r<8;r++){
      u32 l=0;
      for(u16 c=0;c<8;c++)l=(l<<4)|px[ty*8+r][tx*8+c];
      t[r]=l;
    }
    VDP_loadTileData(t,ind++,1,CPU);
  }
}
static void arte(void){
  for(u16 f=0;f<5;f++){
    limpa();
    if(f<3){
      s16 s=f==1?4:f==2?-4:0;
      ret(8+s,25,6,7,2); ret(19-s,25,6,7,2);
      disco(14,17,11,2); ret(9,9,1,16,1); ret(13,7,1,20,1); ret(17,8,1,18,1);
      disco(24,14,6,3); ret(27,16,5,4,3); ret(24,11,3,4,5); ret(25,12,2,2,4);
      ret(20,3,3,7,2);
    }else{
      disco(16,19,12,2);
      if(f==3){ret(10,9,2,20,1);ret(20,9,2,20,1);}
      else{ret(6,14,20,2,1);ret(6,24,20,2,1);}
    }
    envia(HERO+f*16,4,4);
  }
  limpa(); for(s16 i=-6;i<=6;i++){s16 w=(6-abs(i))*5/6+1; ret(8-w,8+i,w*2,1,6);} envia(CRIS,2,2);
  limpa(); disco(8,8,7,7); ret(7,1,2,14,4); ret(2,6,3,3,5); ret(2,14,3,2,4); ret(11,14,3,2,4); envia(BICHO,2,2);
  limpa(); ret(4,10,8,6,9); ret(0,6,16,5,8); envia(MOLA,2,2);
  limpa(); ret(0,0,2,32,9); ret(2,0,14,9,7); envia(FLAG,2,4);
  /* 8 tiles de grama (topo deslocado) + 1 de terra */
  for(u16 k=0;k<9;k++){
    limpa();
    if(k<8){ret(0,k,8,8-k,3); ret(0,k,8,2,4);}
    else{ret(0,0,8,8,1); ret(1,2,4,2,2);}
    envia(CHAO+k,1,1);
  }
}

static void coluna(s16 cx){
  s16 h=gy(cx*8+4);
  for(s16 ty=0;ty<28;ty++){
    u16 t=0;
    if(h<300 && ty>=h/8) t=TILE_ATTR_FULL(PAL0,0,0,0, ty==h/8?CHAO+(h&7):CHAO+8);
    VDP_setTileMapXY(BG_A,t,cx&63,ty);
  }
}

/* ---------- Jogo ---------- */
static s32 x,y,xs,ys,gs,camx;
static s16 face,spin,inv,pontos,an,col;
static bool chao,bola,pulo,fim;
static u8 pego[64],morto[8];
static u16 ns;

static void reinicia(void){
  x=60<<8; y=170<<8; xs=ys=gs=camx=0; face=1; spin=-1; inv=pontos=an=0;
  chao=TRUE; bola=pulo=fim=FALSE;
  memset(pego,0,sizeof(pego)); memset(morto,0,sizeof(morto));
  VDP_clearTextArea(0,0,40,2);
  for(col=0;col<42;col++)coluna(col);
  col=41;
}

static void spr(s32 wx,s16 sy,u8 tam,u16 tile,bool vira){
  s32 sx=wx-camx;
  if(sx<-32||sx>320||ns>=79)return;
  VDP_setSpriteFull(ns,sx,sy,tam,TILE_ATTR_FULL(PAL1,1,0,vira,tile),ns+1);
  ns++;
}

static void passo(u16 j,u16 novo){
  bool esq=j&BUTTON_LEFT, dir=j&BUTTON_RIGHT, baixo=j&BUTTON_DOWN;
  bool botao=j&(BUTTON_A|BUTTON_B|BUTTON_C), aperta=novo&(BUTTON_A|BUTTON_B|BUTTON_C);
  s32 d=(dir?1:0)-(esq?1:0), ox=x;
  s16 px0=x>>8;
  s32 dh=gy(px0+8)-gy(px0-8);
  if(dh>40||dh<-40)dh=0;
  s32 sn=dh*256/(16+abs(dh)/4); /* seno da ladeira */

  if(chao){
    if(spin>=0){
      spin-=spin/32;
      if(!baixo){gs=(2048+spin/2)*face; bola=TRUE; spin=-1;}
      else if(aperta)spin=min(spin+512,2048);
    }else if(baixo && aperta && abs(gs)<128){spin=0; gs=0;}
    else{
      s32 f=32;
      if(bola)f=((gs>0)==(sn>0))?80:20;
      if(gs||bola)gs+=(f*sn)/256;
      if(bola){
        if(d && d*gs<0)gs+=d*32;
        gs-=(gs>0?1:-1)*min(abs(gs),6);
        if(abs(gs)<128)bola=FALSE;
      }else if(d){
        face=d;
        if(gs*d<0){gs+=d*128; if(gs*d>0)gs=d*128;}
        else if(gs*d<1536)gs=min(gs*d+12,1536)*d;
      }else gs-=(gs>0?1:-1)*min(abs(gs),12);
      if(baixo && abs(gs)>=256)bola=TRUE;
      gs=clamp(gs,-4096,4096);
      if(aperta){xs=gs; ys=-1664; chao=FALSE; pulo=bola=TRUE;}
    }
    if(chao){
      xs=gs; x+=xs;
      s32 ny=(s32)gy(x>>8)<<8;
      if(y-ny>(14<<8)){x=ox; gs=0;}
      else if(ny-y>min(abs(xs)+1024,3584)){chao=FALSE; ys=0;}
      else y=ny;
    }
  }else{
    if(pulo && !botao && ys<-1024)ys=-1024;
    if(d){face=d; if(xs*d<1536)xs=min(xs*d+24,1536)*d;}
    if(ys<0 && ys>-1024)xs-=xs/32/8;
    s32 oy=y;
    x+=xs; y+=ys; ys=min(ys+56,4096);
    s32 ny=(s32)gy(x>>8)<<8;
    if(y>=ny){
      if(oy>ny+(14<<8)){x=ox; xs=0;}
      else if(ys>=0){y=ny; gs=xs; chao=TRUE; pulo=bola=FALSE;}
    }
  }
  if(x<(10<<8)){x=10<<8; xs=gs=0;}
  if((y>>8)>260)reinicia();
  if(inv)inv--;
  an+=spin>=0?128:max(32,abs(chao?gs:xs)/12);
  if((x>>8)>4280)fim=TRUE;
}

static void objetos(void){
  s16 hx=x>>8, hy=y>>8;
  u16 n=0;
  for(u16 g=0;g<7;g++)for(s16 i=0;i<GX[g][1];i++,n++){
    if(pego[n])continue;
    s16 cx=GX[g][0]+i*18, cy=gy(cx)-20;
    if(abs(cx-hx)<14 && abs(cy-(hy-14))<20){pego[n]=1; pontos++;}
    else spr(cx-8,cy-8,SPRITE_SIZE(2,2),CRIS,FALSE);
  }
  for(u16 i=0;i<6;i++){
    if(morto[i])continue;
    s16 fase=an/128%240; /* patrulha de 120 px */
    s16 ex=EX[i]+(fase<120?fase:240-fase)-60, ey=gy(ex)-8;
    if(abs(ex-hx)<18 && abs(ey-(hy-14))<20){
      if(bola||spin>=0){morto[i]=1; if(!chao&&ys>0)ys=-ys; continue;}
      if(!inv){
        if(!pontos){reinicia(); return;}
        pontos=0; inv=120; chao=pulo=bola=FALSE; spin=-1;
        ys=-1024; xs=hx<ex?-512:512;
      }
    }
    spr(ex-8,ey-8,SPRITE_SIZE(2,2),BICHO,FALSE);
  }
  for(u16 i=0;i<2;i++){
    s16 my=gy(SX[i]);
    if(abs(SX[i]-hx)<14 && abs(hy-my)<12 && ys>=0){
      if(chao)xs=gs;
      ys=-2560; chao=pulo=bola=FALSE;
    }
    spr(SX[i]-8,my-16,SPRITE_SIZE(2,2),MOLA,FALSE);
  }
  spr(4280,gy(4280)-32,SPRITE_SIZE(2,4),FLAG,FALSE);
}

int main(bool hard){
  static const u32 c0[]={0x000000,0x6d2449,0x92496d,0x24b692,0x92ffb6};
  static const u32 c1[]={0x000000,0x6d2400,0xb66d24,0xffb66d,0x000000,0xffffff,0x00dbff,0xdb2449,0xffdb00,0x929292};
  VDP_setScreenWidth320();
  VDP_setPlaneSize(64,32,TRUE);
  for(u16 i=1;i<5;i++)PAL_setColor(i,RGB24_TO_VDPCOLOR(c0[i]));
  for(u16 i=1;i<10;i++)PAL_setColor(16+i,RGB24_TO_VDPCOLOR(c1[i]));
  PAL_setColor(0,RGB24_TO_VDPCOLOR(0x49248f));
  PAL_setColor(15,RGB24_TO_VDPCOLOR(0xffffff));
  VDP_setWindowVPos(FALSE,2);
  VDP_setTextPlane(WINDOW);
  arte();
  reinicia();
  u16 antes=0;
  char txt[24];
  while(TRUE){
    u16 j=JOY_readJoypad(JOY_1), novo=j&~antes;
    antes=j;
    if(fim){
      VDP_drawText("FASE COMPLETA! START",10,1);
      if(novo&BUTTON_START)reinicia();
    }else passo(j,novo);

    camx=clamp((x>>8)-160,0,LARG-320);
    while(col<(camx>>3)+41)coluna(++col);
    while(col>(camx>>3)+41){col--; coluna(col-41);}

    ns=0;
    u16 f=(bola||spin>=0)?3+((an>>9)&1):(abs(chao?gs:xs)>26?1+((an>>9)&1):0);
    if(!(inv&4))spr((x>>8)-16,(y>>8)-32,SPRITE_SIZE(4,4),HERO+f*16,face<0);
    objetos();
    if(ns){VDP_setSpriteLink(ns-1,0);}
    else{VDP_setSpriteFull(0,-32,-32,SPRITE_SIZE(1,1),0,0); ns=1;}

    sprintf(txt,"CRISTAIS %d  ",pontos);
    VDP_drawText(txt,1,0);
    SYS_doVBlankProcess();
    VDP_setHorizontalScroll(BG_A,-camx);
    VDP_updateSprites(ns,DMA);
  }
  return 0;
}
