#include <stddef.h>
#include "ryanos_flip_ui.h"
#include "assets_gen.h"

/* Freestanding tiny string helpers */
static void rf_strcpy(char *dst, const char *src, int maxn) {
    int i = 0;
    while (i < maxn - 1 && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static int rf_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void rf_utoa_buf(uint32_t v, char *buf, int pad, int base) {
    static const char hex[] = "0123456789ABCDEF";
    char tmp[16];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < 15) { tmp[n++] = hex[v % (uint32_t)base]; v /= (uint32_t)base; }
    while (n < pad && n < 15) tmp[n++] = '0';
    int i = 0;
    while (n > 0) buf[i++] = tmp[--n];
    buf[i] = 0;
}

static void rf_itoa_buf(int32_t v, char *buf) {
    if (v < 0) {
        buf[0] = '-';
        rf_utoa_buf((uint32_t)(-(int64_t)v), buf + 1, 0, 10);
    } else {
        rf_utoa_buf((uint32_t)v, buf, 0, 10);
    }
}

static uint32_t rf_rand(rf_state_t *s) {
    uint32_t x = s->rng ? s->rng : 0x1337CAFEu;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s->rng = x;
    return x;
}

/* Color math (24-bit RGB -> RGB565 with fast alpha blending) */
static inline uint16_t c565(uint32_t rgb) {
    return (uint16_t)((((rgb >> 16) & 0xF8u) << 8) | (((rgb >> 8) & 0xFCu) << 3) | ((rgb & 0xF8u) >> 3));
}

static inline uint32_t c_lerp(uint32_t a, uint32_t b, int t256) {
    if (t256 <= 0) return a;
    if (t256 >= 256) return b;
    uint32_t ar = (a >> 16) & 0xFF, ag = (a >> 8) & 0xFF, ab = a & 0xFF;
    uint32_t br = (b >> 16) & 0xFF, bg = (b >> 8) & 0xFF, bb = b & 0xFF;
    uint32_t r = ar + (((int)br - (int)ar) * t256 >> 8);
    uint32_t g = ag + (((int)bg - (int)ag) * t256 >> 8);
    uint32_t bl = ab + (((int)bb - (int)ab) * t256 >> 8);
    return (r << 16) | (g << 8) | bl;
}

static inline uint16_t blend565(uint16_t dst, uint16_t src, int a256) {
    if (a256 >= 255) return src;
    if (a256 <= 0) return dst;
    uint32_t dr = (dst >> 11) & 31, dg = (dst >> 5) & 63, db = dst & 31;
    uint32_t sr = (src >> 11) & 31, sg = (src >> 5) & 63, sb = src & 31;
    uint32_t r = dr + (((int)sr - (int)dr) * a256 >> 8);
    uint32_t g = dg + (((int)sg - (int)dg) * a256 >> 8);
    uint32_t b = db + (((int)sb - (int)db) * a256 >> 8);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t blend_rgb(uint16_t dst, uint32_t rgb, int a256) {
    return blend565(dst, c565(rgb), a256);
}

static int pulse_wave(uint32_t t_ms, uint32_t period_ms) {
    uint32_t p = (t_ms % period_ms) * 512u / period_ms;
    return (p < 256u) ? (int)p : (int)(511u - p);
}

/* Exact 6 themes mirrored from R36S ry@nOS v4.2 */
typedef struct {
    const char *name;
    uint32_t bg_top, bg_bot;
    uint32_t title_l, title_r;
    uint32_t win_bg;     int win_a;
    uint32_t bar_bg;     int bar_a;
    uint32_t dock_bg;    int dock_a;
    uint32_t menu_bg;    int menu_a;
    uint32_t tile_bg;    int tile_a;
    uint32_t border;     int border_a;
    uint32_t text, sub, dim;
    uint32_t gold, green, red, accent;
    uint32_t play_l, play_r, play_fg;
} rf_palette_t;

static const rf_palette_t kPalettes[RF_THEME_COUNT] = {
    { "Tigger ka fone",
      0x008080, 0x005256, 0x0E2A6E, 0x1D6FB8,
      0x0A1E24, 214, 0x06121A, 236, 0x082026, 232, 0x0C222A, 246, 0x0C222A, 206,
      0x7DD3FC, 180, 0xFFFFFF, 0xD8ECEE, 0x90B8BE,
      0xFBBF24, 0x34D399, 0xF87171, 0x38BDF8,
      0xF59E0B, 0xF97316, 0x111827 },
    { "Tigger",
      0x0A3540, 0x05181E, 0x0A3540, 0x1D7888,
      0x06191F, 198, 0x041217, 228, 0x06181E, 224, 0x082026, 244, 0x061C22, 196,
      0x99F6E4, 175, 0xFFFFFF, 0xD8ECEE, 0x98C4C8,
      0xFBBF24, 0x34D399, 0xF87171, 0x2DD4BF,
      0xFBBF24, 0xF97316, 0x111827 },
    { "Midnight Glass",
      0x070B16, 0x111A3A, 0x171F4A, 0x2A3E82,
      0x0B1122, 220, 0x070B18, 238, 0x0B1224, 234, 0x0F172E, 248, 0x0C1328, 212,
      0xA5B4FC, 175, 0xF8FAFC, 0xCBD5E1, 0x94A3B8,
      0xFBBF24, 0x2DD4BF, 0xFB7185, 0x818CF8,
      0xFBBF24, 0xFB923C, 0x0F172A },
    { "Vapor Sunset",
      0x1A0A35, 0x4C1359, 0x4C1359, 0xC02678,
      0x1A0B2E, 214, 0x140724, 234, 0x1B0C2E, 232, 0x220F3A, 246, 0x1E0D34, 208,
      0xF472B6, 190, 0xFFF1F2, 0xFBCFE8, 0xD8B4FE,
      0xFDE047, 0x22D3EE, 0xFB7185, 0xF472B6,
      0xFDE047, 0xF472B6, 0x1A0A35 },
    { "Pine",
      0x204c3d,0x0f3028,0x22624c,0x418467,
      0x102e27,244,0x0b251f,248,0x0c271f,252,0x102e27,254,0x234c40,238,
      0xa9d4ac,150,0xfff8df,0xd9efdc,0xabcab6,
      0xffcf87,0x94dbad,0xff9883,0xb2e5c6,
      0xe5f2ca,0xa3d9ad,0x12271d },
    { "Pokemon Dex",
      0xC91D2A, 0xE8EDF2, 0xB91C1C, 0xEF4444,
      0x141923, 228, 0x11131C, 242, 0x181D2A, 240, 0x111620, 248, 0x141923, 228,
      0xFACC15, 200, 0xF8FAFC, 0xE2E8F0, 0xFCA5A5,
      0xFACC15, 0x4ADE80, 0xFB7185, 0xFACC15,
      0xEF4444, 0xFACC15, 0x111827 },
};

const char *rf_theme_name(rf_theme_t t) {
    if ((unsigned)t >= RF_THEME_COUNT) t = RF_THEME_TEAL;
    return kPalettes[t].name;
}

/* Crisp hand-crafted 16x16 pixel sprites */
static const char *const kBanana[16] = {
    "...........OO...",
    "..........OSSO..",
    "..........OSSO..",
    ".........OYYO...",
    ".........OYLO...",
    "........OYYLO...",
    "........OYYYO...",
    ".......OYYLYO...",
    "......OYYLYO....",
    ".....OYYLYDO....",
    "....OYYYDDO.....",
    "..OOYYYDDO......",
    ".OSYYYDDO.......",
    ".OOYDDOO........",
    "..OOOO..........",
    "................",
};

static const char *const kSprPhone[16] = {
    "................",
    "..OOOOO.........",
    ".OGGGGGO........",
    ".OGLGGGO........",
    ".OGGGGGO........",
    "..OGGOO.........",
    "...OGGO.........",
    "...OGGGO........",
    "....OGGGO.......",
    ".....OGGGO......",
    "......OGGGGOO...",
    "......OGGGGGGO..",
    ".......OGGLGGO..",
    "........OGGGGO..",
    ".........OOOO...",
    "................",
};

static const char *const kSprMsg[16] = {
    "................",
    "................",
    ".OOOOOOOOOOOOOO.",
    "OWWWWWWWWWWWWWWO",
    "OWCWWWWWWWWWWCWO",
    "OWWCWWWWWWWWCWWO",
    "OWWWCWWWWWWCWWWO",
    "OWWWWCWWWWCWWWWO",
    "OWWWWWCCCCWWWWWO",
    "OWWWWWWWWWWWWWWO",
    "OWWSSSSSSSSSSWWO",
    "OWWWWWWWWWWWWWWO",
    "OWWWWWWWWWWWWWWO",
    ".OOOOOOOOOOOOOO.",
    "................",
    "................",
};

static const char *const kSprClock[16] = {
    ".....OOOOOO.....",
    "...OOWWWWWWOO...",
    "..OWWBBBBBBWWO..",
    ".OWBWWBWWWWBWWO.",
    ".OWBWWWWWWWBBWO.",
    "OWWWWWWBWWWWWWWO",
    "OWWWWWWBWWWWWWWO",
    "OWBWWWWBWWWWWBWO",
    "OWWWWWWRRWWWWWWO",
    "OWWWWWWWWRRWWWWO",
    "OWWWWWWWWWRRWWWO",
    ".OWBWWWWWWWWBWO.",
    ".OWBWWWWWWWWBWO.",
    "..OWWBBBBBBWWO..",
    "...OOWWWWWWOO...",
    ".....OOOOOO.....",
};

static const char *const kSprCalc[16] = {
    "..OOOOOOOOOOOO..",
    ".OSSSSSSSSSSSSO.",
    ".OSBBBBBBBBBBSO.",
    ".OSBGGGGGGBBBSO.",
    ".OSBGGGGGGBBBSO.",
    ".OSBBBBBBBBBBSO.",
    ".OSBWWBWWBYBBSO.",
    ".OSBWWBWWBYBBSO.",
    ".OSBBBBBBBBBBSO.",
    ".OSBWWBWWBYBBSO.",
    ".OSBWWBWWBYBBSO.",
    ".OSBBBBBBBBBBSO.",
    ".OSBWWBWWBGBBSO.",
    ".OSBWWBWWBGBBSO.",
    ".OSSSSSSSSSSSSO.",
    "..OOOOOOOOOOOO..",
};

static const char *const kSprTorch[16] = {
    "......OOOO......",
    "....OOYYYYOO....",
    "...OYYWWWWYYO...",
    "...OYYWWWWYYO...",
    "...OYYYYYYYYO...",
    "....OCCCCCCOO...",
    "....OCCCCCCOO...",
    ".....OLLLLOO....",
    ".....OLLLLOO....",
    ".....OLLRROO....",
    ".....OLLLLOO....",
    ".....OLLLLOO....",
    ".....OLLLLOO....",
    ".....OLLLLOO....",
    ".....OOOOOOO....",
    "................",
};

static const char *const kSprVibe[16] = {
    "................",
    "..C..OOOOOO..C..",
    ".C..OSSSSSSO..C.",
    "C...OSBBBBBO...C",
    ".C..OSBCCCBO..C.",
    "..C.OSBCCCBO.C..",
    ".C..OSBBBBBO..C.",
    "C...OSWWWWWO...C",
    ".C..OSWGWGYO..C.",
    "..C.OSWWWWWO.C..",
    ".C..OSSSSSSO..C.",
    "C...OSSRSSSO...C",
    ".C..OSSSSSSO..C.",
    "..C..OOOOOO..C..",
    "................",
    "................",
};

static const char *const kSprSliders[16] = {
    "................",
    "..O..O...O...O..",
    "..C..B...B...B..",
    "..C.OYYO.B...B..",
    "..C.OYYO.B...B..",
    "..C..B..OCCO.B..",
    "..C..B..OCCO.B..",
    ".ORO.B...B...B..",
    ".ORO.B...B..OGO.",
    "..B..B...B..OGO.",
    "..B..B...B...B..",
    "..B.OGGO.B...B..",
    "..B.OGGO.B...B..",
    "..B..B...B...B..",
    "..O..O...O...O..",
    "................",
};

static const char *const kSprChip[16] = {
    "................",
    "...O.O.O.O.O....",
    "..OOOOOOOOOOO...",
    ".OOBBBBBBBBBOO..",
    "OOOBWCCCCWWBOOO.",
    ".OOBWGGGGWWBOO..",
    "OOOBWGGGGWWBOOO.",
    ".OOBWYYYYWWBOO..",
    "OOOBWCCCCWWBOOO.",
    ".OOBWCCCCWWBOO..",
    "OOOBBBBBBBBBOOO.",
    ".OOBBBBBBBBBOO..",
    "..OOOOOOOOOOO...",
    "...O.O.O.O.O....",
    "................",
    "................",
};

static const char *const kSpr2048[16] = {
    "..OOOOOOOOOOOO..",
    ".OYYYYYOCCCCCCO.",
    ".OYWWWYOCWWWWCO.",
    ".OYYYYYOCCCCCCO.",
    ".OYYYYYOCCCCCCO.",
    ".OYYYYYOCCCCCCO.",
    ".OOOOOOOOOOOOOO.",
    ".OCCCCCOYYYYYYO.",
    ".OCWWWCOYWWWWYO.",
    ".OCCCCCOYYYYYYO.",
    ".OCCCCCOYYYYYYO.",
    ".ORRRRRROGGGGGO.",
    ".ORWWWROGWGGWGO.",
    ".ORRRRRROGGGGGO.",
    ".ORRRRRROGGGGGO.",
    "..OOOOOOOOOOOO..",
};

static const char *const kSprTTT[16] = {
    "................",
    ".....O....O.....",
    ".R.R.O.CC.O.....",
    "..R..OC..CO.....",
    ".R.R.O.CC.O.....",
    ".OOOOOOOOOOOOOO.",
    ".....O....O.R.R.",
    ".CC..O.R.RO..R..",
    "C..C.O..R.O.R.R.",
    ".CC..O.R.RO.....",
    ".OOOOOOOOOOOOOO.",
    ".....O....O.CC..",
    ".....O.R.ROC..C.",
    ".....O..R.O.CC..",
    ".....O.R.RO.....",
    "................",
};

static uint32_t sprite_color(char ch) {
    switch (ch) {
        case 'O': return 0x111827;
        case 'W': return 0xF8FAFC;
        case 'B': return 0x334155;
        case 'S': return 0xCBD5E1;
        case 'L': return 0x64748B;
        case 'G': return 0x4ADE80;
        case 'Y': return 0xFACC15;
        case 'C': return 0x38BDF8;
        case 'R': return 0xEF4444;
        default:  return 0xFFFFFFFFu;
    }
}

typedef struct {
    const char *name;
    const char *short_name;
    const char *tag;
    const char *desc1;
    const char *desc2;
    const uint16_t *rgb;
    const uint16_t *mask;
    const char *const *sprite;
    uint32_t accent;
} rf_app_meta_t;

static const rf_app_meta_t kApps[RF_APP_COUNT] = {
    { "Phone",    "Phone",  "DIAL", "T9, Favs & Recents", "Calls need S30+ OS",  NULL,             NULL,             kSprPhone,   0x4ADE80 },
    { "Messages", "Msgs",   "SMS",  "Nokia-style inbox",  "Live SMS in S30+ OS", NULL,             NULL,             kSprMsg,     0x38BDF8 },
    { "Games",    "Games",  "S30+", "Original games",    "Stock OS required",  icon_snake_rgb,   icon_snake_mask,  NULL,        0xFBBF24 },
    { "Clock",    "Clock",  "TIME", "Live clock, SW &",   "25:00 focus timer",   NULL,             NULL,             kSprClock,   0xFB923C },
    { "Calc",     "Calc",   "MATH", "Keypad calculator",  "0-9 + - x / =",       NULL,             NULL,             kSprCalc,    0x2DD4BF },
    { "Torch",    "Torch",  "HW",   "SC2720 LED sink",    "0x40608DF4 ADI",      NULL,             NULL,             kSprTorch,   0xFDE047 },
    { "Settings", "Prefs",  "UI",   "Themes, Bright,",    "Auto-lock & Tools",   NULL,             NULL,             kSprSliders, 0xF472B6 },
    { "SysInfo",  "Info",   "SYS",  "Chip, eFuse & DRAM", "NAND 100% safe",      NULL,             NULL,             kSprChip,    0x818CF8 },
    /* Sub-apps */
    { "Snake II", "Snake",  "GAME", "Wrap-around arena",  "D-pad / 2-4-6-8",     icon_snake_rgb,   icon_snake_mask,  NULL,        0x34D399 },
    { "Tetris",   "Tetris", "GAME", "Classic 10x15",      "OK/5 rot, 8 drop",    icon_tetris_rgb,  icon_tetris_mask, NULL,        0x38BDF8 },
    { "2048",     "2048",   "GAME", "Slide & merge",      "D-pad / 2-4-6-8",     NULL,             NULL,             kSpr2048,    0xFACC15 },
    { "X and O",  "TTT",    "GAME", "vs Nokia CPU AI",    "D-pad + OK",          NULL,             NULL,             kSprTTT,     0xFB7185 },
    { "Vibe",     "Vibe",   "HW",   "LDO_VIBR motor",     "0x40608E00 ADI",      NULL,             NULL,             kSprVibe,    0xFB7185 },
    { "Keypad",   "Keys",   "DIAG", "4x5 matrix + Power", "Live press map",      icon_keys_rgb,    icon_keys_mask,   NULL,        0x2DD4BF },
    { "Motion",   "Motion", "UI",   "6 ry@nOS palettes",  "Live swap [*]",       icon_themes_rgb,  icon_themes_mask, NULL,        0xF472B6 },
    { "Cover",    "Cover",  "LCD",  "128x160 front view", "GC9104 test",      icon_cover_rgb,   icon_cover_mask,  NULL,        0xFB923C },
};

/* Primitive rasterizers */
static inline void px_blend(uint16_t *fb, unsigned w, unsigned h, int x, int y, uint32_t rgb, int a256) {
    if ((unsigned)x >= w || (unsigned)y >= h) return;
    fb[y * w + x] = blend_rgb(fb[y * w + x], rgb, a256);
}

static inline void px_set(uint16_t *fb, unsigned w, unsigned h, int x, int y, uint16_t col) {
    if ((unsigned)x >= w || (unsigned)y >= h) return;
    fb[y * w + x] = col;
}

static void fill_rect(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, int rw, int rh, uint32_t rgb, int a256) {
    int x1 = x0 + rw, y1 = y0 + rh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;
    if (a256 >= 255) {
        uint16_t c = c565(rgb);
        for (int y = y0; y < y1; y++) {
            uint16_t *row = fb + y * w;
            for (int x = x0; x < x1; x++) row[x] = c;
        }
    } else if (a256 > 0) {
        uint16_t c = c565(rgb);
        for (int y = y0; y < y1; y++) {
            uint16_t *row = fb + y * w;
            for (int x = x0; x < x1; x++) row[x] = blend565(row[x], c, a256);
        }
    }
}

#include "corners.h"
static int edge(int r,int x,int y){
    if(x<0||y<0)return 0;
    if(x>=r||y>=r)return 64;
    return coverage[(r-1)*r*(2*r-1)/6+y*r+x];
}
static void rounded(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int r,uint32_t l,uint32_t right,int alpha,int line){
    if(a<=0||b<=0)return;
    if(r>24)r=24;
    if(2*r>a)r=a/2;
    if(2*r>b)r=b/2;
    if(r<0)r=0;
    for(int j=0;j<b;j++){
        int v=j<b/2?j:b-1-j;
        int margin=v<r?r:(line?1:0);
        if(!line||!v){
            if(l==right)fill_rect(fb,w,h,x+margin,y+j,a-2*margin,1,l,alpha);
            else for(int i=margin;i<a-margin;i++)
                px_blend(fb,w,h,x+i,y+j,c_lerp(l,right,a>1?i*256/(a-1):0),alpha);
        }
        for(int i=0;i<margin;i++){
            int k=edge(r,i,v)-(line?edge(r-1,i-1,v-1):0);
            if(k<=0)continue;
            int t=l!=right&&a>1?i*256/(a-1):0;
            px_blend(fb,w,h,x+i,y+j,t?c_lerp(l,right,t):l,alpha*k/64);
            px_blend(fb,w,h,x+a-1-i,y+j,t?c_lerp(right,l,t):right,alpha*k/64);
        }
    }
}
static void fill_rrect(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int r,uint32_t c,int alpha){
    rounded(fb,w,h,x,y,a,b,r,c,c,alpha,0);
}
static void stroke_rrect(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int r,uint32_t c,int alpha){
    rounded(fb,w,h,x,y,a,b,r,c,c,alpha,1);
}
static void fill_rrect_hgrad(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int r,uint32_t l,uint32_t right,int alpha){
    rounded(fb,w,h,x,y,a,b,r,l,right,alpha,0);
}
static void fill_circle(uint16_t *fb, unsigned w, unsigned h, int cx, int cy, int r, uint32_t rgb, int a256) {
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r2) px_blend(fb, w, h, cx + dx, cy + dy, rgb, a256);
}

static void draw_circle_ring(uint16_t *fb, unsigned w, unsigned h, int cx, int cy, int ro, int ri, uint32_t rgb, int a256) {
    int ro2 = ro * ro, ri2 = ri * ri;
    for (int dy = -ro; dy <= ro; dy++)
        for (int dx = -ro; dx <= ro; dx++) {
            int d = dx * dx + dy * dy;
            if (d <= ro2 && d >= ri2) px_blend(fb, w, h, cx + dx, cy + dy, rgb, a256);
        }
}

static void draw_pokeball(uint16_t *fb, unsigned w, unsigned h, int cx, int cy, int r, int a256) {
    int r2 = r * r;
    int bw = (r >= 6) ? 2 : 1;
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            int d = dx * dx + dy * dy;
            if (d > r2) continue;
            uint32_t col;
            if (d >= (r - 1) * (r - 1)) col = 0x111827;
            else if (dy >= -bw / 2 && dy <= bw / 2) col = 0x111827;
            else if (dy < 0) col = 0xEF4444;
            else col = 0xF8FAFC;
            px_blend(fb, w, h, cx + dx, cy + dy, col, a256);
        }
    int br = (r >= 7) ? 3 : 2;
    fill_circle(fb, w, h, cx, cy, br, 0x111827, a256);
    fill_circle(fb, w, h, cx, cy, br - 1, 0xFFFFFF, a256);
    if (r >= 5) px_blend(fb, w, h, cx - r / 3, cy - r / 2, 0xFCA5A5, a256);
}

static void draw_banana(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, int small) {
    if (small) {
        static const char *const kBan12[12] = {
            "........OO..", ".......OSO..", ".......OYO..", "......OYLO..",
            "......OYYO..", ".....OYYLO..", "....OYYYO...", "...OYYLDO...",
            ".OOYYYDO....", ".OSYDDO.....", "..OOOO......", "............",
        };
        for (int cy = 0; cy < 12; cy++)
            for (int cx = 0; cx < 12; cx++) {
                uint32_t c;
                switch (kBan12[cy][cx]) {
                    case 'O': c = 0x3D2508; break;
                    case 'S': c = 0x6E4218; break;
                    case 'Y': c = 0xFFD93B; break;
                    case 'L': c = 0xFFF39C; break;
                    case 'D': c = 0xE0A81E; break;
                    default: continue;
                }
                px_set(fb, w, h, x0 + cx, y0 + cy, c565(c));
            }
        return;
    }
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            uint32_t c;
            switch (kBanana[y][x]) {
                case 'O': c = 0x3D2508; break;
                case 'S': c = 0x6E4218; break;
                case 'Y': c = 0xFFD93B; break;
                case 'L': c = 0xFFF39C; break;
                case 'D': c = 0xE0A81E; break;
                default: continue;
            }
            px_set(fb, w, h, x0 + x, y0 + y, c565(c));
        }
}

static void banana(uint16_t *fb,unsigned w,unsigned h,int x,int y){
    static const char rows[][14]={"         ##  ","         #g# ","         #y# ","         #wy#","        #wwy#","       #wwyy#","     ##wwyyg#","## ##wwyyyg# ","#g#wwyyyyg#  "," #yyyyygg#   ","  #gggg##    ","   ####      "};
    for(int j=0;j<12;j++)for(int i=0;i<13;i++){
        char k=rows[j][i];
        if(k!=' ')px_set(fb,w,h,x+i-1,y+j-2,c565(k=='#'?0x412331:k=='w'?0xfff5ae:k=='y'?0xffdc24:0xf68c19));
    }
}

static void draw_sprite(uint16_t *fb, unsigned w, unsigned h, const char *const *spr, int x0, int y0, int scale, int a256) {
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            uint32_t c = sprite_color(spr[y][x]);
            if (c == 0xFFFFFFFFu) continue;
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++)
                    px_blend(fb, w, h, x0 + x * scale + sx, y0 + y * scale + sy, c, a256);
        }
}

static void draw_icon(uint16_t *fb, unsigned w, unsigned h, const uint16_t *rgb, const uint16_t *mask, int x0, int y0, int scale) {
    for (int y = 0; y < 16; y++) {
        uint16_t m = mask[y];
        for (int x = 0; x < 16; x++) {
            if (!(m & (1u << (15 - x)))) continue;
            uint16_t col = rgb[y * 16 + x];
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++)
                    px_set(fb, w, h, x0 + x * scale + sx, y0 + y * scale + sy, col);
        }
    }
}

static void draw_app_icon_a(uint16_t *fb, unsigned w, unsigned h, int app, int x0, int y0, int scale, int a256) {
    const rf_app_meta_t *m = &kApps[app];
    if (m->sprite) draw_sprite(fb, w, h, m->sprite, x0, y0, scale, a256);
    else if (a256 >= 255) draw_icon(fb, w, h, m->rgb, m->mask, x0, y0, scale);
    else {
        for (int y = 0; y < 16; y++) {
            uint16_t mask = m->mask[y];
            for (int x = 0; x < 16; x++) {
                if (!(mask & (1u << (15 - x)))) continue;
                uint16_t col = m->rgb[y * 16 + x];
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++) {
                        int px = x0 + x * scale + sx, py = y0 + y * scale + sy;
                        if ((unsigned)px < w && (unsigned)py < h)
                            fb[py * w + px] = blend565(fb[py * w + px], col, a256);
                    }
            }
        }
    }
}

static void draw_app_icon(uint16_t *fb, unsigned w, unsigned h, int app, int x0, int y0, int scale) {
    draw_app_icon_a(fb, w, h, app, x0, y0, scale, 255);
}

/* Text rendering using baked Monocraft fonts */
static void draw_text_sm(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, const char *s, uint32_t rgb) {
    uint16_t c = c565(rgb);
    int cx = x0;
    while (*s) {
        unsigned ch = (unsigned char)*s++;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const uint8_t *bm = font_sm_bits[ch - 0x20];
        for (int y = 0; y < FONT_SM_H; y++) {
            uint8_t row = bm[y];
            for (int x = 0; x < FONT_SM_W; x++)
                if (row & (0x80u >> x)) px_set(fb, w, h, cx + x, y0 + y, c);
        }
        cx += FONT_SM_W;
    }
}

static void draw_text_md(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, const char *s, uint32_t rgb) {
    uint16_t c = c565(rgb);
    int cx = x0;
    while (*s) {
        unsigned ch = (unsigned char)*s++;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const uint8_t *bm = font_md_bits[ch - 0x20];
        for (int y = 0; y < FONT_MD_H; y++) {
            uint8_t row = bm[y];
            for (int x = 0; x < FONT_MD_W; x++)
                if (row & (0x80u >> x)) px_set(fb, w, h, cx + x, y0 + y, c);
        }
        cx += FONT_MD_W;
    }
}

static void draw_text_lg_sc(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, const char *s, uint32_t rgb, int sc) {
    uint16_t c = c565(rgb);
    int cx = x0;
    while (*s) {
        unsigned ch = (unsigned char)*s++;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const uint16_t *bm = font_lg_bits[ch - 0x20];
        for (int y = 0; y < FONT_LG_H; y++) {
            uint16_t row = bm[y];
            for (int x = 0; x < FONT_LG_W; x++)
                if (row & (1u << (FONT_LG_W - 1 - x))) {
                    for (int sy = 0; sy < sc; sy++)
                        for (int sx = 0; sx < sc; sx++)
                            px_set(fb, w, h, cx + x * sc + sx, y0 + y * sc + sy, c);
                }
        }
        cx += FONT_LG_W * sc;
    }
}

static void draw_text_lg(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, const char *s, uint32_t rgb) {
    draw_text_lg_sc(fb, w, h, x0, y0, s, rgb, 1);
}

static void draw_text_sm_c(uint16_t *fb, unsigned w, unsigned h, int cx, int y0, const char *s, uint32_t rgb) {
    draw_text_sm(fb, w, h, cx - (rf_strlen(s) * FONT_SM_W) / 2, y0, s, rgb);
}

static void draw_text_md_c(uint16_t *fb, unsigned w, unsigned h, int cx, int y0, const char *s, uint32_t rgb) {
    draw_text_md(fb, w, h, cx - (rf_strlen(s) * FONT_MD_W) / 2, y0, s, rgb);
}

static void draw_text_lg_c(uint16_t *fb, unsigned w, unsigned h, int cx, int y0, const char *s, uint32_t rgb) {
    draw_text_lg(fb, w, h, cx - (rf_strlen(s) * FONT_LG_W) / 2, y0, s, rgb);
}

static void draw_text_big_c(uint16_t *fb, unsigned w, unsigned h, int cx, int y0, const char *s, uint32_t rgb, int sc) {
    draw_text_lg_sc(fb, w, h, cx - (rf_strlen(s) * FONT_LG_W * sc) / 2, y0, s, rgb, sc);
}

static void draw_ka_glyph(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, uint32_t rgb) {
    for (int y = 0; y < GLYPH_KA_H; y++)
        for (int x = 0; x < GLYPH_KA_W; x++) {
            int a = glyph_ka_alpha[y][x];
            if (a > 24) px_blend(fb, w, h, x0 + x, y0 + y, rgb, a);
        }
}

static void draw_window_lights(uint16_t *fb, unsigned w, unsigned h, rf_theme_t theme, int x0, int cy) {
    if (theme == RF_THEME_POKEMON) {
        fill_circle(fb, w, h, x0 + 5, cy, 5, 0xF8FAFC, 255);
        fill_circle(fb, w, h, x0 + 5, cy, 4, 0x0EA5E9, 255);
        fill_circle(fb, w, h, x0 + 4, cy - 1, 2, 0xBAE6FD, 255);
        fill_circle(fb, w, h, x0 + 15, cy - 1, 2, 0xEF4444, 255);
        fill_circle(fb, w, h, x0 + 22, cy - 1, 2, 0xFACC15, 255);
        fill_circle(fb, w, h, x0 + 29, cy - 1, 2, 0x4ADE80, 255);
    } else {
        fill_circle(fb, w, h, x0 + 3,  cy, 3, 0xFF5F56, 255);
        fill_circle(fb, w, h, x0 + 12, cy, 3, 0xFFBD2E, 255);
        fill_circle(fb, w, h, x0 + 21, cy, 3, 0x27C93F, 255);
    }
}

/* Signature backdrops for all 6 themes */
static void draw_backdrop(uint16_t *fb, unsigned w, unsigned h, rf_theme_t theme, uint32_t t_ms) {
    const rf_palette_t *p = &kPalettes[theme];
    if (theme == RF_THEME_TIGGER) {
        for (unsigned y = 0; y < h; y++) {
            unsigned sy = (y * TIGGER_WP_H) / h;
            if (sy >= TIGGER_WP_H) sy = TIGGER_WP_H - 1;
            const uint16_t *srow = tigger_wp_rgb + sy * TIGGER_WP_W;
            uint16_t *drow = fb + y * w;
            for (unsigned x = 0; x < w; x++) {
                unsigned sx = (x * TIGGER_WP_W) / w;
                if (sx >= TIGGER_WP_W) sx = TIGGER_WP_W - 1;
                drow[x] = blend_rgb(srow[sx], 0x052830, 74);
            }
        }
        return;
    }
    if (theme == RF_THEME_POKEMON) {
        unsigned mid = h / 2;
        unsigned belt = (h <= 160) ? 10 : 18;
        for (unsigned y = 0; y < mid; y++) {
            uint16_t c = c565(c_lerp(0xB81422, 0xDC2626, (int)((y * 256) / (mid ? mid : 1))));
            uint16_t *row = fb + y * w;
            for (unsigned x = 0; x < w; x++) row[x] = c;
        }
        for (unsigned y = mid; y < h; y++) {
            uint16_t c = c565(c_lerp(0xF8FAFC, 0xCBD5E1, (int)(((y - mid) * 256) / (h - mid))));
            uint16_t *row = fb + y * w;
            for (unsigned x = 0; x < w; x++) row[x] = c;
        }
        int wr = (h <= 160) ? 10 : 14;
        for (int wy = 24; wy < (int)mid - 10; wy += wr * 3)
            for (int wx = 20; wx < (int)w; wx += wr * 3) {
                draw_circle_ring(fb, w, h, wx, wy, wr, wr - 2, 0xFCA5A5, 56);
                fill_rect(fb, w, h, wx - wr, wy - 1, wr * 2, 2, 0xFCA5A5, 52);
                fill_circle(fb, w, h, wx, wy, 3, 0xFCA5A5, 60);
            }
        fill_rect(fb, w, h, 0, (int)(mid - belt / 2), (int)w, (int)belt, 0x111827, 255);
        int gr = (h <= 160) ? 20 : 34;
        fill_circle(fb, w, h, (int)w / 2, (int)mid, gr, 0x111827, 255);
        fill_circle(fb, w, h, (int)w / 2, (int)mid, gr - ((h <= 160) ? 5 : 8), 0xF8FAFC, 255);
        draw_circle_ring(fb, w, h, (int)w / 2, (int)mid, gr - ((h <= 160) ? 8 : 13), gr - ((h <= 160) ? 9 : 14), 0xCBD5E1, 220);
        return;
    }
    for (unsigned y = 0; y < h; y++) {
        uint16_t c = c565(c_lerp(p->bg_top, p->bg_bot, (int)((y * 256) / (h ? h : 1))));
        uint16_t *row = fb + y * w;
        for (unsigned x = 0; x < w; x++) row[x] = c;
    }
    if (theme == RF_THEME_TEAL) {
        for (unsigned y = 0; y < h; y += 4)
            for (unsigned x = (y & 4) ? 2 : 0; x < w; x += 4)
                px_blend(fb, w, h, (int)x, (int)y, 0xFFFFFF, 26);
    } else if (theme == RF_THEME_MIDNIGHT) {
        fill_circle(fb, w, h, (int)w / 4, (int)h / 3, (int)w / 2, 0x4338CA, 54);
        fill_circle(fb, w, h, (int)(w * 3) / 4, (int)(h * 2) / 3, (int)w / 2, 0x0EA5E9, 38);
        uint32_t seed = 0x9E3779B9u;
        for (int i = 0; i < 42; i++) {
            seed = seed * 1664525u + 1013904223u;
            int sx = (int)((seed >> 16) % w);
            int sy = (int)((seed >> 8) % h);
            int tw = 110 + (int)((t_ms / 180 + (uint32_t)i * 7) % 120);
            px_blend(fb, w, h, sx, sy, (i & 3) == 0 ? 0xA5B4FC : 0xFFFFFF, tw);
        }
    } else if (theme == RF_THEME_VAPOR) {
        int hor = (int)(h * 58) / 100;
        int sr = (h <= 160) ? 28 : 48;
        int scx = (int)w / 2, scy = hor - sr / 4;
        for (int dy = -sr; dy <= sr; dy++) {
            int py = scy + dy;
            if (py >= hor || py < 0) continue;
            if (dy > 0 && ((dy / 5) & 1)) continue;
            uint32_t scol = c_lerp(0xFDE047, 0xEC4899, ((dy + sr) * 256) / (2 * sr));
            for (int dx = -sr; dx <= sr; dx++)
                if (dx * dx + dy * dy <= sr * sr) px_blend(fb, w, h, scx + dx, py, scol, 222);
        }
        fill_rect(fb, w, h, 0, hor, (int)w, (int)h - hor, 0x160526, 200);
        for (int y = hor; y < (int)h; y += (y - hor) / 4 + 4)
            fill_rect(fb, w, h, 0, y, (int)w, 1, 0xE879F9, 138);
        for (int k = -5; k <= 5; k++) {
            int bx = scx + k * ((int)w / 4);
            for (int y = hor; y < (int)h; y++) {
                int t = ((y - hor) * 256) / ((int)h - hor + 1);
                int lx = scx + (((bx - scx) * t) >> 8);
                px_blend(fb, w, h, lx, y, 0x22D3EE, 125);
            }
        }
    } else if (theme == RF_THEME_GAMEBOY) {
        for (unsigned y = 0; y < h; y += 3) fill_rect(fb, w, h, 0, (int)y, (int)w, 1, 0x0F380F, 26);
        for (unsigned x = 0; x < w; x += 3) fill_rect(fb, w, h, (int)x, 0, 1, (int)h, 0x0F380F, 18);
    }
}

void rf_render_wallpaper(rf_theme_t theme, uint16_t *fb, unsigned w, unsigned h) {
    const rf_palette_t *p = &kPalettes[theme];
    draw_backdrop(fb, w, h, theme, 0);
    if (w <= 160) {
        fill_rect(fb, w, h, 0, 0, (int)w, 16, p->bar_bg, 210);
        draw_banana(fb, w, h, 2, 2, 1);
        draw_text_sm(fb, w, h, 16, 3, ":)", p->text);
        draw_text_sm(fb, w, h, (int)w - 44, 3, "Tig", p->text);
        draw_text_sm(fb, w, h, (int)w - 16, 3, "<3", theme == RF_THEME_GAMEBOY ? p->gold : 0xFB7185);
        return;
    }
    fill_rect(fb, w, h, 0, 0, (int)w, 22, p->bar_bg, 210);
    fill_rect(fb, w, h, 0, 21, (int)w, 1, p->border, 95);
    draw_banana(fb, w, h, 4, 3, 0);
    draw_text_sm(fb, w, h, 22, 6, ":)", p->text);
    if (theme == RF_THEME_POKEMON) {
        draw_pokeball(fb, w, h, (int)w / 2 - 36, 11, 5, 255);
        draw_pokeball(fb, w, h, (int)w / 2 + 36, 11, 5, 255);
    }
    draw_text_sm(fb, w, h, (int)w / 2 - 23, 6,  "Tig", p->text);
    draw_text_sm(fb, w, h, (int)w / 2 + 7, 6, "<3", theme == RF_THEME_GAMEBOY ? p->gold : 0xFB7185);
    fill_rrect(fb, w, h, 46, (int)h - 46, 148, 22, 11, p->dock_bg, 200);
    stroke_rrect(fb, w, h, 46, (int)h - 46, 148, 22, 11, p->border, 150);
    draw_text_sm(fb, w, h, 70, (int)h - 40, "Tig", p->text);
    draw_ka_glyph(fb, w, h, 98, (int)h - 41, p->text);
    draw_text_sm(fb, w, h, 98 + GLYPH_KA_W + 4, (int)h - 40, "Flip", p->gold);
}

/* Wall-clock helpers */
void rf_set_clock(rf_state_t *s, int hh, int mm, int ss, int dd, int mo, int yyyy, int dow) {
    if (hh < 0 || hh > 23) hh = 12;
    if (mm < 0 || mm > 59) mm = 0;
    if (ss < 0 || ss > 59) ss = 0;
    if (dd < 1 || dd > 31) dd = 1;
    if (mo < 1 || mo > 12) mo = 1;
    if (dow < 0 || dow > 6) dow = 0;
    s->has_clock = 1;
    s->base_sec_of_day = hh * 3600 + mm * 60 + ss;
    s->base_day = dd; s->base_month = mo; s->base_year = yyyy; s->base_dow = dow;
    s->clock_sync_ms = s->time_ms;
}

static void get_clock(const rf_state_t *s, int *hh, int *mm, int *ss, int *dow) {
    uint32_t elapsed = (s->time_ms - s->clock_sync_ms) / 1000u;
    if (s->has_clock) {
        uint32_t tot = (uint32_t)s->base_sec_of_day + elapsed;
        uint32_t day_add = tot / 86400u;
        tot %= 86400u;
        if (hh) *hh = (int)(tot / 3600u);
        if (mm) *mm = (int)((tot % 3600u) / 60u);
        if (ss) *ss = (int)(tot % 60u);
        if (dow) *dow = (s->base_dow + (int)day_add) % 7;
    } else {
        uint32_t tot = elapsed;
        if (hh) *hh = (int)((tot / 3600u) % 24u);
        if (mm) *mm = (int)((tot % 3600u) / 60u);
        if (ss) *ss = (int)(tot % 60u);
        if (dow) *dow = 0;
    }
}

static void fmt_hhmm(const rf_state_t *s, char *out) {
    int hh, mm;
    get_clock(s, &hh, &mm, NULL, NULL);
    char b1[4], b2[4];
    rf_utoa_buf((uint32_t)hh, b1, 2, 10);
    rf_utoa_buf((uint32_t)mm, b2, 2, 10);
    out[0] = b1[0]; out[1] = b1[1]; out[2] = ':'; out[3] = b2[0]; out[4] = b2[1]; out[5] = 0;
}

static void fmt_mmss(uint32_t ms, char *out) {
    uint32_t sec = ms / 1000u;
    uint32_t mm = (sec / 60u) % 100u, ss = sec % 60u;
    char b1[4], b2[4];
    rf_utoa_buf(mm, b1, 2, 10); rf_utoa_buf(ss, b2, 2, 10);
    out[0] = b1[0]; out[1] = b1[1]; out[2] = ':'; out[3] = b2[0]; out[4] = b2[1]; out[5] = 0;
}

static void fmt_date(const rf_state_t *s, char *out) {
    static const char *const kDow[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *const kMon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (!s->has_clock) { rf_strcpy(out, "DRAM Live Session", 24); return; }
    int dow; get_clock(s, NULL, NULL, NULL, &dow);
    char db[4]; rf_utoa_buf((uint32_t)s->base_day, db, 2, 10);
    const char *dn = kDow[dow % 7];
    const char *mn = kMon[(s->base_month - 1) % 12];
    int k = 0;
    for (int i = 0; dn[i]; i++) out[k++] = dn[i];
    out[k++] = ' '; out[k++] = db[0]; out[k++] = db[1]; out[k++] = ' ';
    for (int i = 0; mn[i]; i++) out[k++] = mn[i];
    out[k] = 0;
}

/* Haptics helper */
static void trigger_vibe(rf_state_t *s, int dur_ms) {
    s->vibe_active = 1;
    s->vibe_until_ms = s->time_ms + (uint32_t)dur_ms;
    if (s->ops.set_vibe) s->ops.set_vibe(1);
}

/* Snake II */
static void snake_spawn_food(rf_state_t *s) {
    for (int tries = 0; tries < 64; tries++) {
        int fx = (int)(rf_rand(s) % SNAKE_COLS);
        int fy = (int)(rf_rand(s) % SNAKE_ROWS);
        int hit = 0;
        for (int i = 0; i < s->snake_len; i++)
            if (s->snake_x[i] == fx && s->snake_y[i] == fy) { hit = 1; break; }
        if (!hit) { s->snake_food_x = fx; s->snake_food_y = fy; return; }
    }
    s->snake_food_x = 3; s->snake_food_y = 3;
}

static void snake_reset(rf_state_t *s) {
    s->snake_len = 4; s->snake_dir = 0; s->snake_next_dir = 0;
    for (int i = 0; i < 4; i++) { s->snake_x[i] = (uint8_t)(8 - i); s->snake_y[i] = 6; }
    s->snake_score = 0; s->snake_over = 0; s->snake_tick_ms = s->time_ms;
    snake_spawn_food(s);
}

static void snake_step(rf_state_t *s) {
    if (s->snake_over) return;
    s->snake_dir = s->snake_next_dir;
    int nx = s->snake_x[0], ny = s->snake_y[0];
    if (s->snake_dir == 0) nx++;
    else if (s->snake_dir == 1) ny++;
    else if (s->snake_dir == 2) nx--;
    else ny--;
    if (nx < 0) nx = SNAKE_COLS - 1;
    if (nx >= SNAKE_COLS) nx = 0;
    if (ny < 0) ny = SNAKE_ROWS - 1;
    if (ny >= SNAKE_ROWS) ny = 0;
    for (int i = 0; i < s->snake_len; i++) {
        if (s->snake_x[i] == nx && s->snake_y[i] == ny) {
            s->snake_over = 1;
            if (s->snake_score > s->snake_best) s->snake_best = s->snake_score;
            trigger_vibe(s, 120);
            return;
        }
    }
    int ate = (nx == s->snake_food_x && ny == s->snake_food_y);
    int top = ate ? (s->snake_len < SNAKE_MAX ? s->snake_len : SNAKE_MAX - 1) : s->snake_len - 1;
    for (int i = top; i > 0; i--) { s->snake_x[i] = s->snake_x[i - 1]; s->snake_y[i] = s->snake_y[i - 1]; }
    s->snake_x[0] = (uint8_t)nx; s->snake_y[0] = (uint8_t)ny;
    if (ate) {
        if (s->snake_len < SNAKE_MAX) s->snake_len++;
        s->snake_score += 10;
        if (s->snake_score > s->snake_best) s->snake_best = s->snake_score;
        snake_spawn_food(s);
        trigger_vibe(s, 35);
    }
}

/* Tetris */
static const uint16_t kTetShapes[7][4] = {
    { 0x4567, 0x26AE, 0x89AB, 0x159D },
    { 0x1256, 0x1256, 0x1256, 0x1256 },
    { 0x1456, 0x1569, 0x4569, 0x1459 },
    { 0x1245, 0x156A, 0x5689, 0x0459 },
    { 0x0156, 0x2569, 0x459A, 0x1458 },
    { 0x0456, 0x1259, 0x456A, 0x1589 },
    { 0x2456, 0x159A, 0x4568, 0x0159 },
};
static const uint32_t kTetCols[7] = {
    0x22D3EE, 0xFACC15, 0xC084FC, 0x4ADE80, 0xFB7185, 0x60A5FA, 0xFB923C
};

static int tet_fits(const rf_state_t *s, int piece, int rot, int px, int py) {
    uint16_t mask = kTetShapes[piece][rot & 3];
    for (int i = 0; i < 4; i++) {
        int c = (mask >> (i * 4)) & 0xF;
        int x = px + (c & 3), y = py + (c >> 2);
        if (x < 0 || x >= TET_COLS || y >= TET_ROWS) return 0;
        if (y >= 0 && s->tet_board[y][x]) return 0;
    }
    return 1;
}

static void tet_spawn(rf_state_t *s) {
    s->tet_piece = s->tet_next;
    s->tet_next = (int)(rf_rand(s) % 7);
    s->tet_rot = 0; s->tet_x = 3; s->tet_y = -1;
    if (!tet_fits(s, s->tet_piece, s->tet_rot, s->tet_x, 0)) s->tet_over = 1;
}

static void tet_reset(rf_state_t *s) {
    for (int y = 0; y < TET_ROWS; y++)
        for (int x = 0; x < TET_COLS; x++) s->tet_board[y][x] = 0;
    s->tet_score = 0; s->tet_lines = 0; s->tet_over = 0;
    s->tet_next = (int)(rf_rand(s) % 7);
    s->tet_tick_ms = s->time_ms;
    tet_spawn(s);
}

static void tet_lock_and_clear(rf_state_t *s) {
    uint16_t mask = kTetShapes[s->tet_piece][s->tet_rot & 3];
    for (int i = 0; i < 4; i++) {
        int c = (mask >> (i * 4)) & 0xF;
        int x = s->tet_x + (c & 3), y = s->tet_y + (c >> 2);
        if (y >= 0 && y < TET_ROWS && x >= 0 && x < TET_COLS)
            s->tet_board[y][x] = (uint8_t)(s->tet_piece + 1);
    }
    int cleared = 0;
    for (int y = TET_ROWS - 1; y >= 0; y--) {
        int full = 1;
        for (int x = 0; x < TET_COLS; x++) if (!s->tet_board[y][x]) { full = 0; break; }
        if (full) {
            cleared++;
            for (int yy = y; yy > 0; yy--)
                for (int x = 0; x < TET_COLS; x++) s->tet_board[yy][x] = s->tet_board[yy - 1][x];
            for (int x = 0; x < TET_COLS; x++) s->tet_board[0][x] = 0;
            y++;
        }
    }
    if (cleared) {
        static const int pts[5] = {0, 100, 300, 500, 800};
        s->tet_lines += cleared;
        s->tet_score += pts[cleared <= 4 ? cleared : 4];
        if (s->tet_score > s->tet_best) s->tet_best = s->tet_score;
        trigger_vibe(s, 55);
    }
    tet_spawn(s);
}

/* 2048 game */
static void g2048_spawn(rf_state_t *s) {
    int empty[16][2], n = 0;
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++)
            if (!s->g2048[y][x]) { empty[n][0] = x; empty[n][1] = y; n++; }
    if (!n) return;
    int pick = (int)(rf_rand(s) % (uint32_t)n);
    s->g2048[empty[pick][1]][empty[pick][0]] = ((rf_rand(s) % 10u) == 0u) ? 4 : 2;
}

static void g2048_reset(rf_state_t *s) {
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) s->g2048[y][x] = 0;
    s->g2048_score = 0; s->g2048_over = 0;
    g2048_spawn(s);
    g2048_spawn(s);
}

static int g2048_slide_line(uint16_t line[4], int *score_add) {
    uint16_t out[4] = {0, 0, 0, 0};
    int wp = 0, changed = 0, merged = 0;
    for (int i = 0; i < 4; i++) {
        uint16_t v = line[i];
        if (!v) continue;
        if (wp > 0 && !merged && out[wp - 1] == v) {
            out[wp - 1] = (uint16_t)(v * 2);
            *score_add += out[wp - 1];
            merged = 1;
        } else {
            out[wp++] = v;
            merged = 0;
        }
    }
    for (int i = 0; i < 4; i++) {
        if (line[i] != out[i]) changed = 1;
        line[i] = out[i];
    }
    return changed;
}

static int g2048_can_move(const rf_state_t *s) {
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            uint16_t v = s->g2048[y][x];
            if (!v) return 1;
            if (x < 3 && s->g2048[y][x + 1] == v) return 1;
            if (y < 3 && s->g2048[y + 1][x] == v) return 1;
        }
    return 0;
}

static void g2048_move(rf_state_t *s, int dir) { /* 0=L,1=R,2=U,3=D */
    if (s->g2048_over) return;
    int changed = 0, add = 0;
    for (int k = 0; k < 4; k++) {
        uint16_t line[4];
        for (int i = 0; i < 4; i++) {
            if (dir == 0) line[i] = s->g2048[k][i];
            else if (dir == 1) line[i] = s->g2048[k][3 - i];
            else if (dir == 2) line[i] = s->g2048[i][k];
            else line[i] = s->g2048[3 - i][k];
        }
        changed |= g2048_slide_line(line, &add);
        for (int i = 0; i < 4; i++) {
            if (dir == 0) s->g2048[k][i] = line[i];
            else if (dir == 1) s->g2048[k][3 - i] = line[i];
            else if (dir == 2) s->g2048[i][k] = line[i];
            else s->g2048[3 - i][k] = line[i];
        }
    }
    if (changed) {
        s->g2048_score += add;
        if (s->g2048_score > s->g2048_best) s->g2048_best = s->g2048_score;
        g2048_spawn(s);
        if (add) trigger_vibe(s, 22);
        if (!g2048_can_move(s)) s->g2048_over = 1;
    }
}

/* Tic-Tac-Toe vs CPU */
static int ttt_check_win(const uint8_t b[9], uint8_t p) {
    static const uint8_t w[8][3] = {
        {0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}
    };
    for (int i = 0; i < 8; i++)
        if (b[w[i][0]] == p && b[w[i][1]] == p && b[w[i][2]] == p) return 1;
    return 0;
}

static void ttt_reset(rf_state_t *s) {
    for (int i = 0; i < 9; i++) s->ttt[i] = 0;
    s->ttt_cur = 4; s->ttt_state = 0;
}

static void ttt_cpu_move(rf_state_t *s) {
    /* Try to win, then block, then center, then corners, then any */
    for (int pass = 0; pass < 2; pass++) {
        uint8_t who = (pass == 0) ? 2 : 1;
        for (int i = 0; i < 9; i++) {
            if (s->ttt[i]) continue;
            s->ttt[i] = who;
            int win = ttt_check_win(s->ttt, who);
            s->ttt[i] = 0;
            if (win) { s->ttt[i] = 2; return; }
        }
    }
    static const int order[9] = { 4, 0, 2, 6, 8, 1, 3, 5, 7 };
    for (int i = 0; i < 9; i++) if (!s->ttt[order[i]]) { s->ttt[order[i]] = 2; return; }
}

static void ttt_update_state(rf_state_t *s) {
    if (ttt_check_win(s->ttt, 1)) { s->ttt_state = 1; s->ttt_wins++; trigger_vibe(s, 70); return; }
    if (ttt_check_win(s->ttt, 2)) { s->ttt_state = 2; s->ttt_losses++; trigger_vibe(s, 110); return; }
    int empty = 0;
    for (int i = 0; i < 9; i++) if (!s->ttt[i]) empty++;
    if (!empty) s->ttt_state = 3;
}

/* Calculator */
static void calc_apply(rf_state_t *s) {
    if (s->calc_op == 0) { s->calc_acc = s->calc_cur; return; }
    if (s->calc_op == 1) s->calc_acc += s->calc_cur;
    else if (s->calc_op == 2) s->calc_acc -= s->calc_cur;
    else if (s->calc_op == 3) s->calc_acc *= s->calc_cur;
    else if (s->calc_op == 4) {
        if (s->calc_cur == 0) { s->calc_err = 1; s->calc_acc = 0; }
        else s->calc_acc /= s->calc_cur;
    }
    s->calc_cur = s->calc_acc;
}

static void calc_clear(rf_state_t *s) {
    s->calc_acc = 0; s->calc_cur = 0; s->calc_op = 0; s->calc_new = 1; s->calc_err = 0;
}

/* Phone / Messages static data */
static const char *const kDialFavNames[4] = { "Mom", "Dad", "Home", "Bestie" };
static const char *const kDialFavNums[4]  = { "5550100", "5550101", "5550102", "5550103" };
static const char *const kRecents[4]      = { "Mom  14:22 (In)", "Dad  11:05 (Out)", "Home Yest (Miss)", "Bestie Mon (In)" };

static const struct { const char *from, *preview, *body1, *body2, *body3; } kMsgs[4] = {
    { "Ghar", "Chai ban gayi!", "Baarish ho rahi hai.", "Chai aur pakode leke", "chhat pe aa jao." },
    { "Kela Club", "Banana kidhar hai?", "Start ke paas dekho.", "Haan, wahi chhota sa", "peela wala!" },
    { "Dost", "Ek aur round?", "Snake mein tera score", "tod diya hai. Ab", "teri baari!" },
    { "Builder", "Lake ke paas mil", "Lakdi main laaunga,", "tu torches le aana.", "Aaj ghar banate hain." },
};

static void show_toast(rf_state_t *s, const char *msg) {
    rf_strcpy(s->toast_text, msg, sizeof(s->toast_text));
    s->toast_timer_ms = 1400;
}

static void toggle_motion(rf_state_t *s, int dir) {
    (void)dir;
    s->reduced ^= 1; s->offset=0;
    show_toast(s,s->reduced?"Reduced motion":"Smooth motion");
}

static const int apps95[RF_HOME_GRID_COUNT]={RF_APP_GAMES,RF_APP_CLOCK,RF_APP_CALC,RF_APP_KEYS,
    RF_APP_COVER,RF_APP_THEMES,RF_APP_TORCH,RF_APP_SYSINFO,RF_APP_PHONE,RF_APP_MESSAGES,RF_APP_SETTINGS,-1};
static void open_app(rf_state_t *s, int app) {
    s->from_settings=s->view==RF_VIEW_APP && s->active_app==RF_APP_SETTINGS;
    s->active_app = app;
    s->view = RF_VIEW_APP;
    s->start_open = 0;
    s->cc_open = 0;
    s->dial_calling = 0;
    s->msg_reading = 0;
    if (app == RF_APP_SNAKE) snake_reset(s);
    else if (app == RF_APP_TETRIS) tet_reset(s);
    else if (app == RF_APP_2048) g2048_reset(s);
    else if (app == RF_APP_TTT) ttt_reset(s);
    else if (app == RF_APP_CALC) calc_clear(s);
}

void rf_init(rf_state_t *s, const rf_hw_ops_t *ops, const rf_hw_info_t *info) {
    uint8_t *p = (uint8_t *)s;
    for (unsigned i = 0; i < sizeof(*s); i++) p[i] = 0;
    s->theme = RF_THEME_TEAL; s->green_lcd=0;
    s->view = RF_VIEW_LOCK;   /* Time-first lock / Nokia idle screen! */
    s->brightness = 85;
    s->auto_lock_sec = 45;
    s->torch_level = 10;
    s->pomo_rem_ms = 25u * 60u * 1000u;
    s->calc_new = 1;
    s->rng = 0x2660CAFEu;
    if (ops) s->ops = *ops;
    if (info) s->info = *info;
    snake_reset(s);
    tet_reset(s);
    g2048_reset(s);
    ttt_reset(s);
}

static const char *key_name(rf_key_t k) {
    switch (k) {
        case RF_KEY_UP: return "UP"; case RF_KEY_DOWN: return "DOWN";
        case RF_KEY_LEFT: return "LEFT"; case RF_KEY_RIGHT: return "RIGHT";
        case RF_KEY_OK: return "OK"; case RF_KEY_LSOFT: return "LSOFT";
        case RF_KEY_RSOFT: return "RSOFT"; case RF_KEY_DIAL: return "DIAL";
        case RF_KEY_STAR: return "*"; case RF_KEY_HASH: return "#";
        case RF_KEY_0: return "0"; case RF_KEY_1: return "1"; case RF_KEY_2: return "2";
        case RF_KEY_3: return "3"; case RF_KEY_4: return "4"; case RF_KEY_5: return "5";
        case RF_KEY_6: return "6"; case RF_KEY_7: return "7"; case RF_KEY_8: return "8";
        case RF_KEY_9: return "9"; case RF_KEY_POWER: return "POWER";
        default: return "NONE";
    }
}

static int glide(const rf_state_t *s,int d){
    if(s->reduced)return 0;
    unsigned elapsed=s->time_ms-s->moved;
    if(elapsed>=236) return 0;
    int t=236-elapsed;
    return d*((t*t*t)/236)/(236*236);
}

void rf_key_event(rf_state_t *s, rf_key_t key, int is_down) {
    if (key == RF_KEY_POWER) s->power_down = is_down;
    else if (key > 0 && key < 31) {
        if (is_down) s->key_mask |= (1u << (int)key);
        else s->key_mask &= ~(1u << (int)key);
    }
    s->last_key = key;
    s->last_key_down = is_down;
    if (is_down) { s->key_events++; s->last_input_ms = s->time_ms; }
    if (!is_down) return;

    /* Global quick theme cycle on '*' (except Phone/Keys/Calc) */
    int star_busy = (s->view == RF_VIEW_APP && (s->active_app == RF_APP_KEYS || s->active_app == RF_APP_PHONE || s->active_app == RF_APP_CALC));
    if (key == RF_KEY_STAR && !star_busy) {
        s->green_lcd ^= 1;
        return;
    }

    /* 1. TIME-FIRST LOCK / NOKIA IDLE SCREEN */
    if (s->view == RF_VIEW_LOCK) {
        if (key == RF_KEY_OK || key == RF_KEY_LSOFT) {
            s->view = RF_VIEW_HOME;
            trigger_vibe(s, 18);
        } else if (key == RF_KEY_DIAL) {
            open_app(s, RF_APP_PHONE);
        } else if (key == RF_KEY_RSOFT) {
            s->torch_on = !s->torch_on;
            if (s->ops.set_torch) s->ops.set_torch(s->torch_on, s->torch_level);
            show_toast(s, s->torch_on ? "Torch ON" : "Torch OFF");
        } else if (key == RF_KEY_LEFT || key == RF_KEY_RIGHT) {
            toggle_motion(s, key == RF_KEY_RIGHT ? 1 : -1);
        } else if (key == RF_KEY_HASH) {
            open_app(s, RF_APP_CLOCK);
        } else if (key >= RF_KEY_0 && key <= RF_KEY_9) {
            open_app(s, RF_APP_PHONE);
            s->dial_num[0] = (char)('0' + (key - RF_KEY_0));
            s->dial_num[1] = 0; s->dial_len = 1;
        }
        return;
    }

    /* 2. OPEN APPS */
    if (s->view == RF_VIEW_APP) {
        if (s->active_app == RF_APP_KEYS) {
            if (key == RF_KEY_RSOFT) { if(s->from_settings)s->active_app=RF_APP_SETTINGS; else s->view=RF_VIEW_HOME; }
            return;
        }
        if (s->active_app == RF_APP_PHONE) {
            if (s->dial_calling) {
                if (key == RF_KEY_OK || key == RF_KEY_RSOFT || key == RF_KEY_DIAL || key == RF_KEY_LSOFT) s->dial_calling = 0;
                return;
            }
            if (key == RF_KEY_RSOFT) { s->view = RF_VIEW_HOME; return; }
            if (key == RF_KEY_LSOFT) {
                if (s->dial_len > 0) s->dial_num[--s->dial_len] = 0;
                return;
            }
            if (key >= RF_KEY_0 && key <= RF_KEY_9) {
                if (s->dial_len < DIAL_MAX) {
                    s->dial_num[s->dial_len++] = (char)('0' + (key - RF_KEY_0));
                    s->dial_num[s->dial_len] = 0;
                    trigger_vibe(s, 15);
                }
                return;
            }
            if (key == RF_KEY_STAR && s->dial_len < DIAL_MAX) { s->dial_num[s->dial_len++] = '*'; s->dial_num[s->dial_len] = 0; return; }
            if (key == RF_KEY_HASH && s->dial_len < DIAL_MAX) { s->dial_num[s->dial_len++] = '#'; s->dial_num[s->dial_len] = 0; return; }
            if (key == RF_KEY_OK || key == RF_KEY_DIAL) {
                if(!s->dial_len)return;
                s->dial_calling = 1;
                trigger_vibe(s, 55);
            }
            return;
        }
        if (s->active_app == RF_APP_CALC) {
            if (key == RF_KEY_RSOFT) { s->view = RF_VIEW_HOME; return; }
            if (key == RF_KEY_HASH) { calc_clear(s); return; }
            if (key >= RF_KEY_0 && key <= RF_KEY_9) {
                if (s->calc_new || s->calc_err) { s->calc_cur = 0; s->calc_new = 0; s->calc_err = 0; }
                if (s->calc_cur < 99999999 && s->calc_cur > -9999999)
                    s->calc_cur = s->calc_cur * 10 + (int32_t)(key - RF_KEY_0);
                return;
            }
            if (key == RF_KEY_UP)    { calc_apply(s); s->calc_op = 1; s->calc_new = 1; }
            if (key == RF_KEY_DOWN)  { calc_apply(s); s->calc_op = 2; s->calc_new = 1; }
            if (key == RF_KEY_RIGHT) { calc_apply(s); s->calc_op = 3; s->calc_new = 1; }
            if (key == RF_KEY_LEFT)  { calc_apply(s); s->calc_op = 4; s->calc_new = 1; }
            if (key == RF_KEY_OK)    { calc_apply(s); s->calc_op = 0; s->calc_new = 1; }
            if (key == RF_KEY_LSOFT) { s->calc_cur /= 10; }
            if (key == RF_KEY_STAR)  { s->calc_cur = -s->calc_cur; }
            return;
        }
        if (key == RF_KEY_DIAL) { open_app(s, RF_APP_PHONE); return; }
        if (key == RF_KEY_RSOFT) {
            if (s->active_app == RF_APP_TORCH) {
                s->torch_on = 0; if (s->ops.set_torch) s->ops.set_torch(0, 0);
            }
            if (s->active_app == RF_APP_MESSAGES && s->msg_reading) { s->msg_reading = 0; return; }
            if (s->active_app == RF_APP_SNAKE || s->active_app == RF_APP_TETRIS ||
                s->active_app == RF_APP_2048  || s->active_app == RF_APP_TTT) {
                s->active_app = RF_APP_GAMES; return;
            }
            if (s->active_app == RF_APP_VIBE || s->active_app == RF_APP_THEMES || s->active_app == RF_APP_COVER) {
                if(s->from_settings)s->active_app=RF_APP_SETTINGS; else s->view=RF_VIEW_HOME; return;
            }
            s->view = RF_VIEW_HOME;
            return;
        }

        switch (s->active_app) {
            case RF_APP_MESSAGES:
                if (s->msg_reading) { if (key == RF_KEY_OK || key == RF_KEY_LSOFT) s->msg_reading = 0; }
                else {
                    if (key == RF_KEY_UP)   s->msg_idx = (s->msg_idx + 3) % 4;
                    if (key == RF_KEY_DOWN) s->msg_idx = (s->msg_idx + 1) % 4;
                    if (key == RF_KEY_OK || key == RF_KEY_LSOFT) s->msg_reading = 1;
                }
                break;
            case RF_APP_GAMES:
                break;
            case RF_APP_SETTINGS:
                if (key == RF_KEY_UP)   s->settings_idx = (s->settings_idx + 6) % 7;
                if (key == RF_KEY_DOWN) s->settings_idx = (s->settings_idx + 1) % 7;
                if (key == RF_KEY_LEFT || key == RF_KEY_RIGHT || key == RF_KEY_OK) {
                    int dir = (key == RF_KEY_LEFT) ? -1 : 1;
                    if (s->settings_idx == 0) toggle_motion(s, dir);
                    else if (s->settings_idx == 1) {
                        s->brightness += dir * 10;
                        if (s->brightness < 10) s->brightness = 10;
                        if (s->brightness > 100) s->brightness = 100;
                        if (s->ops.set_brightness) s->ops.set_brightness(s->brightness);
                    } else if (s->settings_idx == 2) {
                        if (s->auto_lock_sec == 0) s->auto_lock_sec = 20;
                        else if (s->auto_lock_sec == 20) s->auto_lock_sec = 45;
                        else s->auto_lock_sec = 0;
                    } else if (s->settings_idx == 3) open_app(s, RF_APP_VIBE);
                    else if (s->settings_idx == 4) open_app(s, RF_APP_KEYS);
                    else if (s->settings_idx == 5) open_app(s, RF_APP_COVER);
                    else if (s->settings_idx == 6) s->green_lcd ^= 1;
                }
                break;
            case RF_APP_SNAKE:
                if (s->snake_over && (key == RF_KEY_OK || key == RF_KEY_5)) { snake_reset(s); break; }
                if ((key == RF_KEY_RIGHT || key == RF_KEY_6) && s->snake_dir != 2) s->snake_next_dir = 0;
                if ((key == RF_KEY_DOWN  || key == RF_KEY_8) && s->snake_dir != 3) s->snake_next_dir = 1;
                if ((key == RF_KEY_LEFT  || key == RF_KEY_4) && s->snake_dir != 0) s->snake_next_dir = 2;
                if ((key == RF_KEY_UP    || key == RF_KEY_2) && s->snake_dir != 1) s->snake_next_dir = 3;
                break;
            case RF_APP_TETRIS:
                if (s->tet_over && (key == RF_KEY_OK || key == RF_KEY_5)) { tet_reset(s); break; }
                if ((key == RF_KEY_LEFT  || key == RF_KEY_4) && tet_fits(s, s->tet_piece, s->tet_rot, s->tet_x - 1, s->tet_y)) s->tet_x--;
                if ((key == RF_KEY_RIGHT || key == RF_KEY_6) && tet_fits(s, s->tet_piece, s->tet_rot, s->tet_x + 1, s->tet_y)) s->tet_x++;
                if (key == RF_KEY_UP || key == RF_KEY_5 || key == RF_KEY_OK) {
                    int nr = (s->tet_rot + 1) & 3;
                    if (tet_fits(s, s->tet_piece, nr, s->tet_x, s->tet_y)) s->tet_rot = nr;
                }
                if (key == RF_KEY_DOWN || key == RF_KEY_8) {
                    if (tet_fits(s, s->tet_piece, s->tet_rot, s->tet_x, s->tet_y + 1)) s->tet_y++;
                    else tet_lock_and_clear(s);
                }
                break;
            case RF_APP_2048:
                if (s->g2048_over && (key == RF_KEY_OK || key == RF_KEY_5)) { g2048_reset(s); break; }
                if (key == RF_KEY_LEFT  || key == RF_KEY_4) g2048_move(s, 0);
                if (key == RF_KEY_RIGHT || key == RF_KEY_6) g2048_move(s, 1);
                if (key == RF_KEY_UP    || key == RF_KEY_2) g2048_move(s, 2);
                if (key == RF_KEY_DOWN  || key == RF_KEY_8) g2048_move(s, 3);
                if (key == RF_KEY_LSOFT) g2048_reset(s);
                break;
            case RF_APP_TTT:
                if (s->ttt_state && (key == RF_KEY_OK || key == RF_KEY_5 || key == RF_KEY_LSOFT)) { ttt_reset(s); break; }
                if (key == RF_KEY_LEFT  || key == RF_KEY_4) s->ttt_cur = (s->ttt_cur + 8) % 9;
                if (key == RF_KEY_RIGHT || key == RF_KEY_6) s->ttt_cur = (s->ttt_cur + 1) % 9;
                if (key == RF_KEY_UP    || key == RF_KEY_2) s->ttt_cur = (s->ttt_cur + 6) % 9;
                if (key == RF_KEY_DOWN  || key == RF_KEY_8) s->ttt_cur = (s->ttt_cur + 3) % 9;
                if ((key == RF_KEY_OK || key == RF_KEY_5) && !s->ttt[s->ttt_cur]) {
                    s->ttt[s->ttt_cur] = 1;
                    ttt_update_state(s);
                    if (!s->ttt_state) { ttt_cpu_move(s); ttt_update_state(s); }
                }
                break;
            case RF_APP_CLOCK:
                if (key == RF_KEY_LEFT)  s->clock_mode = (s->clock_mode + 2) % 3;
                if (key == RF_KEY_RIGHT) s->clock_mode = (s->clock_mode + 1) % 3;
                if (key == RF_KEY_OK) {
                    if (s->clock_mode == 1) {
                        if (s->sw_running) { s->sw_accum_ms += s->time_ms - s->sw_start_ms; s->sw_running = 0; }
                        else { s->sw_start_ms = s->time_ms; s->sw_running = 1; }
                    } else if (s->clock_mode == 2) {
                        s->pomo_running = !s->pomo_running;
                        s->pomo_last_ms = s->time_ms;
                    }
                }
                if (key == RF_KEY_LSOFT) {
                    if (s->clock_mode == 1) { s->sw_running = 0; s->sw_accum_ms = 0; }
                    if (s->clock_mode == 2) { s->pomo_running = 0; s->pomo_rem_ms = 25u * 60u * 1000u; }
                }
                break;
            case RF_APP_TORCH:
                if (key == RF_KEY_OK || key == RF_KEY_5) {
                    s->torch_on = !s->torch_on;
                    if (s->ops.set_torch) s->ops.set_torch(s->torch_on, s->torch_level);
                } else if (key == RF_KEY_UP || key == RF_KEY_RIGHT) {
                    if (s->torch_level < 15) s->torch_level++;
                    if (s->torch_on && s->ops.set_torch) s->ops.set_torch(1, s->torch_level);
                } else if (key == RF_KEY_DOWN || key == RF_KEY_LEFT) {
                    if (s->torch_level > 1) s->torch_level--;
                    if (s->torch_on && s->ops.set_torch) s->ops.set_torch(1, s->torch_level);
                } else if (key == RF_KEY_LSOFT) {
                    s->torch_mode = (s->torch_mode + 1) % 3;
                }
                break;
            case RF_APP_VIBE:
                if (key == RF_KEY_OK || key == RF_KEY_5) trigger_vibe(s, s->vibe_mode == 0 ? 90 : (s->vibe_mode == 1 ? 220 : 350));
                else if (key == RF_KEY_LEFT || key == RF_KEY_UP) s->vibe_mode = (s->vibe_mode + 2) % 3;
                else if (key == RF_KEY_RIGHT || key == RF_KEY_DOWN) s->vibe_mode = (s->vibe_mode + 1) % 3;
                break;
            case RF_APP_THEMES:
                if (key == RF_KEY_UP || key == RF_KEY_LEFT) toggle_motion(s, -1);
                else if (key == RF_KEY_DOWN || key == RF_KEY_RIGHT || key == RF_KEY_OK) toggle_motion(s, 1);
                break;
            case RF_APP_COVER:
                if (key == RF_KEY_OK) s->green_lcd^=1;
                break;
            default:
                if (key == RF_KEY_OK || key == RF_KEY_LSOFT) s->view = RF_VIEW_HOME;
                break;
        }
        return;
    }

    /* 3. START MENU OVERLAY */
    if (s->start_open) {
        const int n_items = 7;
        if (key == RF_KEY_LSOFT || key == RF_KEY_RSOFT || key == RF_KEY_HASH) { s->start_open = 0; return; }
        if (key == RF_KEY_UP) s->start_idx = (s->start_idx + n_items - 1) % n_items;
        else if (key == RF_KEY_DOWN) s->start_idx = (s->start_idx + 1) % n_items;
        else if (key == RF_KEY_LEFT && s->start_idx == 1) toggle_motion(s, -1);
        else if (key == RF_KEY_RIGHT && s->start_idx == 1) toggle_motion(s, 1);
        else if (key == RF_KEY_OK) {
            if (s->start_idx == 0) { s->start_open = 0; s->view = RF_VIEW_LOCK; }
            else if (s->start_idx == 1) toggle_motion(s, 1);
            else if (s->start_idx == 2) { s->start_open = 0; s->cc_open = 1; s->cc_idx = 0; }
            else if (s->start_idx == 3) open_app(s, RF_APP_GAMES);
            else if (s->start_idx == 4) open_app(s, RF_APP_COVER);
            else if (s->start_idx == 5) open_app(s, RF_APP_SYSINFO);
            else if (s->start_idx == 6) {
                s->exit_requested = 1;
                if (s->ops.request_exit) s->ops.request_exit();
            }
        }
        return;
    }

    /* 4. CONTROL CENTER OVERLAY */
    if (s->cc_open) {
        const int n_items = 5;
        if (key == RF_KEY_RSOFT || key == RF_KEY_LSOFT) { s->cc_open = 0; return; }
        if (key == RF_KEY_UP) s->cc_idx = (s->cc_idx + n_items - 1) % n_items;
        else if (key == RF_KEY_DOWN) s->cc_idx = (s->cc_idx + 1) % n_items;
        else if (key == RF_KEY_LEFT || key == RF_KEY_RIGHT || key == RF_KEY_OK) {
            int dir = (key == RF_KEY_LEFT) ? -1 : 1;
            if (s->cc_idx == 0) {
                s->brightness += dir * 10;
                if (s->brightness < 10) s->brightness = 10;
                if (s->brightness > 100) s->brightness = 100;
                if (s->ops.set_brightness) s->ops.set_brightness(s->brightness);
            } else if (s->cc_idx == 1) {
                s->torch_on = !s->torch_on;
                if (s->ops.set_torch) s->ops.set_torch(s->torch_on, s->torch_level);
            } else if (s->cc_idx == 2) trigger_vibe(s, 80);
            else if (s->cc_idx == 3) toggle_motion(s, dir);
            else if (s->cc_idx == 4) { s->exit_requested = 1; if (s->ops.request_exit) s->ops.request_exit(); }
        }
        return;
    }

    /* 5. HOME SCREEN (Nokia 4x3 grid) */
    if (key == RF_KEY_DIAL) { open_app(s, RF_APP_PHONE); return; }
    if (key == RF_KEY_LSOFT) { s->start_open = 1; s->start_idx = 0; return; }
    if (key == RF_KEY_RSOFT || key == RF_KEY_HASH) { s->view = RF_VIEW_LOCK; return; }
    if(key>=RF_KEY_0 && key<=RF_KEY_9){
        open_app(s,RF_APP_PHONE);
        s->dial_num[0]='0'+key-RF_KEY_0; s->dial_num[1]=0; s->dial_len=1;
        return;
    }
    int old=s->selected;
    if(key==RF_KEY_LEFT) s->selected=(old+11)%12;
    else if(key==RF_KEY_RIGHT) s->selected=(old+1)%12;
    else if(key==RF_KEY_UP || key==RF_KEY_DOWN) s->selected=(old+(key==RF_KEY_UP?8:4))%12;
    else if(key==RF_KEY_OK){if(apps95[old]<0){s->cc_open=1;s->cc_idx=0;}else open_app(s,apps95[old]);return;}
    else return;
    s->offset=glide(s,s->offset)+56*(old%4-s->selected%4);
    s->offset_y=glide(s,s->offset_y)+61*(old/4-s->selected/4);
    s->moved=s->time_ms;
}

void rf_tick(rf_state_t *s, uint32_t now_ms) {
    uint32_t dt = now_ms - s->last_step_ms;
    if (dt > 100) dt = 100;
    s->time_ms = now_ms;
    s->last_step_ms = now_ms;
    s->frame++;

    if (s->toast_timer_ms > 0) {
        s->toast_timer_ms -= (int)dt;
        if (s->toast_timer_ms < 0) s->toast_timer_ms = 0;
    }

    if (s->vibe_active && (int32_t)(now_ms - s->vibe_until_ms) >= 0) {
        s->vibe_active = 0;
        if (s->ops.set_vibe) s->ops.set_vibe(0);
    }

    /* Auto-lock back to Time-first screen when idle on Home */
    if (s->view == RF_VIEW_HOME && !s->start_open && !s->cc_open && s->auto_lock_sec > 0) {
        if (now_ms - s->last_input_ms >= (uint32_t)s->auto_lock_sec * 1000u) {
            s->view = RF_VIEW_LOCK;
        }
    }

    if (s->pomo_running) {
        uint32_t pdt = now_ms - s->pomo_last_ms;
        s->pomo_last_ms = now_ms;
        if (pdt >= s->pomo_rem_ms) {
            s->pomo_rem_ms = 0; s->pomo_running = 0;
            trigger_vibe(s, 350);
            show_toast(s, "Pomodoro Done!");
        } else s->pomo_rem_ms -= pdt;
    }

    if (s->torch_on && s->torch_mode > 0 && s->ops.set_torch) {
        int on = 0;
        if (s->torch_mode == 1) on = ((now_ms / 180) & 1) ? 1 : 0;
        else {
            uint32_t ph = (now_ms / 120) % 24;
            on = (ph == 0 || ph == 2 || ph == 4 || ph == 7 || ph == 8 || ph == 10 || ph == 11 || ph == 13 || ph == 14 || ph == 17 || ph == 19 || ph == 21);
        }
        s->ops.set_torch(on, s->torch_level);
    }

    if (s->view == RF_VIEW_APP && s->active_app == RF_APP_SNAKE) {
        uint32_t period = (uint32_t)(165 - (s->snake_score > 70 ? 70 : s->snake_score));
        if (now_ms - s->snake_tick_ms >= period) { s->snake_tick_ms = now_ms; snake_step(s); }
    } else if (s->view == RF_VIEW_APP && s->active_app == RF_APP_TETRIS && !s->tet_over) {
        uint32_t period = (uint32_t)(460 - (s->tet_lines > 12 ? 240 : s->tet_lines * 20));
        if (now_ms - s->tet_tick_ms >= period) {
            s->tet_tick_ms = now_ms;
            if (tet_fits(s, s->tet_piece, s->tet_rot, s->tet_x, s->tet_y + 1)) s->tet_y++;
            else tet_lock_and_clear(s);
        }
    }
}

/* Shared Top Bar (20px) — real wall clock! */
static void draw_topbar(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    const rf_palette_t *p = &kPalettes[s->theme];
    fill_rect(fb, w, h, 0, 0, (int)w, 20, p->bar_bg, p->bar_a);
    fill_rect(fb, w, h, 0, 19, (int)w, 1, p->border, 105);

    draw_text_sm(fb,w,h,10,5,"Tigger ka fone    OFFLINE",0xffffff);
    char tbuf[8]; fmt_hhmm(s, tbuf);
    draw_text_sm(fb,w,h,199,5,tbuf,0xffffff);
}
static void bevel(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b){
 int r=b>=24?13:6;
 if(a==240){x+=5;y+=1;a-=10;b-=4;}
 fill_rrect(fb,w,h,x,y,a,b,r,0x9aa6ae,256);
 fill_rrect(fb,w,h,x,y,a,b-2,r,0xdde3ea,256);
 stroke_rrect(fb,w,h,x,y,a,b-2,r,0xffffff,193);
}
static void draw_win_titlebar(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,const char *title){
 (void)s;
 fill_rrect_hgrad(fb,w,h,x,y,a,b,11,s->green_lcd?0x25654a:0x000080,s->green_lcd?0x479775:0x218af1,256);
 banana(fb,w,h,x+6,y+6);
 draw_text_sm(fb,w,h,x+24,y+6,title,0xffffff);
 for(int i=0;i<2;i++){
   int bx=x+a-37+17*i;
   bevel(fb,w,h,bx,y+4,15,14);
   draw_text_sm(fb,w,h,bx+5,y+6,i?"X":"_",0x080828);
 }
}

/* Outer 128x160 Cover Screen — BIG live wall clock! */
#include "desktop.h"
#include "retro.h"
static void sticker(uint16_t *fb,unsigned w,unsigned h,int id,int x,int y,int size){
    const unsigned short *r=symbols[id];
    int a=r[1]*size/40,b=r[2]*size/40;
    for(int j=0;j<b;j++)for(int i=0;i<a;i++){
        unsigned k=sheet[r[0]+(j*r[2]/b)*r[1]+i*r[1]/a];
        if(k)px_set(fb,w,h,x+i-a/2,y+j-b/2,c565(inks[k]));
    }
}
static void mini(uint16_t *fb,unsigned w,unsigned h,int x,int y){
    for(int j=0;j<52;j++)for(int i=0;i<71;i++){
        unsigned k=tigger_data[j*284+2*i];
        if(k)px_set(fb,w,h,x+i,y+j,c565(tigger_colors[k]));
    }
}
#include "world.h"
/* Cache the defocused forest once. UI, labels and widget remain sharp. */
static void mist_background(uint16_t *fb,unsigned w,unsigned h){
    static uint16_t bg[240*300];
    static int ready;
    if(w!=240 || h!=320)return;
    fb+=20*240;
    if(!ready){
        world(bg,240,300,1);
        for(int pass=0;pass<2;pass++){
            const uint16_t *src=pass?fb:bg;
            uint16_t *dst=pass?bg:fb;
            int step=pass?240:1;
            for(int y=0;y<300;y++)for(int x=0;x<240;x++){
                int pos=pass?y:x,limit=pass?299:239;
                int i=y*240+x,r=0,g=0,b=0;
                for(int d=-5;d<=5;d++){
                    int u=pos+d<0?0:pos+d>limit?limit:pos+d;
                    int p=src[i+(u-pos)*step],weight=6-(d<0?-d:d);
                    r+=(p>>11)*weight;g+=((p>>5)&63)*weight;b+=(p&31)*weight;
                }
                dst[i]=((r+18)/36<<11)|((g+18)/36<<5)|((b+18)/36);
            }
        }
        fill_rect(bg,240,300,0,0,240,300,0x032322,88);
        ready=1;
    }
    for(int i=0;i<240*300;i++)fb[i]=bg[i];
}

/* A sunset over a lake and a tiny lit cabin, drawn at widget resolution. */
static void lakeside(uint16_t *p){
    const int w=224,h=71;
    for(int j=0;j<46;j++)
        fill_rect(p,w,h,0,j,w,1,c_lerp(0x476c86,0xffba79,j*256/45),256);
    fill_circle(p,w,h,150,26,13,0xffc175,95);
    fill_circle(p,w,h,150,26,10,0xffedaa,256);
    for(int i=0;i<6;i++){
        int x=111+i*19,y=8+i*7%19;
        fill_rect(p,w,h,x,y,15,1,0xffebc5,180);
        fill_rect(p,w,h,x+5,y-2,7,2,0xffebc5,152);
    }
    for(int k=0;k<2;k++)for(int i=0;i<w;i+=2){
        int t=(i+11+23*k)%64;
        int y=20+10*k+(t>32?64-t:t)/2+(i*11%5)/2;
        fill_rect(p,w,h,i,y,2,46-y,k?0x285957:0x556574,256);
    }
    for(int y=46;y<h;y++){
        fill_rect(p,w,h,0,y,w,1,c_lerp(0x72b6a3,0x174655,(y-46)*10),256);
        if(y%3)fill_rect(p,w,h,137+y*7%12,y,6+y*13%12,1,0xffd792,202);
    }
    for(int i=0;i<17;i++)fill_rect(p,w,h,123+i*31%97,48+i*7%22,6+i%8,1,0xb9e6c8,104);
    for(int j=0;j<10;j++)fill_rect(p,w,h,161+j*4,46+j,65,1,0x0d3435,256);
    for(int i=0;i<5;i++){
        int x=205+i*5,n=26+(i*17)%19;
        for(int j=0;j<n;j++){
            int d=j/6+j%8/3;
            fill_rect(p,w,h,x-d,48-n+j,2*d+1,1,0x0d3435,256);
        }
    }
    fill_rect(p,w,h,170,33,28,14,0x562f31,256);
    fill_rect(p,w,h,192,21,4,9,0x362c32,256);
    for(int j=0;j<13;j++){
        fill_rect(p,w,h,178-j,22+j,12+2*j,1,0x242635,256);
        fill_rect(p,w,h,181-j,22+j,9+2*j,1,0xc36142,256);
    }
    fill_rect(p,w,h,180,37,6,10,0xf49349,256);
    for(int i=0;i<2;i++)for(int j=0;j<2;j++)
        fill_rect(p,w,h,172+i*17+j*3,37,2,5,0xffeb88,256);
    for(int i=0;i<4;i++)fill_rect(p,w,h,192+i*3,17-i*3,4+i,2,0xffefca,151);
}
static void scene(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int r,int style){
    static uint16_t strip[224*114];
    if(a>224||b>114||x<0||y<0||x+a>(int)w||y+b>(int)h)return;
    if(a==224 && b==71) lakeside(strip); else world(strip,a,b,style);
    for(int j=0;j<b;j++)for(int i=0;i<a;i++){
        int k=edge(r,i<a/2?i:a-1-i,j<b/2?j:b-1-j);
        if(k){uint16_t *p=fb+(y+j)*w+x+i;*p=k==64?strip[j*a+i]:blend565(*p,strip[j*a+i],4*k);}
    }
}
static void sparkle(uint16_t *fb,unsigned w,unsigned h,int x,int y,int r,unsigned col){
    fill_rect(fb,w,h,x-r,y,2*r+1,1,col,256);
    fill_rect(fb,w,h,x,y-r,1,2*r+1,col,256);
    if(r>=3)fill_rect(fb,w,h,x-1,y-1,3,3,col,190);
}
/* Seven pixels per figure, with fixed advances so the clock never shifts. */
static void digits(uint16_t *fb,unsigned w,unsigned h,int cx,int y,const char *hm,int scale,unsigned col){
    static const unsigned char num[10][11]={
        {62,127,99,99,99,99,99,99,99,127,62},
        {12,28,60,108,12,12,12,12,12,63,63},
        {62,127,99,3,7,14,28,56,112,127,127},
        {62,127,99,3,30,30,3,3,99,127,62},
        {6,14,30,54,102,102,127,127,6,6,6},
        {127,127,96,96,126,127,3,3,99,127,62},
        {30,62,112,96,126,127,99,99,99,127,62},
        {127,127,3,7,6,14,12,28,24,24,24},
        {62,127,99,99,62,62,99,99,99,127,62},
        {62,127,99,99,99,127,63,3,7,62,60}};
    int x=cx-17*scale;
    for(int i=0;i<5;i++){
        if(i==2){
            for(int j=3;j<=7;j+=4)fill_rrect(fb,w,h,x,y+j*scale,2*scale,2*scale,scale,col,256);
            x+=3*scale;
        }else{
            unsigned n=hm[i]-'0';
            if(n<10)for(int j=0;j<11;j++)for(int k=0;k<7;k++)
                if(num[n][j]&(64>>k))fill_rect(fb,w,h,x+k*scale,y+j*scale,scale,scale,col,256);
            x+=8*scale;
        }
    }
}
static void render_cover_screen(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    char hm[8],date[24];fmt_hhmm(s,hm);fmt_date(s,date);
    world(fb,w,h,s->green_lcd?5:2);
    if(s->green_lcd){
        fill_rrect(fb,w,h,5,5,118,59,14,0x062634,142);
        draw_text_sm_c(fb,w,h,64,10,date,0xc7f6cc);
        digits(fb,w,h,64,26,hm,3,0xfff5cd);
        sparkle(fb,w,h,48,72,s->reduced?2:2+(s->time_ms/350)%2,0xffffbb);
        int hh,mm,ss;get_clock(s,&hh,&mm,&ss,NULL);
        draw_text_sm_c(fb,w,h,64,145,!s->has_clock?"Thoda sukoon":hh<5||hh>=22?"Ab so jao":hh<11?"Chai ho jaaye?":hh<16?"Thoda aaraam":hh<20?"Shaam ki chai?":"Chaand dekha?",0xe4f5cf);
        return;
    }
    fill_rrect(fb,w,h,5,7,120,79,12,0x004754,256);
    fill_rrect(fb,w,h,4,4,120,79,12,0xd4dce9,256);
    stroke_rrect(fb,w,h,4,4,120,79,12,0xffffff,232);
    fill_rrect_hgrad(fb,w,h,7,7,114,17,8,0x101790,0x348aff,256);
    banana(fb,w,h,12,11);
    draw_text_sm(fb,w,h,28,11,"Clock",0xffffff);
    for(int i=0;i<3;i++)fill_circle(fb,w,h,94+9*i,15,3,i==0?0x8fffe4:i==1?0xffdf75:0xff97ad,256);
    digits(fb,w,h,64,29,hm,3,0x082343);
    draw_text_sm_c(fb,w,h,64,68,date,0x153859);
    int t=s->reduced?0:(s->time_ms/180)%6;
    fill_rrect(fb,w,h,32,137,64,5,2,0x071b30,170);
    mini(fb,w,h,29,89-(t>3?6-t:t));
    draw_text_sm_c(fb,w,h,64,146,"Tigger ka fone",0xfff5c6);
}
static void draw_lock_screen(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    char hm[8],date[24];fmt_hhmm(s,hm);fmt_date(s,date);
    if(s->green_lcd){
        world(fb+20*w,240,300,1);
        fill_rect(fb,w,h,0,20,240,300,0x062124,40);
        draw_text_sm_c(fb,w,h,120,33,date,0xfff8df);
        digits(fb,w,h,120,51,hm,5,0x174f3b);
        digits(fb,w,h,120,48,hm,5,0xfff8df);
        fill_rrect(fb,w,h,30,217,180,35,16,0x021222,170);
        draw_text_lg_c(fb,w,h,120,227,"Tigger ka fone",0xffedd0);
        fill_rrect(fb,w,h,49,260,142,32,16,0xc5e8cd,256);
        draw_text_md_c(fb,w,h,120,269,"OK se kholo",0x12382c);
        draw_text_sm_c(fb,w,h,120,300,"* se theme badlo",0xb3d3bd);
        return;
    }
    world(fb+20*w,240,300,0);
    draw_text_sm_c(fb,w,h,120,34,date,0xffffff);
    draw_text_big_c(fb,w,h,121,49,hm,0x003333,3);
    draw_text_big_c(fb,w,h,120,47,hm,0xffffff,3);
    fill_rrect(fb,w,h,30,217,180,35,16,0x021222,170);
    draw_text_lg_c(fb,w,h,121,228,"Tigger ka fone",0x002638);
    draw_text_lg_c(fb,w,h,120,226,"Tigger ka fone",0xffedaa);
    bevel(fb,w,h,52,261,136,30);
    draw_text_md_c(fb,w,h,120,269,"OK se kholo",0x071530);
    draw_text_sm_c(fb,w,h,120,300,"* se theme badlo",0xffffff);
}
static void flip_icon(uint16_t *fb,unsigned w,unsigned h,int x,int y){
    static const char grid[][17]={
        "     #########  ",
        "    #wwwwwwwwp# ",
        "    #p######lp# ",
        "    #p#bbbb#lp# ",
        "    #p#bwwb#lp# ",
        "    #p#bbbb#lp# ",
        "    #p######lp# ",
        "    #ppppppppp# ",
        "    ##########  ",
        "   #wwwlllllp#  ",
        "  #ww##l##lp#   ",
        " #ww##l##lp#    ",
        "#wwllllllp#     ",
        "#pppppppp#      ",
        "#########       "};
    for(int j=0;j<15;j++)for(int i=0;i<16;i++){
        char c=grid[j][i];
        if(c!=' ')fill_rect(fb,w,h,x-15+i*2,y-15+j*2,2,2,c=='#'?0x192439:c=='w'?0xfff9ea:c=='p'?0x9363c4:c=='l'?0xf2abef:0x3bbac5,256);
    }
}
static void widgets(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    static const signed char sn[60]={0,10,21,31,41,50,59,67,74,81,87,91,95,98,99,100,99,98,95,91,87,81,74,67,59,50,41,31,21,10,0,-10,-21,-31,-41,-50,-59,-67,-74,-81,-87,-91,-95,-98,-99,-100,-99,-98,-95,-91,-87,-81,-74,-67,-59,-50,-41,-31,-21,-10};
    for(int i=0;i<2;i++){
        int x=8+116*i;
        fill_rrect(fb,w,h,x,27,108,70,16,0x102636,154);
        stroke_rrect(fb,w,h,x,27,108,70,16,0xc1fffd,110);
    }
    int hh,mm,ss;get_clock(s,&hh,&mm,&ss,NULL);
    fill_circle(fb,w,h,43,62,28,0xfffdf2,256);
    for(int i=0;i<60;i+=5)
        fill_circle(fb,w,h,43+sn[i]*24/100,62-sn[(i+15)%60]*24/100,1,0x142335,256);
    int angles[3]={hh%12*5+mm/12,mm,ss};
    for(int i=0;i<3;i++){
        int a=angles[i];
        for(int j=0;j<(i?21:14);j++)
            fill_rect(fb,w,h,42+sn[a]*j/100,61-sn[(a+15)%60]*j/100,3-i,3-i,i==2?0xff5336:0x131927,256);
    }
    fill_circle(fb,w,h,43,62,2,0xff8040,256);
    if(s->has_clock){
        char d[24];fmt_date(s,d);d[3]=d[6]=0;
        draw_text_sm_c(fb,w,h,92,39,d,0xffad96);
        draw_text_lg_c(fb,w,h,92,53,d+4,0xffffff);
        draw_text_sm_c(fb,w,h,92,76,d+7,0xffffff);
    }else draw_text_sm_c(fb,w,h,92,57,"RAM",0xffffff);
    scene(fb,w,h,124,27,108,70,16,4);
    int t=s->reduced?0:(s->time_ms/200)%6;
    fill_rrect(fb,w,h,147,87,63,5,2,0x141427,150);
    mini(fb,w,h,143,38-(t>3?6-t:t));
    stroke_rrect(fb,w,h,124,27,108,70,16,0xc1fffd,110);
}
static void draw_home(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    static const int ids[]={0,1,2,3,4,5,-1,7,-1,9,10,11};
    if(s->green_lcd){
        char hm[8],date[24];fmt_hhmm(s,hm);fmt_date(s,date);
        scene(fb,w,h,8,26,224,71,19,0);
        stroke_rrect(fb,w,h,8,26,224,71,19,0xbcfbc3,110);
        fill_rrect(fb,w,h,15,33,119,57,15,0x092d24,198);
        digits(fb,w,h,74,39,hm,3,0xfff8df);
        draw_text_sm_c(fb,w,h,74,77,date,0xc6ead1);
    }else widgets(s,fb,w,h);
    fill_rrect(fb,w,h,6,226,228,57,19,s->green_lcd?0x071b14:0x071e30,177);
    stroke_rrect(fb,w,h,6,226,228,57,19,0xbcffff,104);
    int sx=36+56*(s->selected%4)+glide(s,s->offset);
    int sy=103+61*(s->selected/4)+glide(s,s->offset_y);
    fill_rrect(fb,w,h,sx-26,sy,52,59,16,s->green_lcd?0xc4e9cd:0xfcffe9,247);
    for(int i=0;i<12;i++){
        int x=36+56*(i%4),y=103+61*(i/4);
        if(i>=8){
            static const unsigned colors[]={0x104439,0xffbbe6,0xffdc79,0x9093ff};
            fill_rrect(fb,w,h,x-20,y+10,40,40,13,s->green_lcd?(i==8?0x295241:i==9?0xf6d398:i==10?0xe2ecce:0x86b69f):colors[i-8],256);
            stroke_rrect(fb,w,h,x-20,y+10,40,40,13,0xffffff,128);
        }
        if(s->green_lcd && i<8){
            fill_rrect(fb,w,h,x-20,y+1,40,40,13,0x103e37,194);
            stroke_rrect(fb,w,h,x-20,y+1,40,40,13,0xaeefc0,93);
        }
        if(i==4)flip_icon(fb,w,h,x,y+21);else if(ids[i]<0)draw_app_icon(fb,w,h,apps95[i],x-16,y+(i>=8?14:5),2);
        else sticker(fb,w,h,ids[i],x,y+(i>=8?30:21),i>=8?34:s->green_lcd?36:40);
        if(i<8){
            int on=(x-sx<26 && sx-x<26 && y-sy<30 && sy-y<30);
            const char *label=kApps[apps95[i]].short_name;
            if(!on)draw_text_sm_c(fb,w,h,x+1,y+45,label,0x003043);
            draw_text_sm_c(fb,w,h,x,y+44,label,on?0x112535:0xffffff);
        }
    }
    if(s->green_lcd)fill_rrect(fb,w,h,6,289,228,27,14,0xd1e8d3,256);
    else bevel(fb,w,h,0,288,240,32);
    if(s->green_lcd)fill_rrect(fb,w,h,9,292,70,21,10,0x94c6a8,256);
    else bevel(fb,w,h,8,291,72,24);
    banana(fb,w,h,14,298);
    draw_text_md(fb,w,h,30,297,"Start",0x080828);
    draw_text_sm_c(fb,w,h,131,299,s->selected==11?"Controls":kApps[apps95[s->selected]].name,0x080828);
    draw_text_sm(fb,w,h,194,299,"Lock",0x080828);
}
static void draw_start_menu(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (!s->start_open) return;
    const rf_palette_t *p = &kPalettes[s->theme];
    int mx = 8, my = 110, mw = 192, mh = 172;
    fill_rrect(fb, w, h, mx + 3, my + 3, mw, mh, 9, 0x000000, 120);
    fill_rrect(fb, w, h, mx, my, mw, mh, 9, p->menu_bg, p->menu_a);
    stroke_rrect(fb, w, h, mx, my, mw, mh, 9, p->border, p->border_a);
    fill_rrect(fb, w, h, mx + 2, my + 2, 22, mh - 4, 7, p->title_l, 255);
    const char *v = "KELA";
    for (int i = 0; v[i]; i++) { char ch[2] = { v[i], 0 }; draw_text_md_c(fb, w, h, mx + 13, my + 53 + i * 17, ch, p->gold); }
    const char *labels[7] = { "Lock Screen", s->reduced?"Reduced motion":"Smooth motion", "Control Center", "Games", "Outer display", "Hardware Info", "Exit preview" };
    for (int i = 0; i < 7; i++) {
        int ry = my + 7 + i * 23;
        int sel = (i == s->start_idx);
        if (sel) {
            fill_rrect_hgrad(fb, w, h, mx + 28, ry, mw - 34, 21, 7, p->title_r, p->gold, 205);
            stroke_rrect(fb, w, h, mx + 28, ry, mw - 34, 21, 7, 0xFFFFFF, 145);
        }
        if (i == 0) draw_sprite(fb, w, h, kSprClock, mx + 33, ry + 3, 1, 255);
        else if (i == 1) draw_icon(fb, w, h, icon_themes_rgb, icon_themes_mask, mx + 33, ry + 3, 1);
        else if (i == 2) draw_sprite(fb, w, h, kSprSliders, mx + 33, ry + 3, 1, 255);
        else if (i == 3) draw_icon(fb, w, h, icon_snake_rgb, icon_snake_mask, mx + 33, ry + 3, 1);
        else if (i == 4) draw_icon(fb, w, h, icon_cover_rgb, icon_cover_mask, mx + 33, ry + 3, 1);
        else if (i == 5) draw_sprite(fb, w, h, kSprChip, mx + 33, ry + 3, 1, 255);
        else draw_icon(fb, w, h, icon_play_rgb, icon_play_mask, mx + 33, ry + 3, 1);
        draw_text_sm(fb, w, h, mx + 53, ry + 6, labels[i], sel ? 0x0B1120 : p->text);
        if (i == 1) draw_text_sm(fb, w, h, mx + mw - 24, ry + 6, "<>", sel ? 0x0B1120 : p->gold);
    }
}

static void draw_control_center(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (!s->cc_open) return;
    const rf_palette_t *p = &kPalettes[s->theme];
    int cx = 14, cy = 78, cw = 212, ch = 198;
    fill_rrect(fb, w, h, cx + 3, cy + 3, cw, ch, 10, 0x000000, 120);
    fill_rrect(fb, w, h, cx, cy, cw, ch, 10, p->menu_bg, p->menu_a);
    stroke_rrect(fb, w, h, cx, cy, cw, ch, 10, p->border, p->border_a);
    draw_win_titlebar(s, fb, w, h, cx, cy, cw, 22, "Ctrl");
    const char *rows[5] = { "Brightness", "Rear Torch", "Vibe Pulse", "Motion", "Exit preview" };
    for (int i = 0; i < 5; i++) {
        int ry = cy + 30 + i * 31;
        int sel = (i == s->cc_idx);
        fill_rrect(fb, w, h, cx + 10, ry, cw - 20, 26, 7, sel ? p->title_r : p->tile_bg, sel ? 198 : 212);
        stroke_rrect(fb, w, h, cx + 10, ry, cw - 20, 26, 7, sel ? p->gold : p->border, sel ? 250 : 90);
        draw_text_sm(fb, w, h, cx + 18, ry + 8, rows[i], p->text);
        if (i == 0) {
            fill_rrect(fb, w, h, cx + 98, ry + 9, 92, 8, 4, 0x0F172A, 230);
            fill_rrect_hgrad(fb, w, h, cx + 100, ry + 11, (88 * s->brightness) / 100, 4, 2, p->accent, p->gold, 255);
        } else if (i == 1) draw_text_sm(fb, w, h, cx + 150, ry + 8, s->torch_on ? "ON" : "OFF", s->torch_on ? p->gold : p->dim);
        else if (i == 2) draw_text_sm(fb, w, h, cx + 144, ry + 8, "TEST", p->green);
        else if (i == 3) draw_text_sm(fb, w, h, cx + 96, ry + 8, s->reduced?"Reduced":"Smooth", p->gold);
        else draw_text_sm(fb, w, h, cx + 144, ry + 8, "REBOOT", p->red);
    }
}

/* Open App Renderer */
static void draw_app_view(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    const rf_palette_t *p = &kPalettes[s->theme];
    const rf_app_meta_t *app = &kApps[s->active_app];

    if (s->active_app == RF_APP_COVER) {
        fill_rrect(fb, w, h, 8, 28, 224, 252, 14, p->win_bg, p->win_a);
        stroke_rrect(fb, w, h, 8, 28, 224, 252, 14, p->border, p->border_a);
        draw_win_titlebar(s, fb, w, h, 8, 28, 224, 22, "Cover");
        draw_text_sm_c(fb, w, h, 120, 56, "Outer display  128 x 160", p->sub);
        static uint16_t cov[128 * 160];
        render_cover_screen(s, cov, 128, 160);
        int ox = (240 - 128) / 2, oy = 74;
        stroke_rrect(fb, w, h, ox - 3, oy - 3, 134, 166, 6, p->gold, 240);
        for (int y = 0; y < 160; y++)
            for (int x = 0; x < 128; x++) px_set(fb, w, h, ox + x, oy + y, cov[y * 128 + x]);
        draw_text_sm_c(fb, w, h, 120, 252, "OK se theme badlo", p->sub);
        goto footer;
    }

    fill_rrect(fb, w, h, 8, 28, 228, 260, 14, 0x000000, 95);
    fill_rrect(fb, w, h, 6, 25, 228, 260, 14, p->win_bg, p->win_a);
    stroke_rrect(fb, w, h, 6, 25, 228, 260, 14, p->border, p->border_a);
    draw_win_titlebar(s, fb, w, h, 6, 25, 228, 22, app->short_name);

    if (s->active_app == RF_APP_PHONE) {
        scene(fb,w,h,15,54,210,114,17,s->green_lcd?2:3);
        fill_rrect(fb,w,h,15,174,210,65,17,s->green_lcd?0xfff4da:0xeaffed,255);
        if(s->dial_len) {
            int scale=s->dial_len<=6?3:s->dial_len<=9?2:1;
            draw_text_big_c(fb,w,h,120,206-8*scale,s->dial_num,0x002332,scale);
        } else draw_text_md_c(fb,w,h,120,199,"Number daalo",0x002332);
        draw_text_sm_c(fb,w,h,120,254,s->dial_calling?"Call ke liye stock OS chahiye":"Offline  /  Call nahi lagegi",0xffffff);
        if(s->green_lcd)fill_rrect(fb,w,h,6,289,228,27,14,0xd1e8d3,256);
    else bevel(fb,w,h,0,288,240,32);
        draw_text_md(fb,w,h,12,297,s->dial_calling?"OK":s->dial_len?"Mitao":"",0x001322);
        draw_text_md(fb,w,h,184,297,"Wapas",0x001322);
        return;
    } else if (s->active_app == RF_APP_MESSAGES) {
        if (!s->msg_reading) {
            draw_text_sm(fb, w, h, 18, 54, "SAMPLE INBOX", p->accent);
            for (int i = 0; i < 4; i++) {
                int ry = 72 + i * 46;
                int sel = (i == s->msg_idx);
                fill_rrect(fb, w, h, 14, ry, 212, 40, 8, sel ? p->title_r : 0x050911, sel ? 210 : 185);
                stroke_rrect(fb, w, h, 14, ry, 212, 40, 8, sel ? p->gold : p->border, sel ? 245 : 80);
                draw_sprite(fb, w, h, kSprMsg, 21, ry + 12, 1, 255);
                draw_text_md(fb, w, h, 44, ry + 6, kMsgs[i].from, p->text);
                draw_text_sm(fb, w, h, 44, ry + 23, kMsgs[i].preview, sel ? p->gold : p->sub);
            }
            draw_text_sm_c(fb, w, h, 120, 264, "OK se padho   /   Demo SMS", p->dim);
        } else {
            fill_rrect(fb, w, h, 14, 58, 212, 190, 9, 0x050911, 220);
            stroke_rrect(fb, w, h, 14, 58, 212, 190, 9, p->accent, 190);
            draw_text_md(fb, w, h, 24, 72, kMsgs[s->msg_idx].from, p->gold);
            fill_rect(fb, w, h, 24, 92, 192, 1, p->border, 100);
            draw_text_sm(fb, w, h, 24, 110, kMsgs[s->msg_idx].body1, p->text);
            draw_text_sm(fb, w, h, 24, 128, kMsgs[s->msg_idx].body2, p->text);
            draw_text_sm(fb, w, h, 24, 146, kMsgs[s->msg_idx].body3, p->green);
            draw_text_sm_c(fb, w, h, 120, 264, "OK se inbox mein wapas", p->dim);
        }
    } else if (s->active_app == RF_APP_GAMES) {
        draw_app_icon(fb,w,h,RF_APP_GAMES,88,66,4);
        draw_text_md_c(fb,w,h,120,150,"Original games",p->text);
        draw_text_sm_c(fb,w,h,120,182,"Restart in Nokia OS",p->gold);
        draw_text_sm_c(fb,w,h,120,199,"to play installed games.",p->sub);
    } else if (s->active_app == RF_APP_CALC) {
        char disp[20];
        if (s->calc_err) rf_strcpy(disp, "ERR / 0", sizeof(disp));
        else rf_itoa_buf(s->calc_cur, disp);
        fill_rrect(fb, w, h, 16, 56, 208, 44, 8, 0x050911, 235);
        stroke_rrect(fb, w, h, 16, 56, 208, 44, 8, p->accent, 210);
        static const char ops[5] = { ' ', '+', '-', 'x', '/' };
        char opch[2] = { ops[s->calc_op % 5], 0 };
        draw_text_md(fb, w, h, 24, 64, opch, p->gold);
        draw_text_lg(fb, w, h, 224 - rf_strlen(disp) * FONT_LG_W - 8, 70, disp, p->text);

        /* Visual keypad legend mapped straight to Nokia physical keys */
        static const char *const krows[4][4] = {
            {"7","8","9","U:+"}, {"4","5","6","D:-"}, {"1","2","3","R:x"}, {"*:+-","0","#:C","L:/"}
        };
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++) {
                int bx = 18 + c * 52, by = 110 + r * 32;
                int is_op = (c == 3 || (r == 3 && c != 1));
                fill_rrect(fb, w, h, bx, by, 47, 27, 6, is_op ? p->title_r : 0x050911, 210);
                stroke_rrect(fb, w, h, bx, by, 47, 27, 6, is_op ? p->gold : p->border, 150);
                draw_text_sm_c(fb, w, h, bx + 23, by + 9, krows[r][c], is_op ? p->gold : p->text);
            }
        fill_rrect_hgrad(fb, w, h, 18, 240, 204, 24, 10, p->play_l, p->play_r, 255);
        draw_text_md_c(fb, w, h, 120, 246, "OK = RESULT   LS = DEL", p->play_fg);
        draw_text_sm_c(fb, w, h, 120, 269, "Use physical keypad!", p->dim);
    } else if (s->active_app == RF_APP_CLOCK) {
        const char *tabs[3] = { "CLOCK", "STOPWATCH", "POMO" };
        for (int i = 0; i < 3; i++) {
            int tx = 18 + i * 69, sel = (i == s->clock_mode);
            fill_rrect(fb, w, h, tx, 56, 65, 20, 7, sel ? p->title_r : 0x050911, sel ? 230 : 175);
            stroke_rrect(fb, w, h, tx, 56, 65, 20, 7, sel ? p->gold : p->border, sel ? 245 : 85);
            draw_text_sm_c(fb, w, h, tx + 32, 61, tabs[i], sel ? p->text : p->dim);
        }
        char tbuf[10], sub[28];
        int active = 1;
        if (s->clock_mode == 0) {
            fmt_hhmm(s, tbuf);
            fmt_date(s, sub);
        } else if (s->clock_mode == 1) {
            fmt_mmss(s->sw_accum_ms + (s->sw_running ? (s->time_ms - s->sw_start_ms) : 0), tbuf);
            rf_strcpy(sub, s->sw_running ? "Running  [OK] Pause" : "Paused  [OK] Start", sizeof(sub));
            active = s->sw_running;
        } else {
            fmt_mmss(s->pomo_rem_ms, tbuf);
            rf_strcpy(sub, s->pomo_running ? "Focus!  [OK] Pause" : "25m Focus  [OK] Start", sizeof(sub));
            active = s->pomo_running;
        }
        fill_circle(fb, w, h, 120, 152, 56, active ? p->accent : 0x334155, 36);
        draw_circle_ring(fb, w, h, 120, 152, 58, 54, active ? p->gold : p->border, 220);
        draw_text_lg_c(fb, w, h, 120, 144, tbuf, p->text);
        draw_text_sm_c(fb, w, h, 120, 168, s->clock_mode == 0 ? "LIVE" : (active ? "TICKING" : "PAUSED"), active ? p->green : p->dim);
        draw_text_sm_c(fb, w, h, 120, 228, sub, p->sub);
        draw_text_sm_c(fb, w, h, 120, 256, "L/R Mode  OK Start  LS Reset", p->dim);
    } else if (s->active_app == RF_APP_SETTINGS) {
        const char *labels[7] = { "Motion", "Brightness", "Auto-Lock", "Vibe Motor", "Keypad Test", "Outer display", s->green_lcd?"Theme  Pine":"Theme  Teal 95" };
        for (int i = 0; i < 7; i++) {
            int ry = 54 + i * 29;
            int sel = (i == s->settings_idx);
            fill_rrect(fb, w, h, 14, ry, 212, 25, 7, sel ? p->title_r : 0x050911, sel ? 205 : 185);
            stroke_rrect(fb, w, h, 14, ry, 212, 25, 7, sel ? p->gold : p->border, sel ? 245 : 80);
            draw_text_sm(fb, w, h, 22, ry + 8, labels[i], p->text);
            if (i == 0) draw_text_sm(fb, w, h, 108, ry + 8, s->reduced?"Reduced":"Smooth", p->gold);
            else if (i == 1) {
                char b[8]; rf_utoa_buf((uint32_t)s->brightness, b, 0, 10);
                int k = rf_strlen(b); b[k++] = '%'; b[k] = 0;
                draw_text_sm(fb, w, h, 180, ry + 8, b, p->green);
            } else if (i == 2) {
                const char *al = (s->auto_lock_sec == 0) ? "OFF" : (s->auto_lock_sec == 20 ? "20s" : "45s");
                draw_text_sm(fb, w, h, 184, ry + 8, al, p->accent);
            } else draw_text_sm(fb, w, h, 198, ry + 8, ">", p->dim);
        }
        draw_text_sm_c(fb, w, h, 120, 264, "L/R Adjust  OK Open  RS Home", p->dim);
    } else if (s->active_app == RF_APP_SNAKE) {
        char n1[8], n2[8];
        rf_utoa_buf((uint32_t)s->snake_score, n1, 0, 10);
        rf_utoa_buf((uint32_t)s->snake_best, n2, 0, 10);
        draw_text_sm(fb, w, h, 16, 52, "SCORE:", p->sub); draw_text_sm(fb, w, h, 56, 52, n1, p->gold);
        draw_text_sm(fb, w, h, 134, 52, "BEST:", p->sub); draw_text_sm(fb, w, h, 170, 52, n2, p->green);
        int cell = 11, ox = 21, oy = 68;
        fill_rect(fb, w, h, ox - 2, oy - 2, SNAKE_COLS * cell + 4, SNAKE_ROWS * cell + 4, 0x050911, 240);
        stroke_rrect(fb, w, h, ox - 2, oy - 2, SNAKE_COLS * cell + 4, SNAKE_ROWS * cell + 4, 2, p->accent, 215);
        for (int gy = 0; gy < SNAKE_ROWS; gy++)
            for (int gx = 0; gx < SNAKE_COLS; gx++)
                if ((gx + gy) & 1) fill_rect(fb, w, h, ox + gx * cell, oy + gy * cell, cell, cell, 0xFFFFFF, 12);
        if (s->theme == RF_THEME_POKEMON) draw_pokeball(fb, w, h, ox + s->snake_food_x * cell + 5, oy + s->snake_food_y * cell + 5, 5, 255);
        else fill_rrect(fb, w, h, ox + s->snake_food_x * cell + 1, oy + s->snake_food_y * cell + 1, cell - 2, cell - 2, 3, p->red, 255);
        for (int i = s->snake_len - 1; i >= 0; i--) {
            uint32_t col = (i == 0) ? p->gold : (s->theme == RF_THEME_GAMEBOY ? 0x92d6af : p->green);
            fill_rrect(fb, w, h, ox + s->snake_x[i] * cell + 1, oy + s->snake_y[i] * cell + 1, cell - 2, cell - 2, 2, col, 255);
        }
        if (s->snake_over) {
            fill_rrect(fb, w, h, 44, 120, 152, 54, 8, 0x090D16, 242);
            stroke_rrect(fb, w, h, 44, 120, 152, 54, 8, p->red, 255);
            draw_text_lg_c(fb, w, h, 120, 128, "GAME OVER", p->red);
            draw_text_sm_c(fb, w, h, 120, 152, "OK / 5 Retry", p->text);
        }
        draw_text_sm_c(fb, w, h, 120, 266, "D-pad/2468  RSOFT Games", p->dim);
    } else if (s->active_app == RF_APP_TETRIS) {
        int cell = 13, ox = 20, oy = 60;
        fill_rect(fb, w, h, ox - 2, oy - 2, TET_COLS * cell + 4, TET_ROWS * cell + 4, 0x050911, 240);
        stroke_rrect(fb, w, h, ox - 2, oy - 2, TET_COLS * cell + 4, TET_ROWS * cell + 4, 2, p->accent, 215);
        for (int y = 0; y < TET_ROWS; y++)
            for (int x = 0; x < TET_COLS; x++)
                if (s->tet_board[y][x])
                    fill_rrect(fb, w, h, ox + x * cell + 1, oy + y * cell + 1, cell - 2, cell - 2, 2, kTetCols[(s->tet_board[y][x] - 1) % 7], 255);
        uint16_t mask = kTetShapes[s->tet_piece][s->tet_rot & 3];
        for (int i = 0; i < 4; i++) {
            int c = (mask >> (i * 4)) & 0xF;
            int bx = s->tet_x + (c & 3), by = s->tet_y + (c >> 2);
            if (by >= 0) fill_rrect(fb, w, h, ox + bx * cell + 1, oy + by * cell + 1, cell - 2, cell - 2, 2, kTetCols[s->tet_piece], 255);
        }
        fill_rrect(fb, w, h, 160, 60, 66, 62, 6, 0x050911, 200);
        stroke_rrect(fb, w, h, 160, 60, 66, 62, 6, p->border, 120);
        draw_text_sm_c(fb, w, h, 193, 66, "NEXT", p->sub);
        uint16_t nmask = kTetShapes[s->tet_next][0];
        for (int i = 0; i < 4; i++) {
            int c = (nmask >> (i * 4)) & 0xF;
            fill_rrect(fb, w, h, 173 + (c & 3) * 10, 82 + (c >> 2) * 10, 8, 8, 1, kTetCols[s->tet_next], 255);
        }
        char n1[12], n2[12];
        rf_utoa_buf((uint32_t)s->tet_score, n1, 0, 10);
        rf_utoa_buf((uint32_t)s->tet_lines, n2, 0, 10);
        draw_text_sm(fb, w, h, 164, 138, "SCORE", p->sub); draw_text_md(fb, w, h, 164, 152, n1, p->gold);
        draw_text_sm(fb, w, h, 164, 180, "LINES", p->sub); draw_text_md(fb, w, h, 164, 194, n2, p->green);
        draw_text_sm(fb, w, h, 164, 224, "OK Rot", p->dim);
        draw_text_sm(fb, w, h, 164, 238, "8 Drop", p->dim);
        if (s->tet_over) {
            fill_rrect(fb, w, h, 26, 130, 118, 52, 8, 0x090D16, 242);
            stroke_rrect(fb, w, h, 26, 130, 118, 52, 8, p->red, 255);
            draw_text_md_c(fb, w, h, 85, 140, "STACK FULL", p->red);
            draw_text_sm_c(fb, w, h, 85, 160, "OK Retry", p->text);
        }
        draw_text_sm_c(fb, w, h, 120, 266, "4/6 Move  5 Rot  RS Games", p->dim);
    } else if (s->active_app == RF_APP_2048) {
        char n1[12], n2[12];
        rf_utoa_buf((uint32_t)s->g2048_score, n1, 0, 10);
        rf_utoa_buf((uint32_t)s->g2048_best, n2, 0, 10);
        draw_text_sm(fb, w, h, 18, 54, "SCORE:", p->sub); draw_text_sm(fb, w, h, 58, 54, n1, p->gold);
        draw_text_sm(fb, w, h, 132, 54, "BEST:", p->sub); draw_text_sm(fb, w, h, 166, 54, n2, p->green);
        int ox = 28, oy = 70, sz = 44, gap = 4;
        fill_rrect(fb, w, h, ox - 4, oy - 4, 4 * sz + 3 * gap + 8, 4 * sz + 3 * gap + 8, 8, 0x050911, 235);
        stroke_rrect(fb, w, h, ox - 4, oy - 4, 4 * sz + 3 * gap + 8, 4 * sz + 3 * gap + 8, 8, p->border, 150);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                uint16_t v = s->g2048[y][x];
                uint32_t bg = 0x1E293B, fg = p->text;
                if (v == 2) { bg = 0xE2E8F0; fg = 0x0F172A; }
                else if (v == 4) { bg = 0xFDE68A; fg = 0x0F172A; }
                else if (v == 8) { bg = 0xFB923C; fg = 0xFFFFFF; }
                else if (v == 16) { bg = 0xF97316; fg = 0xFFFFFF; }
                else if (v == 32) { bg = 0xFB7185; fg = 0xFFFFFF; }
                else if (v == 64) { bg = 0xEF4444; fg = 0xFFFFFF; }
                else if (v >= 128) { bg = 0xFACC15; fg = 0x0F172A; }
                int px = ox + x * (sz + gap), py = oy + y * (sz + gap);
                fill_rrect(fb, w, h, px, py, sz, sz, 6, bg, 255);
                if (v) {
                    char vb[8]; rf_utoa_buf(v, vb, 0, 10);
                    if (v < 100) draw_text_md_c(fb, w, h, px + sz / 2, py + 15, vb, fg);
                    else draw_text_sm_c(fb, w, h, px + sz / 2, py + 17, vb, fg);
                }
            }
        draw_text_sm_c(fb, w, h, 120, 266, s->g2048_over ? "OK Retry  RS Games" : "D-pad Slide  LS Reset", p->dim);
    } else if (s->active_app == RF_APP_TTT) {
        char wb[8], lb[8];
        rf_utoa_buf((uint32_t)s->ttt_wins, wb, 0, 10);
        rf_utoa_buf((uint32_t)s->ttt_losses, lb, 0, 10);
        draw_text_sm(fb, w, h, 26, 56, "YOU(X):", p->green); draw_text_sm(fb, w, h, 74, 56, wb, p->gold);
        draw_text_sm(fb, w, h, 134, 56, "CPU(O):", p->red); draw_text_sm(fb, w, h, 182, 56, lb, p->text);
        int ox = 42, oy = 76, sz = 48, gap = 6;
        for (int i = 0; i < 9; i++) {
            int cx = i % 3, cy = i / 3;
            int px = ox + cx * (sz + gap), py = oy + cy * (sz + gap);
            int sel = (i == s->ttt_cur);
            fill_rrect(fb, w, h, px, py, sz, sz, 8, sel ? p->title_r : 0x050911, sel ? 220 : 210);
            stroke_rrect(fb, w, h, px, py, sz, sz, 8, sel ? p->gold : p->border, sel ? 255 : 130);
            if (s->ttt[i] == 1) draw_text_big_c(fb, w, h, px + sz / 2, py + 8, "X", p->green, 2);
            else if (s->ttt[i] == 2) draw_text_big_c(fb, w, h, px + sz / 2, py + 8, "O", p->red, 2);
        }
        const char *st = s->ttt_state == 1 ? "YOU WIN! [OK]" : (s->ttt_state == 2 ? "CPU WINS! [OK]" : (s->ttt_state == 3 ? "DRAW! [OK]" : "D-pad + OK Place"));
        draw_text_sm_c(fb, w, h, 120, 248, st, s->ttt_state ? p->gold : p->sub);
        draw_text_sm_c(fb, w, h, 120, 266, "RSOFT Back to Games", p->dim);
    } else if (s->active_app == RF_APP_TORCH) {
        const char *modes[3] = { "STEADY", "PULSE", "MORSE SOS" };
        fill_circle(fb, w, h, 120, 112, s->torch_on ? 44 : 30, s->torch_on ? 0xFDE047 : 0x334155, s->torch_on ? 95 : 140);
        fill_circle(fb, w, h, 120, 112, 24, s->torch_on ? 0xFEF08A : 0x1E293B, 255);
        draw_sprite(fb, w, h, kSprTorch, 104, 96, 2, 255);
        draw_text_lg_c(fb, w, h, 120, 164, s->torch_on ? "TORCH ON" : "TORCH OFF", s->torch_on ? p->gold : p->sub);
        char lv[16] = "Level: "; char n[8]; rf_utoa_buf((uint32_t)s->torch_level, n, 0, 10);
        int k = 7; for (int i = 0; n[i]; i++) lv[k++] = n[i]; lv[k++] = '/'; lv[k++] = '1'; lv[k++] = '5'; lv[k] = 0;
        draw_text_md_c(fb, w, h, 120, 190, lv, p->text);
        fill_rrect(fb, w, h, 40, 210, 160, 12, 6, 0x050911, 220);
        fill_rrect_hgrad(fb, w, h, 42, 212, (156 * s->torch_level) / 15, 8, 4, p->accent, p->gold, 255);
        draw_text_sm_c(fb, w, h, 120, 232, modes[s->torch_mode], p->accent);
        draw_text_sm_c(fb, w, h, 120, 252, "ADI Reg: 0x40608DF4", p->dim);
        draw_text_sm_c(fb, w, h, 120, 266, "OK On/Off  U/D Lvl  LS Mode", p->sub);
    } else if (s->active_app == RF_APP_VIBE) {
        const char *modes[3] = { "TAP (90ms)", "DOUBLE (220ms)", "STRONG (350ms)" };
        int jitter = s->vibe_active ? (((int)s->frame & 1) ? 4 : -4) : 0;
        fill_rrect(fb, w, h, 70 + jitter, 80, 100, 74, 14, s->vibe_active ? p->accent : 0x1E293B, 235);
        stroke_rrect(fb, w, h, 70 + jitter, 80, 100, 74, 14, p->gold, 220);
        draw_sprite(fb, w, h, kSprVibe, 96 + jitter, 93, 3, 255);
        draw_text_lg_c(fb, w, h, 120, 168, s->vibe_active ? "BUZZING!" : "READY", s->vibe_active ? p->gold : p->text);
        draw_text_md_c(fb, w, h, 120, 198, modes[s->vibe_mode], p->accent);
        draw_text_sm_c(fb, w, h, 120, 234, "SC2720 LDO_VIBR 0x40608E00", p->dim);
        draw_text_sm_c(fb, w, h, 120, 262, "OK Buzz  L/R Mode  RS Back", p->sub);
    } else if (s->active_app == RF_APP_KEYS) {
        const struct { rf_key_t k; const char *lbl; } grid[18] = {
            {RF_KEY_LSOFT,"LS"}, {RF_KEY_UP,"UP"},   {RF_KEY_RSOFT,"RS"},
            {RF_KEY_LEFT,"LF"},  {RF_KEY_OK,"OK"},   {RF_KEY_RIGHT,"RT"},
            {RF_KEY_DIAL,"CL"},  {RF_KEY_DOWN,"DN"}, {RF_KEY_POWER,"PW"},
            {RF_KEY_1,"1"},      {RF_KEY_2,"2"},     {RF_KEY_3,"3"},
            {RF_KEY_4,"4"},      {RF_KEY_5,"5"},     {RF_KEY_6,"6"},
            {RF_KEY_7,"7"},      {RF_KEY_8,"8"},     {RF_KEY_9,"9"},
        };
        for (int i = 0; i < 18; i++) {
            int c = i % 3, r = i / 3;
            int kx = 32 + c * 62, ky = 56 + r * 26;
            int down = (grid[i].k == RF_KEY_POWER) ? s->power_down : (int)((s->key_mask >> (int)grid[i].k) & 1u);
            fill_rrect(fb, w, h, kx, ky, 52, 21, 5, down ? p->gold : 0x050911, down ? 255 : 210);
            stroke_rrect(fb, w, h, kx, ky, 52, 21, 5, down ? 0xFFFFFF : p->border, 170);
            draw_text_sm_c(fb, w, h, kx + 26, ky + 6, grid[i].lbl, down ? 0x0B1120 : p->text);
        }
        const struct { rf_key_t k; const char *lbl; } bot[3] = { {RF_KEY_STAR,"*"}, {RF_KEY_0,"0"}, {RF_KEY_HASH,"#"} };
        for (int i = 0; i < 3; i++) {
            int kx = 32 + i * 62, ky = 212;
            int down = ((s->key_mask >> (int)bot[i].k) & 1u) != 0;
            fill_rrect(fb, w, h, kx, ky, 52, 21, 5, down ? p->gold : 0x050911, down ? 255 : 210);
            stroke_rrect(fb, w, h, kx, ky, 52, 21, 5, down ? 0xFFFFFF : p->border, 170);
            draw_text_sm_c(fb, w, h, kx + 26, ky + 6, bot[i].lbl, down ? 0x0B1120 : p->text);
        }
        char lb[32] = "Last: "; const char *kn = key_name(s->last_key);
        int k = 6; for (int i = 0; kn[i] && k < 30; i++) lb[k++] = kn[i]; lb[k] = 0;
        draw_text_sm_c(fb, w, h, 120, 244, lb, p->gold);
        draw_text_sm_c(fb, w, h, 120, 264, "Right key se wapas", p->dim);
    } else if (s->active_app == RF_APP_SYSINFO) {
        char hbuf[16];
        draw_text_md(fb, w, h, 16, 56, "Nokia 2660 Flip", p->gold);
        draw_text_sm(fb, w, h, 16, 74, "Unisoc T107 / UMS9117", p->sub);
        fill_rect(fb, w, h, 16, 89, 208, 1, p->border, 110);
        rf_utoa_buf(s->info.chip_id, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 16, 98,  "Chip ID : 0x", p->dim); draw_text_sm(fb, w, h, 88, 98, hbuf, p->text);
        rf_utoa_buf(s->info.lcd_id, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 16, 114, "LCD ID  : 0x", p->dim); draw_text_sm(fb, w, h, 88, 114, hbuf, p->text);
        draw_text_sm(fb, w, h, 16, 130, "DRAM    : 0x80100000", p->green);
        draw_text_sm(fb, w, h, 16, 146, "NAND    : 100% UNTOUCHED", p->green);
        fill_rect(fb, w, h, 16, 164, 208, 1, p->border, 110);
        draw_text_sm(fb, w, h, 16, 174, "SECURE BOOT AUDIT (RO)", p->accent);
        rf_utoa_buf(s->info.aon_sec, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 16, 192, "Gate1 AON: 0x", p->dim); draw_text_sm(fb, w, h, 94, 192, hbuf, p->text);
        rf_utoa_buf(s->info.efuse_r0, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 16, 208, "eFuse R0 : 0x", p->dim); draw_text_sm(fb, w, h, 94, 208, hbuf, p->text);
        rf_utoa_buf(s->info.efuse_r2, hbuf, 0, 10);
        draw_text_sm(fb, w, h, 16, 224, "AntiRoll : ", p->dim); draw_text_sm(fb, w, h, 82, 224, hbuf, p->text);
        int locked = (s->info.sec_gate1 && s->info.sec_gate2);
        fill_rrect(fb, w, h, 16, 244, 208, 22, 6, locked ? 0x7F1D1D : 0x14532D, 235);
        draw_text_sm_c(fb, w, h, 120, 250,
            s->info.is_real_hw ? (locked ? "NAND LOCKED | DRAM OPEN" : "OPEN BOOT DETECTED!") : "PREVIEW MODE (CONNECT USB)",
            locked ? 0xFCA5A5 : p->green);
    } else if (s->active_app == RF_APP_THEMES) {
        draw_text_md_c(fb,w,h,120,96,s->reduced?"Reduced":"Smooth",p->text);
        draw_text_sm_c(fb,w,h,120,132,"OK se motion badlo",p->sub);
        draw_text_sm_c(fb,w,h,120,152,"Start > Motion",p->gold);
    }

footer:
    fill_rrect(fb, w, h, 8, 289, 224, 25, 11, p->dock_bg, p->dock_a);
    stroke_rrect(fb, w, h, 8, 289, 224, 25, 11, p->border, 125);
    draw_text_sm_c(fb, w, h, 120, 297, "Wapas     Tigger ka fone     Exit", p->sub);
}

static void draw_toast(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (s->toast_timer_ms <= 0 || !s->toast_text[0]) return;
    const rf_palette_t *p = &kPalettes[s->theme];
    int tw = rf_strlen(s->toast_text) * FONT_SM_W + 24;
    if (tw < 92) tw = 92;
    int tx = ((int)w - tw) / 2, ty = 26;
    fill_rrect(fb, w, h, tx, ty, tw, 20, 10, p->bar_bg, 242);
    stroke_rrect(fb, w, h, tx, ty, tw, 20, 10, p->accent, 235);
    draw_text_sm_c(fb, w, h, (int)w / 2, ty + 5, s->toast_text, p->text);
}

void rf_render(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    s->theme=s->green_lcd?RF_THEME_GAMEBOY:RF_THEME_TEAL;
    if (w <= 160) {
        render_cover_screen(s, fb, w, h);
    
        return;
    }
    fill_rect(fb,w,h,0,0,w,h,s->green_lcd?0x092d28:0x008183,256);
    if(s->green_lcd && s->view!=RF_VIEW_LOCK)mist_background(fb,w,h);
    draw_topbar(s, fb, w, h);
    if (s->view == RF_VIEW_LOCK) {
        draw_lock_screen(s, fb, w, h);
    } else if (s->view == RF_VIEW_APP) {
        draw_app_view(s, fb, w, h);
    } else {
        draw_home(s, fb, w, h);
        draw_start_menu(s, fb, w, h);
        draw_control_center(s, fb, w, h);
    }
    draw_toast(s, fb, w, h);

}
