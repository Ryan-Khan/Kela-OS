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
    { "Games",    "Games",  "PLAY", "Pocket games",      "Snake and more",  icon_snake_rgb,   icon_snake_mask,  NULL,        0xFBBF24 },
    { "Clock",    "Clock",  "TIME", "Live clock, SW &",   "25:00 focus timer",   NULL,             NULL,             kSprClock,   0xFB923C },
    { "Calc",     "Calc",   "MATH", "Keypad calculator",  "0-9 + - x / =",       NULL,             NULL,             kSprCalc,    0x2DD4BF },
    { "Torch",    "Torch",  "HW",   "SC2720 LED sink",    "0x40608DF4 ADI",      NULL,             NULL,             kSprTorch,   0xFDE047 },
    { "Settings", "Prefs",  "UI",   "Themes, Bright,",    "Auto-lock & Tools",   NULL,             NULL,             kSprSliders, 0xF472B6 },
    { "SysInfo",  "Info",   "SYS",  "Screen & battery", "Power details",      NULL,             NULL,             kSprChip,    0x818CF8 },
    /* Sub-apps */
    { "Pocket Snake", "Snake",  "GAME", "Wrap-around arena",  "D-pad / 2-4-6-8",     icon_snake_rgb,   icon_snake_mask,  NULL,        0x34D399 },
    { "Tetris",   "Tetris", "GAME", "Classic 10x15",      "OK/5 rot, 8 drop",    icon_tetris_rgb,  icon_tetris_mask, NULL,        0x38BDF8 },
    { "2048",     "2048",   "GAME", "Slide & merge",      "D-pad / 2-4-6-8",     NULL,             NULL,             kSpr2048,    0xFACC15 },
    { "X and O",  "Tic Tac Toe",    "GAME", "vs Nokia CPU AI",    "D-pad + OK",          NULL,             NULL,             kSprTTT,     0xFB7185 },
    { "Vibe",     "Vibe",   "HW",   "LDO_VIBR motor",     "0x40608E00 ADI",      NULL,             NULL,             kSprVibe,    0xFB7185 },
    { "Keypad",   "Keys",   "DIAG", "4x5 matrix + Power", "Live press map",      icon_keys_rgb,    icon_keys_mask,   NULL,        0x2DD4BF },
    { "Motion",   "Motion", "UI",   "6 ry@nOS palettes",  "Live swap [*]",       icon_themes_rgb,  icon_themes_mask, NULL,        0xF472B6 },
    { "Cover",    "Cover",  "LCD",  "128x160 front view", "GC9104 test",      icon_cover_rgb,   icon_cover_mask,  NULL,        0xFB923C },
    { "Music", "Music", "MEDIA", "", "", NULL, NULL, NULL, 0x77eebb },
    { "Camera", "Camera", "MEDIA", "", "", NULL, NULL, NULL, 0x77eebb },
    { "Bluetooth", "BT", "MEDIA", "", "", NULL, NULL, NULL, 0x77eebb },
    { "Photos", "Photos", "MEDIA", "", "", NULL, NULL, NULL, 0x77eebb },
    { "Ringer", "Ringer", "ALERT", "", "", NULL, NULL, NULL, 0xff758f },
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

static inline void service_pcm(void){
#if defined(UMS9117) && defined(CLASSIC_STANDALONE)
    extern void feed_output(void);
    feed_output();
#endif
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
            if(!(y&15) && rh>=16)service_pcm();
            uint16_t *row = fb + y * w;
            for (int x = x0; x < x1; x++) row[x] = c;
        }
    } else if (a256 > 0) {
        uint16_t c = c565(rgb);
        for (int y = y0; y < y1; y++) {
            if(!(y&15) && rh>=16)service_pcm();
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
        if(!(j&15) && b>=16)service_pcm();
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

static void draw_banana_scaled(uint16_t *fb, unsigned w, unsigned h, int x0, int y0, int scale) {
    if (scale < 1) scale = 1;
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
            uint16_t p = c565(c);
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++)
                    px_set(fb, w, h, x0 + x * scale + sx, y0 + y * scale + sy, p);
        }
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
    draw_banana_scaled(fb, w, h, x0, y0, 1);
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
            if(!(y&15))service_pcm();
            uint16_t *row = fb + y * w;
            for (unsigned x = 0; x < w; x++) row[x] = c;
        }
        for (unsigned y = mid; y < h; y++) {
            uint16_t c = c565(c_lerp(0xF8FAFC, 0xCBD5E1, (int)(((y - mid) * 256) / (h - mid))));
            if(!(y&15))service_pcm();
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
    if (!s->has_clock) { rf_strcpy(out, "Uptime", 24); return; }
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

/* Pocket Snake */
static void snake_spawn_food(rf_state_t *s) {
    if(s->snake_len>=SNAKE_MAX){s->snake_over=2;return;}
    uint8_t used[SNAKE_MAX]={0};
    for(int i=0;i<s->snake_len;i++)used[s->snake_y[i]*SNAKE_COLS+s->snake_x[i]]=1;
    int pick=rf_rand(s)%(SNAKE_MAX-s->snake_len);
    for(int k=0;k<SNAKE_MAX;k++)if(!used[k] && pick--==0){
        s->snake_food_x=k%SNAKE_COLS;s->snake_food_y=k/SNAKE_COLS;return;
    }
}

static void snake_reset(rf_state_t *s) {
    s->snake_len = 4; s->snake_dir = 0; s->snake_next_dir = 0;
    for (int i = 0; i < 4; i++) { s->snake_x[i] = (uint8_t)(8 - i); s->snake_y[i] = 6; }
    s->snake_paused=0; s->snake_score = 0; s->snake_over = 0; s->snake_tick_ms = s->time_ms;
    snake_spawn_food(s);
}

static void snake_step(rf_state_t *s) {
    if (s->snake_over || s->snake_paused) return;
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
    int ate = (nx == s->snake_food_x && ny == s->snake_food_y);
    /* The tail cell becomes free on a normal move. */
    for (int i = 0; i < s->snake_len-!ate; i++) {
        if (s->snake_x[i] == nx && s->snake_y[i] == ny) {
            s->snake_over = 1;
            if (s->snake_score > s->snake_best) s->snake_best = s->snake_score;
            trigger_vibe(s, 120);
            return;
        }
    }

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

static const int apps95[RF_HOME_GRID_COUNT]={RF_APP_GAMES,RF_APP_CLOCK,RF_APP_CALC,RF_APP_MUSIC,
    RF_APP_COVER,RF_APP_CAMERA,RF_APP_PHOTOS,RF_APP_BT,RF_APP_PHONE,RF_APP_MESSAGES,RF_APP_SETTINGS,RF_APP_RINGER};
static const int pocket_games[]={RF_APP_SNAKE,RF_APP_TTT,RF_APP_2048};
static void open_app(rf_state_t *s, int app) {
    s->from_settings=s->view==RF_VIEW_APP && s->active_app==RF_APP_SETTINGS;
    s->active_app = app;
    s->view = RF_VIEW_APP;
    s->start_open = 0;
    s->cc_open = 0;
    s->menu_anim_active = 0;
    s->app_opened_at = s->time_ms;
    s->app_anim_active = !s->reduced;
    s->dial_calling = 0;
    s->msg_reading = 0;
    if (app == RF_APP_GAMES) s->games_idx=0;
    else if (app == RF_APP_SNAKE) snake_reset(s);
    else if (app == RF_APP_TETRIS) tet_reset(s);
    else if (app == RF_APP_2048) g2048_reset(s);
    else if (app == RF_APP_TTT) ttt_reset(s);
    else if (app == RF_APP_CALC) calc_clear(s);
}

#include "media.h"
void rf_init(rf_state_t *s, const rf_hw_ops_t *ops, const rf_hw_info_t *info) {
    uint8_t *p = (uint8_t *)s;
    for (unsigned i = 0; i < sizeof(*s); i++) p[i] = 0;
    reset_gallery();memset(&player,0,sizeof(player));memset(&ringer,0,sizeof(ringer));disk.scanned=disk.songs=disk.pics=disk.incomplete=disk.ringtone_found=0;
    s->theme = RF_THEME_TEAL; s->green_lcd=0;
    s->view = RF_VIEW_LOCK;   /* Time-first lock / Nokia idle screen! */
    s->brightness = 85;
    s->auto_lock_sec = 45;
    s->volume_100 = 8 * RF_VOLUME_STEP;
    s->torch_level = 10;
    s->timer_total=s->timer_left=300000u;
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
        case RF_KEY_VOL_UP: return "VOL+";
        case RF_KEY_VOL_DOWN: return "VOL-";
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

enum { BOOT_MS = 1750, RESTART_MS = 5000, VOLUME_MS = 1350, SLIDE_MS = 140 };
enum { HOLD_DELAY_MS = 280, HOLD_RAMP_MS = 80 };

/* 8-bit fixed point, including both endpoints. */
static int smoothstep_ms(uint32_t t, unsigned start, unsigned duration) {
    if (t <= start) return 0;
    if (t >= start + duration) return 256;
    unsigned p = ((t - start) * 256u) / duration;
    return (int)((p*p*(768u-2*p) + 32768u) >> 16);
}

/* The meter briefly opens wide, then settles to a narrow indicator.
   Track width and visibility independently so a new keypress can
   reverse either motion in place, even during the last fade. */
static int volume_width(const rf_state_t *s) {
    if (!s->volume_visible || s->reduced) return 256;
    unsigned age = s->time_ms - s->volume_changed;
    if (age >= 440) return 256 - smoothstep_ms(age,440,235);
    return s->volume_width_from +
           ((256-s->volume_width_from)*smoothstep_ms(age,0,150) >> 8);
}

static int volume_alpha(const rf_state_t *s) {
    if (!s->volume_visible) return 0;
    if (s->reduced) return 256;
    unsigned age = s->time_ms - s->volume_changed;
    unsigned idle = s->time_ms - s->volume_released;
    if (!s->volume_dir && idle >= VOLUME_MS-190)
        return 256 - smoothstep_ms(idle,VOLUME_MS-190,190);
    return s->volume_alpha_from +
           ((256-s->volume_alpha_from)*smoothstep_ms(age,0,135) >> 8);
}

void rf_begin_boot(rf_state_t *s, uint32_t now_ms) {
    s->time_ms = s->last_step_ms = s->last_input_ms = s->boot_at = now_ms;
    s->booting = 1;
}

void rf_begin_restart(rf_state_t *s, uint32_t now_ms) {
    stop_music();
    rf_ringer_stop(s);
    if (s->torch_on) {
        s->torch_on = 0;
        if (s->ops.set_torch) s->ops.set_torch(0, 0);
    }
    if (s->vibe_active) {
        s->vibe_active = 0;
        if (s->ops.set_vibe) s->ops.set_vibe(0);
    }
    s->start_open = s->cc_open = s->from_settings = 0;
    s->app_anim_active = s->menu_anim_active = 0;
    s->booting = s->volume_visible = s->volume_dir = 0;
    s->music_vol_dir = s->pending_tap = 0;
    s->toast_timer_ms = 0;
    s->toast_text[0] = 0;
    s->restarting = 1;
    s->restart_at = now_ms;
    s->time_ms = s->last_step_ms = s->last_input_ms = now_ms;
}

static void rf_soft_restart(rf_state_t *s, uint32_t now_ms) {
    int has_clock = s->has_clock;
    int base_sec = s->base_sec_of_day;
    int base_day = s->base_day, base_month = s->base_month;
    int base_year = s->base_year, base_dow = s->base_dow;
    uint32_t sync_ms = s->clock_sync_ms;
    rf_hw_ops_t ops = s->ops;
    rf_hw_info_t info = s->info;
    rf_battery_t battery = s->battery;
    int green = s->green_lcd, reduced = s->reduced;
    int brightness = s->brightness, auto_lock = s->auto_lock_sec;
    int vol = s->volume_100, cover_closed = s->cover_closed;
    int snake_best = s->snake_best, tet_best = s->tet_best;
    int g2048_best = s->g2048_best, ttt_wins = s->ttt_wins, ttt_losses = s->ttt_losses;
    char pwr[sizeof(s->pwr_line)];
    memcpy(pwr, s->pwr_line, sizeof(pwr));

    rf_init(s, &ops, &info);
    s->has_clock = has_clock;
    s->base_sec_of_day = base_sec;
    s->base_day = base_day;
    s->base_month = base_month;
    s->base_year = base_year;
    s->base_dow = base_dow;
    s->clock_sync_ms = sync_ms;
    s->battery = battery;
    s->green_lcd = green;
    s->theme = green ? RF_THEME_GAMEBOY : RF_THEME_TEAL;
    s->reduced = reduced;
    s->brightness = brightness;
    s->auto_lock_sec = auto_lock;
    s->volume_100 = vol;
    s->cover_closed = cover_closed;
    s->snake_best = snake_best;
    s->tet_best = tet_best;
    s->g2048_best = g2048_best;
    s->ttt_wins = ttt_wins;
    s->ttt_losses = ttt_losses;
    memcpy(s->pwr_line, pwr, sizeof(pwr));
    rf_begin_boot(s, now_ms);
}

void rf_lock_on_close(rf_state_t *s) {
    int keep_music = (s->view == RF_VIEW_APP && s->active_app == RF_APP_MUSIC && player.playing);
    if (!keep_music) s->view = RF_VIEW_LOCK;
    s->start_open = s->cc_open = s->from_settings = 0;
    s->app_anim_active = s->menu_anim_active = 0;
    s->offset = s->offset_y = 0;
    s->msg_reading = s->dial_calling = 0;
    s->toast_timer_ms = s->toast_text[0] = 0;
    s->booting = s->volume_visible = 0;
    s->volume_dir = 0;
    s->music_vol_dir = s->pending_tap = 0;
    s->key_mask = 0;
}

static int volume_bound(int level) {
    return level < 0 ? 0 : level > RF_VOLUME_MAX ? RF_VOLUME_MAX : level;
}

/* After the first step, ease into one hundredth of a step per ms.
   Measure from the press so missed frames never slow down the sweep. */
static void volume_hold(rf_state_t *s) {
    uint32_t age = s->time_ms - s->volume_hold_at;
    if (age <= HOLD_DELAY_MS) return;
    uint32_t t = age - HOLD_DELAY_MS;
    if (t > RF_VOLUME_MAX + HOLD_RAMP_MS) t = RF_VOLUME_MAX + HOLD_RAMP_MS;
    int travel = t < HOLD_RAMP_MS ? t*t/(2*HOLD_RAMP_MS) : t-HOLD_RAMP_MS/2;
    s->volume_100 = volume_bound(s->volume_anchor + s->volume_dir*travel);
}

/* Hundredths of one volume step. A second press starts at the current height. */
static int volume_level(const rf_state_t *s) {
    int target = s->volume_100;
    uint32_t age = s->time_ms - s->volume_changed;
    if (s->reduced || !s->volume_visible || age >= SLIDE_MS) return target;
    int left = SLIDE_MS - (int)age;
    return target + (s->volume_from - target)*left*left/(SLIDE_MS*SLIDE_MS);
}

enum { DOUBLE_TAP_MS = 300 };
static void show_cover_volume(rf_state_t *s){
    if(!player.cover_vol_seen || s->time_ms-player.cover_vol_at>=1400u)player.cover_vol_start=s->time_ms;
    player.cover_vol_at=s->time_ms;
    player.cover_vol_seen=player.cover_wake=1;
}
static void cover_volume(rf_state_t *s,int dir,int held){
    s->volume_from=volume_level(s);
    s->volume_width_from=volume_width(s);
    s->volume_alpha_from=volume_alpha(s);
    s->volume_hold_at=held?s->music_vol_down_at:s->time_ms;
    s->volume_changed=held?s->music_vol_down_at+HOLD_DELAY_MS:s->time_ms;
    s->volume_released=s->time_ms;
    s->volume_visible=1;
    s->volume_dir=held?dir:0;
    s->volume_anchor=s->volume_100=volume_bound(s->volume_100+dir*RF_VOLUME_STEP);
    if(held)volume_hold(s);
    show_cover_volume(s);
    s->pending_tap=0;
}
static void cover_gesture_tick(rf_state_t *s){
    if(s->cover_closed && s->volume_dir)player.cover_vol_at=s->time_ms;
    if(!s->cover_closed || !player.playing){
        s->music_vol_dir=s->pending_tap=0;
        return;
    }
    if(s->music_vol_dir && s->time_ms-s->music_vol_down_at>=HOLD_DELAY_MS){
        cover_volume(s,s->music_vol_dir,1);
        s->music_vol_dir=0;
    }else if(s->pending_tap && !s->music_vol_dir && s->time_ms-s->tap_at>=DOUBLE_TAP_MS){
        cover_volume(s,s->pending_tap,0);
    }

}

void rf_key_event(rf_state_t *s, rf_key_t key, int is_down) {
    int dir = key == RF_KEY_VOL_UP ? 1 : key == RF_KEY_VOL_DOWN ? -1 : 0;
    if (dir && is_down && (s->key_mask & (1u << key))) return;
    if (key == RF_KEY_POWER) s->power_down = is_down;
    else if (key > 0 && key < 31) {
        if (is_down) s->key_mask |= (1u << (int)key);
        else s->key_mask &= ~(1u << (int)key);
    }
    s->last_key = key;
    s->last_key_down = is_down;
    if (is_down) { s->key_events++; s->last_input_ms = s->time_ms; }
    if (!is_down) {
#ifdef CLASSIC_STANDALONE
        if((key==RF_KEY_LEFT && scrub.dir==-1)||(key==RF_KEY_RIGHT && scrub.dir==1))
            scrub_tick(s,1);
#endif
        if (dir && dir == s->music_vol_dir) {
            cover_gesture_tick(s);
            if(s->music_vol_dir){
                s->music_vol_dir=0;
                if(s->pending_tap==dir){
                    s->pending_tap=0;
                    player.cover_vol_seen=0;
                    music_skip(s,dir,1);
                    trigger_vibe(s,22);
                }else{
                    s->pending_tap=dir;
                    s->tap_at=s->time_ms;
                }
                return;
            }
        }
        if (dir && dir == s->volume_dir) {
            /* A release can arrive between two frames. Freeze at that instant. */
            volume_hold(s);
            s->volume_dir = 0;
            s->volume_released = s->time_ms;
        }
        return;
    }

    if (s->restarting) {
        if (key == RF_KEY_LSOFT || key == RF_KEY_RSOFT || key == RF_KEY_HASH) {
            s->restarting = 0;
            show_toast(s, "Restart cancelled");
        }
        return;
    }

    if (s->booting) {
        /* Holding * during USB startup must not change the selected theme. */
        if (key != RF_KEY_OK && key != RF_KEY_VOL_UP && key != RF_KEY_VOL_DOWN) return;
        s->booting = 0;
    }
    if (dir) {
        if(s->cover_closed)show_cover_volume(s);
        if (player.playing && s->cover_closed) {
            if(s->volume_dir || s->music_vol_dir)return;
            if(s->pending_tap && (dir!=s->pending_tap || s->time_ms-s->tap_at>=DOUBLE_TAP_MS))
                cover_volume(s,s->pending_tap,0);
            s->music_vol_dir=dir;
            s->music_vol_down_at=s->time_ms;
            player.cover_wake=1;
            return;
        }
        if (s->volume_dir) volume_hold(s);
        s->volume_from = volume_level(s);
        s->volume_width_from = volume_width(s);
        s->volume_alpha_from = volume_alpha(s);
        s->volume_hold_at = s->volume_changed = s->time_ms;
        s->volume_visible = 1;
        s->volume_dir = dir;
        s->volume_100 = volume_bound(s->volume_100 + dir * RF_VOLUME_STEP);
        s->volume_anchor = s->volume_100;
        return;
    }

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
        if(s->active_app>=RF_APP_MUSIC){media_key(s,key);return;}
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
                if(key==RF_KEY_DOWN || key==RF_KEY_8)s->games_idx=(s->games_idx+1)%3;
                if(key==RF_KEY_UP || key==RF_KEY_2)s->games_idx=(s->games_idx+2)%3;
                if(key==RF_KEY_OK || key==RF_KEY_5 || key==RF_KEY_LSOFT)open_app(s,pocket_games[s->games_idx]);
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
                if(key==RF_KEY_OK || key==RF_KEY_5){
                    if(s->snake_over)snake_reset(s);
                    else s->snake_paused=!s->snake_paused;
                    s->snake_tick_ms=s->time_ms;
                    break;
                }
                if(s->snake_paused || s->snake_over)break;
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
                if(s->clock_mode==3 && !s->timer_running && (key==RF_KEY_UP || key==RF_KEY_DOWN)){
                    if(key==RF_KEY_UP && s->timer_total<5940000u)s->timer_total+=60000;
                    if(key==RF_KEY_DOWN && s->timer_total>60000)s->timer_total-=60000;
                    s->timer_left=s->timer_total;
                }
                if (key == RF_KEY_LEFT)  s->clock_mode = (s->clock_mode + 3) % 4;
                if (key == RF_KEY_RIGHT) s->clock_mode = (s->clock_mode + 1) % 4;
                if (key == RF_KEY_OK) {
                    if (s->clock_mode == 1) {
                        if (s->sw_running) { s->sw_accum_ms += s->time_ms - s->sw_start_ms; s->sw_running = 0; }
                        else { s->sw_start_ms = s->time_ms; s->sw_running = 1; }
                    } else if (s->clock_mode == 2) {
                        if(!s->pomo_rem_ms)s->pomo_rem_ms=1500000u;
                        s->clock_alert=0;
                        s->pomo_running = !s->pomo_running;
                        s->pomo_last_ms = s->time_ms;
                    } else if(s->clock_mode==3){
                        if(!s->timer_left)s->timer_left=s->timer_total;
                        s->timer_running=!s->timer_running;
                        s->timer_last=s->time_ms;
                        s->clock_alert=0;
                    }
                }
                if (key == RF_KEY_LSOFT) {
                    s->clock_alert=0;
                    if(s->clock_mode==3){s->timer_running=0;s->timer_left=s->timer_total;}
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
        const int n_items = 8;
        if (key == RF_KEY_LSOFT || key == RF_KEY_RSOFT || key == RF_KEY_HASH) { s->start_open = 0; s->menu_anim_active = 0; return; }
        if (key == RF_KEY_UP) s->start_idx = (s->start_idx + n_items - 1) % n_items;
        else if (key == RF_KEY_DOWN) s->start_idx = (s->start_idx + 1) % n_items;
        else if (key == RF_KEY_LEFT && s->start_idx == 1) toggle_motion(s, -1);
        else if (key == RF_KEY_RIGHT && s->start_idx == 1) toggle_motion(s, 1);
        else if (key == RF_KEY_OK) {
            if (s->start_idx == 0) { s->start_open = 0; s->menu_anim_active = 0; s->view = RF_VIEW_LOCK; }
            else if (s->start_idx == 1) toggle_motion(s, 1);
            else if (s->start_idx == 2) { s->start_open = 0; s->cc_open = 1; s->cc_idx = 0; s->menu_opened_at = s->time_ms; s->menu_anim_active = !s->reduced; }
            else if (s->start_idx == 3) open_app(s, RF_APP_GAMES);
            else if (s->start_idx == 4) open_app(s, RF_APP_COVER);
            else if (s->start_idx == 5) open_app(s, RF_APP_SYSINFO);
            else if (s->start_idx == 6) rf_begin_restart(s, s->time_ms);
            else if (s->start_idx == 7) {
                s->exit_requested = 1;
                if (s->ops.request_exit) s->ops.request_exit();
            }
        }
        return;
    }

    /* 4. CONTROL CENTER OVERLAY */
    if (s->cc_open) {
        const int n_items = 5;
        if (key == RF_KEY_RSOFT || key == RF_KEY_LSOFT) { s->cc_open = 0; s->menu_anim_active = 0; return; }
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
    if (key == RF_KEY_LSOFT) { s->start_open = 1; s->start_idx = 0; s->menu_opened_at = s->time_ms; s->menu_anim_active = !s->reduced; return; }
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
    else if(key==RF_KEY_OK){if(apps95[old]<0){s->cc_open=1;s->cc_idx=0;s->menu_opened_at=s->time_ms;s->menu_anim_active=!s->reduced;}else open_app(s,apps95[old]);return;}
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
    media_tick(s,now_ms);
    cover_gesture_tick(s);
    if (s->app_anim_active && now_ms - s->app_opened_at >= 210u) s->app_anim_active = 0;
    if (s->menu_anim_active && now_ms - s->menu_opened_at >= 180u) s->menu_anim_active = 0;
    /* Rebase at midnight so date, weekday and clock agree over timer wrap. */
    if (s->has_clock) {
        uint32_t midnight = (86400u - (uint32_t)s->base_sec_of_day)*1000u;
        while (now_ms - s->clock_sync_ms >= midnight) {
            s->clock_sync_ms += midnight;
            s->base_sec_of_day=0;
            s->base_dow=(s->base_dow+1)%7;
            if (++s->base_day > month_length(s->base_month,s->base_year)) {
                s->base_day=1;
                if (++s->base_month>12) { s->base_month=1; ++s->base_year; }
            }
            midnight=86400000u;
        }
    }
    if (s->restarting) {
        if (now_ms - s->restart_at >= RESTART_MS) {
            rf_soft_restart(s, now_ms);
        }
        return;
    }
    if (now_ms - s->boot_at >= BOOT_MS) s->booting = 0;
    if (s->volume_dir) {
        volume_hold(s);
        s->last_input_ms = now_ms;
    } else if (now_ms - s->volume_released >= VOLUME_MS) {
        s->volume_visible = 0;
    }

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

    if(s->clock_alert && now_ms-s->clock_alert_at>=8000)s->clock_alert=0;
    if(s->timer_running){
        unsigned elapsed=now_ms-s->timer_last;
        s->timer_last=now_ms;
        if(elapsed>=s->timer_left){
            s->timer_left=s->timer_running=0;
            s->clock_alert=1;
            s->clock_alert_at=now_ms;
            trigger_vibe(s,350);
            show_toast(s,"Timer done");
        }else s->timer_left-=elapsed;
    }
    if (s->pomo_running) {
        uint32_t pdt = now_ms - s->pomo_last_ms;
        s->pomo_last_ms = now_ms;
        if (pdt >= s->pomo_rem_ms) {
            s->pomo_rem_ms = 0; s->pomo_running = 0;
            trigger_vibe(s, 350);
            s->clock_alert=2; s->clock_alert_at=now_ms; show_toast(s,"Focus complete");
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
        if(s->cover_closed)s->snake_paused=1;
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

static void battery_label(const rf_battery_t *b, char *out) {
    if (b->bars_valid) {
        out[0]=(char)('0'+(b->bars<0?0:b->bars>4?4:b->bars));
        out[1]='/'; out[2]='4'; out[3]=' ';
        out[4]='b'; out[5]='a'; out[6]='r'; out[7]='s'; out[8]=0;
    } else if (b->raw) {
        rf_strcpy(out,"Sampling",12);
    } else {
        rf_strcpy(out,"--",8);
    }
}

static const char *charger_label(const rf_battery_t *b) {
    if (b->charging) return "Charging";
    if (!b->usb_online) return b->raw ? "On battery" : "--";
    switch (b->charger) {
    case CHGR_SDP: return "USB (SDP)";
    case CHGR_CDP: return "USB (CDP)";
    case CHGR_DCP: return "Wall (DCP)";
    default: return "USB power";
    }
}

static const char *trim_message(enum trim_state ts) {
    switch (ts) {
    case TRIM_OK: return "eFuse trim OK";
    case TRIM_BOARD: return "Board trim";
    case TRIM_PROTECTED: return "Trim guard: locked";
    case TRIM_BUSY: return "Trim guard: busy";
    case TRIM_TIMEOUT: return "Trim read timed out";
    case TRIM_IO: return "Trim ADI write fail";
    case TRIM_ID: return "Unknown PMIC";
    default: return "Voltage trend only";
    }
}

static const char *gauge_message(const rf_battery_t *b) {
    if (b->charging) return "Charging";
    if (b->usb_online && b->mv) return "USB online / mV live";
    if (b->estimated_ocv) return "Generic 4.2V OCV est.";
    if (b->estimated) return "Calibrated estimate";
    if (b->valid) return "Board reading";
    if (b->mv) return b->average ? "Calibrated voltage" : "Sampling 10s avg...";
    if (b->raw) {
        if (!b->average) return "Measuring for 10 seconds";
        return trim_message(b->trim_status);
    }
    switch(b->status) {
    case GAUGE_TIMEOUT: return "Gauge read timed out";
    case GAUGE_ID: return "Unknown gauge model";
    case GAUGE_DISABLED: return "Gauge switched off";
    case GAUGE_CLOCK: return "Gauge clock off";
    case GAUGE_RESET: return "Gauge held in reset";
    case GAUGE_CONFIG: return "Sensor not configured";
    case GAUGE_WAIT: return "Waiting for sample";
    case GAUGE_RANGE: return "Invalid sensor reading";
    default: return "No gauge signal";
    }
}

static void draw_battery_icon(const rf_battery_t *b, uint16_t *fb, unsigned w, unsigned h, int bx, int by) {
    int powered = b->charging || b->usb_online;
    int bars = b->bars_valid ? (b->bars<0?0:b->bars>4?4:b->bars) : -1;
    uint32_t color = powered ? 0x58ffae : bars < 0 ? 0xc1dedc :
        bars==0 ? 0xff746f : bars==1 ? 0xffd276 : 0xf3fffa;
    stroke_rrect(fb,w,h,bx,by,20,12,2,color,256);
    fill_rect(fb,w,h,bx+20,by+3,2,6,color,224);
    if (bars >= 0) {
        /* Four discrete classic Nokia-style bars (3x8 px, 1 px gap). */
        for (int i=0;i<4;i++) {
            int x=bx+2+i*4;
            if (i<bars) fill_rect(fb,w,h,x,by+2,3,8,color,256);
            else fill_rect(fb,w,h,x,by+2,3,8,color,42);
        }
    } else if (b->raw && !powered) {
        for (int i=0;i<12;i++) {
            int step = i<4 ? -2 : i<8 ? i-5 : 2;
            fill_rect(fb,w,h,bx+4+i,by+5-step*b->trend,1,2,color,256);
        }
    } else if (!powered) {
        fill_rect(fb,w,h,bx+7,by+5,6,2,color,180);
    }
    if (powered) {
        static const uint8_t bolt[]={2,6,12,30,6,12,8};
        fill_rrect(fb,w,h,bx+6,by+1,8,10,2,0x05251f,256);
        for (int y=0;y<7;y++) for (int x=0;x<5;x++)
            if (bolt[y] & (16>>x)) fill_rect(fb,w,h,bx+7+x,by+2+y,1,1,0xc6ff88,256);
    }
}

static void draw_battery(const rf_battery_t *b, uint16_t *fb, unsigned w, unsigned h) {
    draw_battery_icon(b,fb,w,h,213,4);
}

/* Shared 240 by 20 status bar. */
static void draw_topbar(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    const rf_palette_t *p = &kPalettes[s->theme];
    fill_rect(fb, w, h, 0, 0, (int)w, 20, p->bar_bg, p->bar_a);
    fill_rect(fb, w, h, 0, 19, (int)w, 1, p->border, 105);

    draw_text_sm(fb,w,h,6,5,"Tigger ka fone",0xffffff);
    char tbuf[8]; fmt_hhmm(s, tbuf);
    draw_text_sm(fb,w,h,176,5,tbuf,0xffffff);
    draw_battery(&s->battery,fb,w,h);
}
static void bevel(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b){
 int r=b>=24?13:6;
 if(a==240){x+=5;y+=1;a-=10;b-=4;}
 fill_rrect(fb,w,h,x,y,a,b,r,0x9aa6ae,256);
 fill_rrect(fb,w,h,x,y,a,b-2,r,0xdde3ea,256);
 stroke_rrect(fb,w,h,x,y,a,b-2,r,0xffffff,193);
}
static void rbevel_panel(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int rad,unsigned fill){
 (void)rad;
 fill_rect(fb,w,h,x,y,a,b,fill,256);
 fill_rect(fb,w,h,x,y,a,1,0xffffff,240);
 fill_rect(fb,w,h,x,y,1,b,0xffffff,240);
 fill_rect(fb,w,h,x,y+b-1,a,1,0x3f4e60,240);
 fill_rect(fb,w,h,x+a-1,y,1,b,0x3f4e60,240);
}
static void rbevel_well(uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,int rad,unsigned fill){
 (void)rad;
 fill_rect(fb,w,h,x-1,y-1,a+2,b+2,0x556272,225);
 fill_rect(fb,w,h,x,y,a,b,fill,256);
 fill_rect(fb,w,h,x-1,y+b,a+2,1,0xffffff,235);
 fill_rect(fb,w,h,x+a,y-1,1,b+2,0xffffff,235);
}
static void draw_win_frame(const rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,unsigned ink,unsigned mint){
 (void)ink; (void)mint;
 int g=s->green_lcd;
 unsigned win=g?0xc7dbc9:0xcfd7e0;
 /* Crisp sharp 90-degree Win95 window chassis matching the secondary deck */
 fill_rect(fb,w,h,x+3,y+3,a,b,0x000000,95);
 fill_rect(fb,w,h,x,y,a,b,win,256);
 fill_rect(fb,w,h,x,y,a,1,0xffffff,245);
 fill_rect(fb,w,h,x,y,1,b,0xffffff,245);
 fill_rect(fb,w,h,x+1,y+1,a-2,1,0xffffff,150);
 fill_rect(fb,w,h,x+1,y+1,1,b-2,0xffffff,150);
 fill_rect(fb,w,h,x,y+b-1,a,1,0x1d2938,240);
 fill_rect(fb,w,h,x+a-1,y,1,b,0x1d2938,240);
 fill_rect(fb,w,h,x+1,y+b-2,a-2,1,0x647282,210);
 fill_rect(fb,w,h,x+a-2,y+1,1,b-2,0x647282,210);
}
static void draw_win_titlebar(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int x,int y,int a,int b,const char *title){
 int g=s->green_lcd;
 unsigned lcol=g?0x185240:0x0c2461;
 unsigned rcol=g?0x328564:0x1f6fd0;
 for(int i=0;i<a-6;i++){
   unsigned c=c_lerp(lcol,rcol,(i*256)/(a-6));
   fill_rect(fb,w,h,x+3+i,y+3,1,b-2,c,256);
 }
 /* Crisp upper sheen + dark Win95 bottom divider */
 fill_rect(fb,w,h,x+3,y+3,a-6,(b-2)/2,0xffffff,38);
 fill_rect(fb,w,h,x+3,y+b+1,a-6,1,0x071226,165);
 /* macOS traffic-light window controls (left) */
 static const unsigned dots[3]={0xff5f56,0xffbd2e,0x27c93f};
 static const unsigned rims[3]={0xa82a24,0xa36e0d,0x147a25};
 for(int i=0;i<3;i++){
   int dx=x+12+11*i, dy=y+b/2+2;
   fill_circle(fb,w,h,dx,dy,4,rims[i],230);
   fill_circle(fb,w,h,dx,dy,3,dots[i],256);
   px_set(fb,w,h,dx-1,dy-1,c565(0xfff6f2));
 }
 /* Centered crisp title with subtle shadow */
 draw_text_sm_c(fb,w,h,x+a/2+8,y+10,title,0x061024);
 draw_text_sm_c(fb,w,h,x+a/2+7,y+9,title,0xffffff);
 /* Win95 crisp mini-bevel chip badge (right) */
 rbevel_panel(fb,w,h,x+a-22,y+7,14,12,0,0xe2e8f0);
 fill_rect(fb,w,h,x+a-19,y+10,8,2,lcol,235);
 fill_rect(fb,w,h,x+a-19,y+13,8,2,rcol,200);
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
    int sc=scale>=5?3:scale>=3?2:1;
    draw_text_big_c(fb,w,h,cx,y+(11*scale-FONT_LG_H*sc)/2,hm,col,sc);
}
#include "tape.h"
int rf_music_active(void){return ringer.playing||(player.playing&&!player.paused);}
int rf_music_playing(void){return ringer.playing||player.playing;}
int rf_music_consume_wake(void){int w=player.cover_wake;player.cover_wake=0;return w;}
int rf_ui_animating(const rf_state_t *s){
    return s->booting || s->restarting || s->volume_visible || s->app_anim_active || s->menu_anim_active ||
           (s->view==RF_VIEW_HOME && s->time_ms-s->moved<240u) ||
           (s->view==RF_VIEW_APP && s->active_app==RF_APP_MUSIC && player.playing && !player.paused);
}
static void draw_cover_battery(const rf_state_t *s, uint16_t *fb, unsigned w, unsigned h, int y) {
    const rf_battery_t *b = &s->battery;
    if (!b->bars_valid && !b->raw && !b->usb_online) return;
    int px = (int)w / 2 - 11;
    fill_rrect(fb, w, h, px - 5, y - 2, 32, 16, 8, 0x05202d, 195);
    draw_battery_icon(b, fb, w, h, px, y);
}

static unsigned watch_ms(const rf_state_t *s){
    return s->sw_accum_ms+(s->sw_running?s->time_ms-s->sw_start_ms:0);
}

static void time_meter(uint16_t *fb,unsigned w,unsigned h,int x,int y,int width,unsigned pct,unsigned col){
    for(int i=0;i<20;i++){
        int a=x+i*width/20,b=x+(i+1)*width/20;
        fill_rect(fb,w,h,a,y,b-a-1,5,i*5<(int)pct?col:0x345063,256);
    }
}

static void clock_cover(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,const char *hm){
    int g=s->green_lcd;
    const unsigned mint=g?0x8ef0a8:0x66f0d0,gold=0xffca76;
    unsigned ink=g?0x0d2b22:0x0c1e38,well=g?0x061b18:0x071224;
    cover_frame(s,fb,w,h);
    cover_bar(s,fb,w,h,hm,s->clock_alert?"DONE":"LIVE",0,1);
    unsigned elapsed=watch_ms(s);
    int on[]={s->timer_running,s->pomo_running,s->sw_running};
    int count=on[0]+on[1]+on[2];
    const char *label[]={"TIMER","FOCUS","STOPWATCH"};
    unsigned value[]={s->timer_left+999,s->pomo_rem_ms+999,elapsed};
    unsigned pct[]={s->timer_total?s->timer_left*100/s->timer_total:0,s->pomo_rem_ms/15000,elapsed%60000/600};
    unsigned colors[]={gold,mint,0x99caff};
    int done=s->clock_alert;
    if(done){
        on[0]=done==1;on[1]=done!=1;on[2]=0;count=1;
        value[0]=value[1]=0;pct[0]=pct[1]=100;
    }
    int y=32;
    for(int i=0;i<3;i++)if(on[i]){
        char t[8];fmt_mmss(value[i],t);
        int height=75/count;
        cover_win95_bevel(fb,w,h,15,y,98,height-1,1,well);
        if(count==1){
            draw_text_sm_c(fb,w,h,64,y+10,label[i],colors[i]);
            digits(fb,w,h,64,y+28,t,2,0xf5fbff);
            time_meter(fb,w,h,20,y+60,88,pct[i],colors[i]);
        }else{
            draw_text_sm(fb,w,h,19,y+height/2-7,i==2?"SW":i?"FO":"TM",colors[i]);
            digits(fb,w,h,76,y+height/2-13,t,2,0xf5fbff);
            fill_rect(fb,w,h,19,y+height-5,pct[i]*90/100,2,colors[i],256);
        }
        y+=height;
    }
    draw_text_sm_c(fb,w,h,64,110,done?"COMPLETE":count>1?"MULTIPLE ACTIVE":on[2]?"COUNTING UP":"TIME LEFT",ink);
    cover_win95_bevel(fb,w,h,15,123,98,20,1,g?0xdcead9:0xe4e9ef);
    if(player.playing && !player.paused){
        music_meter(fb,w,h,20,139,g?0x217954:0x1f6fd0,ink);
        draw_text_sm(fb,w,h,53,129,"Playing",ink);
    }else draw_text_sm_c(fb,w,h,64,129,done?"DONE":"RUNNING",ink);
}

#include "spidey_art.h"
static void spidey_line(uint16_t *fb,unsigned w,unsigned h,int x0,int y0,int x1,int y1,
                        int cx0,int cy0,int cx1,int cy1,unsigned col,int alpha){
    int dx=x1>x0?x1-x0:x0-x1,dy=y1>y0?y1-y0:y0-y1;
    int sx=x0<x1?1:-1,sy=y0<y1?1:-1,err=dx-dy;
    for(;;){
        if(x0>=cx0 && x0<cx1 && y0>=cy0 && y0<cy1)px_blend(fb,w,h,x0,y0,col,alpha);
        if(x0==x1 && y0==y1)break;
        int e2=2*err;
        if(e2>-dy){err-=dy;x0+=sx;}
        if(e2<dx){err+=dx;y0+=sy;}
    }
}
static void draw_spidey(uint16_t *fb,unsigned w,unsigned h,int x,int y,int clip_y0,int clip_y1,unsigned rim,int rim_a){
    for(int j=0;j<SPIDEY_H;j++){
        int py=y+j;
        if(py>=clip_y0 && py<clip_y1 && (unsigned)py<h){
            for(int i=0;i<SPIDEY_W;i++){
                if(!spidey_data[j*SPIDEY_W+i])continue;
                int sx=x+i+1,sy=py+1;
                if(sy<clip_y1 && (unsigned)sy<h)px_blend(fb,w,h,sx,sy,0x040712,135);
                if(rim_a>0){
                    int edge=(i==0||i==SPIDEY_W-1||j==0||j==SPIDEY_H-1||
                              !spidey_data[j*SPIDEY_W+i-1]||!spidey_data[j*SPIDEY_W+i+1]||
                              !spidey_data[(j-1)*SPIDEY_W+i]||!spidey_data[(j+1)*SPIDEY_W+i]);
                    if(edge){
                        if(i>0 && !spidey_data[j*SPIDEY_W+i-1])px_blend(fb,w,h,x+i-1,py,rim,rim_a);
                        if(i<SPIDEY_W-1 && !spidey_data[j*SPIDEY_W+i+1])px_blend(fb,w,h,x+i+1,py,rim,rim_a);
                        if(j>0 && !spidey_data[(j-1)*SPIDEY_W+i])px_blend(fb,w,h,x+i,py-1,rim,rim_a);
                    }
                }
            }
        }
    }
    for(int j=0;j<SPIDEY_H;j++){
        int py=y+j;
        if(py<clip_y0 || py>=clip_y1 || (unsigned)py>=h)continue;
        for(int i=0;i<SPIDEY_W;i++){
            unsigned idx=spidey_data[j*SPIDEY_W+i];
            if(!idx)continue;
            px_set(fb,w,h,x+i,py,c565(spidey_pal[idx]));
        }
    }
}
static void draw_web_corners(uint16_t *fb,unsigned w,unsigned h,int x,int y,int rw,int rh,unsigned col){
    /* Classic comic curved corner cobwebs (4 spokes + 3 dipped arcs). */
    static const int sx[4]={8,18,29,39},sy[4]={35,28,18,7};
    int cx1=x+rw,cy1=y+rh;
    for(int k=0;k<4;k++){
        spidey_line(fb,w,h,x,y,x+sx[k],y+sy[k],x,y,cx1,cy1,col,165);
        spidey_line(fb,w,h,cx1-1,y,cx1-1-sx[k],y+sy[k],x,y,cx1,cy1,col,165);
    }
    for(int r=11;r<=31;r+=10){
        for(int a=0;a<r;a++){
            int b=r-a;
            int sag=(a*(r-a))/(r*3+1);
            int px=a-sag,py=b-sag;
            if(px>=0 && px<rw && py>=0 && py<rh){
                px_blend(fb,w,h,x+px,y+py,col,125);
                px_blend(fb,w,h,cx1-1-px,y+py,col,125);
            }
        }
    }
}
static void draw_spidey_scene(uint16_t *fb,unsigned w,unsigned h,int x,int y,int rw,int rh,
                              int g,unsigned time_ms,int active,int reduced,int is_cover){
    int pulse=active && ((time_ms/220)&1);
    int ph=(time_ms/130)&3;
    int bounce=(active && !reduced)?(ph==1?1:ph==2?2:ph==3?1:0):0;
    int cx=x+rw/2,yb=y+rh;
    /* 1. Twilight sky gradient (shifts warm crimson-indigo on alert pulse!) */
    unsigned top_c=pulse?(g?0x1a0c13:0x1b0920):(g?0x051714:0x061326);
    unsigned bot_c=pulse?(g?0x4c1d28:0x541b35):(g?0x174d3d:0x1a4670);
    for(int row=0;row<rh;row++){
        unsigned c=c_lerp(top_c,bot_c,(row*256)/(rh>1?rh-1:1));
        fill_rect(fb,w,h,x,y+row,rw,1,c,256);
    }
    /* 2. Twinkling pixel stars */
    static const unsigned char stx[10]={11,28,47,68,84,14,38,61,79,92};
    static const unsigned char sty[10]={16,12,24,14,19,31,27,29,34,25};
    for(int i=0;i<10;i++){
        int sx=x+((int)stx[i]*rw)/104,sy=y+((int)sty[i]*rh)/96;
        int tw=((time_ms/260)+i)&3;
        px_blend(fb,w,h,sx,sy,tw==0?0xffffff:(pulse?0xffd2d8:0x9ad8ff),tw==0?235:130);
    }
    /* 3. Pulsing comic spotlight rings behind hero */
    int scy=yb-44;
    unsigned spot=pulse?0xff3b5c:(g?0x58e6a6:0x38b6ff);
    unsigned spot2=pulse?0xffb703:(g?0x93f5ca:0x7ce8ff);
    fill_circle(fb,w,h,cx,scy,is_cover?36:44,spot,pulse?42:26);
    fill_circle(fb,w,h,cx,scy,is_cover?26:32,spot2,pulse?52:30);
    fill_circle(fb,w,h,cx,scy,is_cover?17:20,pulse?0xffedd5:0xc2f0ff,pulse?44:22);
    /* 4. Two-layer NYC skyline canyon framing the minifigure */
    unsigned back_b=pulse?(g?0x26121a:0x221030):(g?0x092420:0x0b213d);
    unsigned front_b=g?0x040d0c:0x040914;
    static const unsigned char bw_pct[8]={0,14,26,38,52,65,78,90};
    static const unsigned char bh_b[8]={34,44,29,22,25,38,48,31};
    static const unsigned char bh_f[8]={26,34,18,12,13,20,36,24};
    for(int i=0;i<8;i++){
        int bx=x+((int)bw_pct[i]*rw)/100;
        int bnext=(i<7)?(x+((int)bw_pct[i+1]*rw)/100):(x+rw);
        int bwid=bnext-bx+1;
        int bhy=((int)bh_b[i]*rh)/96;
        fill_rect(fb,w,h,bx,yb-bhy,bwid,bhy,back_b,256);
        int fhy=((int)bh_f[i]*rh)/96;
        fill_rect(fb,w,h,bx,yb-fhy,bwid,fhy,front_b,256);
        /* Warm glowing apartment windows */
        for(int wy=yb-fhy+4;wy<yb-5;wy+=5){
            for(int wx=bx+2;wx<bnext-2;wx+=4){
                if((((wx*7+wy*13+i*5)&7)>3)){
                    unsigned wc=(((time_ms/480)+wx+wy)&7)==0?0xffe89e:(pulse?0xff9e7d:0xffcb66);
                    fill_rect(fb,w,h,wx,wy,2,2,wc,210);
                }
            }
        }
        /* Rooftop antenna spire on side towers */
        if(i==1 || i==6)fill_rect(fb,w,h,bx+bwid/2,yb-bhy-7,1,7,front_b,256);
    }
    /* 5. Curved corner cobwebs + hanging center silk thread */
    spidey_line(fb,w,h,cx,y,cx,yb-SPIDEY_H+4,x,y,x+rw,yb,g?0x8ae8c0:0x9bd6ff,110);
    draw_web_corners(fb,w,h,x,y,rw,rh,pulse?0xff8ca0:(g?0x68c4a0:0x6095cc));
    /* 6. Comic Spider-Sense zing ticks radiating around head when active! */
    int sy=yb-SPIDEY_H+3-bounce;
    if(active){
        int zoff=pulse?2:0;
        unsigned zcol=pulse?0xffe066:(g?0x9ef5be:0x7ce8ff);
        int hy=sy+16;
        spidey_line(fb,w,h,cx-20-zoff,hy-4,cx-27-zoff,hy-8,x,y,x+rw,yb,zcol,240);
        spidey_line(fb,w,h,cx-21-zoff,hy+2,cx-29-zoff,hy+2,x,y,x+rw,yb,zcol,240);
        spidey_line(fb,w,h,cx-20-zoff,hy+8,cx-26-zoff,hy+12,x,y,x+rw,yb,zcol,240);
        spidey_line(fb,w,h,cx+20+zoff,hy-4,cx+27+zoff,hy-8,x,y,x+rw,yb,zcol,240);
        spidey_line(fb,w,h,cx+21+zoff,hy+2,cx+29+zoff,hy+2,x,y,x+rw,yb,zcol,240);
        spidey_line(fb,w,h,cx+20+zoff,hy+8,cx+26+zoff,hy+12,x,y,x+rw,yb,zcol,240);
    }
    /* 7. Grounded authentic LEGO Spider-Man pixel-art sprite */
    draw_spidey(fb,w,h,cx-SPIDEY_W/2,sy,y,yb,pulse?0xffd166:0x68d4ff,pulse?185:(active?95:0));
    /* 8. Animated Win95 LED equalizer bars flanking hero when active */
    if(active){
        int bars=is_cover?3:6;
        int bw=is_cover?2:4,gap=is_cover?4:6;
        int maxh=is_cover?28:38;
        int bt=time_ms/85;
        for(int b=0;b<bars;b++){
            unsigned hval=((unsigned)((bt*(b+3)+b*17)%11));
            int bh=4+(int)((hval*(unsigned)maxh)/10u);
            int lx=x+(is_cover?3:10)+b*gap;
            int rx=x+rw-(is_cover?5:14)-b*gap;
            for(int sy_b=0;sy_b<bh;sy_b+=3){
                unsigned ec=sy_b>maxh*2/3?0xff4d6d:(sy_b>maxh/3?0xffe066:0x39e58c);
                fill_rect(fb,w,h,lx,yb-4-sy_b,bw,2,ec,235);
                fill_rect(fb,w,h,rx,yb-4-sy_b,bw,2,ec,235);
            }
        }
    }
    /* 9. Foreground rooftop parapet ledge (grounds sprite legs cleanly!) */
    fill_rect(fb,w,h,x,yb-2,rw,2,0x03060f,256);
    fill_rect(fb,w,h,x,yb-3,rw,1,pulse?0xff4d6d:(g?0x3a8770:0x2b5580),170);
}
static void media_icon(uint16_t *fb,unsigned w,unsigned h,int x,int y,int app,int scale);
static void draw_bolt(uint16_t *fb,unsigned w,unsigned h,int x,int y,unsigned col){
    /* Crisp 6x9 pixel lightning bolt */
    fill_rect(fb,w,h,x+3,y,2,2,col,256);
    fill_rect(fb,w,h,x+2,y+2,2,1,col,256);
    fill_rect(fb,w,h,x+1,y+3,4,2,col,256);
    fill_rect(fb,w,h,x+2,y+5,2,1,col,256);
    fill_rect(fb,w,h,x+1,y+6,2,2,col,256);
    px_set(fb,w,h,x+1,y+8,c565(col));
}
static const char *charge_src_short(const rf_battery_t *b){
    switch(b->charger){
    case CHGR_DCP: return "Wall";
    case CHGR_CDP: return "CDP";
    case CHGR_SDP: return "USB";
    default:       return "USB";
    }
}
static void fmt_charge_label(const rf_battery_t *b,char *out){
    int n=0;
    if(b->bars_valid){
        out[n++]='0'+(char)(b->bars<0?0:b->bars>4?4:b->bars);
        out[n++]='/';out[n++]='4';out[n++]=' ';
    }
    const char *src=charge_src_short(b);
    while(*src && n<22)out[n++]=*src++;
    out[n]=0;
}
static void draw_charging_popup(const rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int is_cover){
    const rf_battery_t *b=&s->battery;
    if(!(b->usb_online || b->charging))return;
    int g=s->green_lcd;
    unsigned win=g?0xc7dbc9:0xd4dce6,ink=g?0x0c2c22:0x0b1d38;
    unsigned well=g?0x08221e:0x0a1c30;
    unsigned lcol=g?0x0f5c43:0x0b5e42,rcol=g?0x2bb57c:0x22b573;
    unsigned bar_hi=g?0x72f5b4:0x4ff09d;
    int anim=s->reduced?0:(int)((s->time_ms/90)%100);
    char label[24];
    fmt_charge_label(b,label);
    if(is_cover){
        int px=8,py=100,pw=112,ph=42;
        fill_rect(fb,w,h,px+2,py+2,pw,ph,0x030810,145);
        cover_win95_bevel(fb,w,h,px,py,pw,ph,0,win);
        for(int i=0;i<pw-4;i++)fill_rect(fb,w,h,px+2+i,py+2,1,12,c_lerp(lcol,rcol,(i*256)/(pw-4)),256);
        fill_rect(fb,w,h,px+2,py+2,pw-4,5,0xffffff,32);
        fill_rect(fb,w,h,px+5,py+6,3,3,0xff5f56,256);
        fill_rect(fb,w,h,px+10,py+6,3,3,0xffbd2e,256);
        fill_rect(fb,w,h,px+15,py+6,3,3,0x27c93f,256);
        draw_text_sm_c(fb,w,h,px+65,py+3,"CHARGING",0xffffff);
        draw_bolt(fb,w,h,px+7,py+17,0x0f7a49);
        int bx=px+17,by=py+18,bw=pw-24,bh=8;
        cover_win95_bevel(fb,w,h,bx,by,bw,bh,1,well);
        int fillw=b->bars_valid?(((bw-4)*(b->bars<0?0:b->bars>4?4:b->bars))/4):(bw-4);
        if(b->bars_valid){
            if(fillw>0)fill_rect(fb,w,h,bx+2,by+2,fillw,bh-4,bar_hi,256);
            int sx=bx+2+((anim*(fillw>8?fillw-8:1))/100);
            if(fillw>8)fill_rect(fb,w,h,sx,by+2,6,bh-4,0xffffff,130);
        }else{
            int seg=22,sx=bx+2+((anim*(bw-4-seg))/100);
            fill_rect(fb,w,h,sx,by+2,seg,bh-4,bar_hi,256);
        }
        draw_text_sm_c(fb,w,h,px+pw/2,py+29,label,ink);
        return;
    }
    /* Inner 240x320 compact floating Win95 x macOS charging popup (leaves clock & main controls clear!) */
    int px=26,py=(s->view==RF_VIEW_LOCK)?216:236,pw=188,ph=42;
    fill_rect(fb,w,h,px+3,py+3,pw,ph,0x030810,130);
    rbevel_panel(fb,w,h,px,py,pw,ph,0,win);
    for(int i=0;i<pw-4;i++)fill_rect(fb,w,h,px+2+i,py+2,1,13,c_lerp(lcol,rcol,(i*256)/(pw-4)),256);
    fill_rect(fb,w,h,px+2,py+2,pw-4,5,0xffffff,34);
    fill_rect(fb,w,h,px+6,py+6,4,4,0xff5f56,256);
    fill_rect(fb,w,h,px+12,py+6,4,4,0xffbd2e,256);
    fill_rect(fb,w,h,px+18,py+6,4,4,0x27c93f,256);
    draw_text_sm(fb,w,h,px+29,py+3,"Charging",0xffffff);
    draw_text_sm(fb,w,h,px+pw-8-rf_strlen(charge_src_short(b))*FONT_SM_W,py+3,charge_src_short(b),0xd8ffeb);
    draw_bolt(fb,w,h,px+9,py+22,0x0f7a49);
    int bx=px+22,by=py+20,bw=100,bh=14;
    rbevel_well(fb,w,h,bx,by,bw,bh,0,well);
    if(b->bars_valid){
        int bars=b->bars<0?0:b->bars>4?4:b->bars;
        int fw=((bw-4)*bars)/4;
        if(fw>0)fill_rect(fb,w,h,bx+2,by+2,fw,bh-4,bar_hi,256);
        if(fw>10){
            int sx=bx+2+((anim*(fw-8))/100);
            fill_rect(fb,w,h,sx,by+2,7,bh-4,0xffffff,135);
        }
    }else{
        int seg=26,sx=bx+2+((anim*(bw-4-seg))/100);
        fill_rect(fb,w,h,sx,by+2,seg,bh-4,bar_hi,256);
    }
    char right[16];
    if(b->bars_valid){
        int bars=b->bars<0?0:b->bars>4?4:b->bars;
        right[0]=(char)('0'+bars);right[1]='/';right[2]='4';right[3]=0;
    }else{right[0]='O';right[1]='N';right[2]=0;}
    draw_text_md_c(fb,w,h,px+154,py+20,right,ink);
}
static void cover_content(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    char hm[8],date[24];fmt_hhmm(s,hm);fmt_date(s,date);
    if(s->ringer_active){
        int g=s->green_lcd,pulse=(s->time_ms/220)&1;
        unsigned win=g?0xc7dbc9:0xcfd7e0,well=g?0x061b18:0x07182a,ink=g?0x0c2c22:0x0b1d38;
        unsigned lcol=pulse?0x8f1022:(g?0x185240:0x0c2461);
        unsigned rcol=pulse?0xe0243c:(g?0x328564:0x1f6fd0);
        if(g)world(fb,w,h,5);else fill_rect(fb,w,h,0,0,w,h,0x007e81,256);
        /* Drop shadow + single crisp Win95 x macOS alert window */
        fill_rect(fb,w,h,8,8,116,148,0x040b14,120);
        cover_win95_bevel(fb,w,h,6,6,116,148,0,win);
        if(pulse)stroke_rrect(fb,w,h,6,6,116,148,0,0xff4d6d,235);
        /* Gradient titlebar with macOS traffic dots & blinking status LED */
        for(int i=0;i<112;i++)fill_rect(fb,w,h,8+i,8,1,16,c_lerp(lcol,rcol,(i*256)/112),256);
        fill_rect(fb,w,h,8,8,112,7,0xffffff,34);
        fill_circle(fb,w,h,14,16,2,0xff5f56,256);
        fill_circle(fb,w,h,21,16,2,0xffbd2e,256);
        fill_circle(fb,w,h,28,16,2,0x27c93f,256);
        draw_text_sm_c(fb,w,h,73,12,pulse?"RINGING!":hm,0x061024);
        draw_text_sm_c(fb,w,h,72,11,pulse?"RINGING!":hm,0xffffff);
        if(s->battery.usb_online||s->battery.charging)draw_bolt(fb,w,h,109,11,0x72f5b4);
        else fill_circle(fb,w,h,112,16,2,pulse?0xffe066:0x6cf0d6,256);
        /* Framed dynamic LEGO Spider-Man skyline scene */
        cover_win95_bevel(fb,w,h,10,27,108,97,1,well);
        draw_spidey_scene(fb,w,h,12,29,104,93,g,s->time_ms,1,s->reduced,1);
        if(pulse)stroke_rrect(fb,w,h,10,27,108,97,0,0xff4d6d,230);
        /* Crisp framed comic ribbon badge (zero collision with corner webs!) */
        fill_rect(fb,w,h,21,32,86,13,0x030710,160);
        fill_rect(fb,w,h,20,31,86,13,pulse?0xc82333:(g?0x082720:0x0b1f36),245);
        stroke_rrect(fb,w,h,20,31,86,13,0,pulse?0xffe066:(g?0x93e6ae:0x6cf0d6),235);
        draw_text_sm_c(fb,w,h,64,33,pulse?"SPIDEY ALERT":"ALERT ACTIVE",pulse?0xffe066:(g?0x93e6ae:0x6cf0d6));
        /* Raised bottom badge with user signature: ry@n <3 */
        cover_win95_bevel(fb,w,h,10,127,108,22,0,pulse?0xffd6db:(g?0xdcead9:0xe4e9ef));
        if(pulse)stroke_rrect(fb,w,h,11,128,106,20,0,0xc82333,190);
        fill_rect(fb,w,h,16,136,4,4,pulse?0xc82333:0xff4d6d,256);
        fill_rect(fb,w,h,108,136,4,4,pulse?0xc82333:0xff4d6d,256);
        draw_text_sm_c(fb,w,h,64,134,"ry@n <3",pulse?0x8f1022:ink);
        return;
    }
    if(s->timer_running || s->pomo_running || s->sw_running || s->clock_alert){clock_cover(s,fb,w,h,hm);return;}
    if(player.playing){music_cover(s,fb,w,h,hm);return;}
    if(s->green_lcd)world(fb,w,h,5);
    else fill_rect(fb,w,h,0,0,w,h,0x007e81,256);
    cover_win95_bevel(fb,w,h,4,4,120,18,0,s->green_lcd?0xc7dbc9:0xcfd7e0);
    cover_bar(s,fb,w,h,hm,"HOME",0,0);
    if(s->green_lcd){
        fill_rrect(fb,w,h,5,24,118,59,14,0x062634,142);
        draw_text_sm_c(fb,w,h,64,29,date,0xc7f6cc);
        digits(fb,w,h,64,45,hm,3,0xfff5cd);
        sparkle(fb,w,h,20,95,s->reduced?2:2+(s->time_ms/350)%2,0xffffbb);
        draw_cover_battery(s,fb,w,h,90);
        int hh,mm,ss;get_clock(s,&hh,&mm,&ss,NULL);
        draw_text_sm_c(fb,w,h,64,145,!s->has_clock?"Thoda sukoon":hh<5||hh>=22?"Ab so jao":hh<11?"Chai ho jaaye?":hh<16?"Thoda aaraam":hh<20?"Shaam ki chai?":"Chaand dekha?",0xe4f5cf);
        return;
    }
    cover_win95_bevel(fb,w,h,4,24,120,59,0,0xd4dce9);
    digits(fb,w,h,64,30,hm,3,0x082343);
    draw_text_sm_c(fb,w,h,64,68,date,0x153859);
    int t=s->reduced?0:(s->time_ms/180)%6;
    int lift=t>3?6-t:t;
    sticker(fb,w,h,5,17,102-lift,28);
    sticker(fb,w,h,11,111,128,26);
    sparkle(fb,w,h,113,95,2+lift/2,0xfff796);
    sparkle(fb,w,h,17,130,3-lift/2,0xffffff);
    fill_rrect(fb,w,h,32,137,64,5,2,0x071b30,170);
    mini(fb,w,h,29,89-lift);
    draw_text_sm_c(fb,w,h,64,146,"Tigger ka fone",0xfff5c6);
}
static void render_cover_screen(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    cover_content(s,fb,w,h);
    if(!s->ringer_active && s->chg_popup && (s->battery.usb_online || s->battery.charging))
        draw_charging_popup(s,fb,w,h,1);
    cover_volume_popup(s,fb,w,h);
    for(int y=0;y<12;y++)for(int x=0;x<12;x++){
        int alpha=256-4*edge(12,x,y);
        if(alpha)for(int k=0;k<4;k++)
            px_blend(fb,w,h,k&1?w-1-x:x,k&2?h-1-y:y,0,alpha);
    }
}

static void hero(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int y){
    int phase=(s->time_ms/160)%8;
    int lift=s->reduced?0:(phase>4?8-phase:phase);
    for(int j=0;j<10;j++){
        int x=23+(j*83)%195,b=y+9+(j*47)%85; if(s->green_lcd && x<42 && b<133)continue;
        if(x>42 && x<198)continue;
        int r=(j%3==0)?4:2;
        fill_rect(fb,w,h,x-r,b,2*r+1,1,0xffefaa,235);
        fill_rect(fb,w,h,x,b-r,1,2*r+1,0xffefaa,235);
    }
    fill_rrect(fb,w,h,62,y+96,116,9,4,0x002232,124);
    for(int j=0;j<103;j++)for(int i=0;i<142;i++){
        unsigned k=tigger_data[j*142+i];
        if(k)px_set(fb,w,h,49+i,y+j-lift,c565(tigger_colors[k]));
    }
}
static int has_activity(const rf_state_t *s){
    return (player.playing&&!player.paused)||s->timer_running||s->pomo_running||s->sw_running||s->clock_alert;
}
static void activity_bar(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h,int y){
    int music=player.playing&&!player.paused;
    unsigned times[]={s->timer_left+999,s->pomo_rem_ms+999,s->sw_accum_ms+s->time_ms-s->sw_start_ms};
    int active[3],n=0;
    if(s->timer_running)active[n++]=0;
    if(s->pomo_running)active[n++]=1;
    if(s->sw_running)active[n++]=2;
    int clock=n||s->clock_alert;
    unsigned mint=s->green_lcd?0xc1f6a8:0x76ffe0;
    fill_rrect(fb,w,h,8,y,224,24,10,s->green_lcd?0x0a3329:0x07233b,250);
    stroke_rrect(fb,w,h,8,y,224,24,10,mint,104);
    if(music){
        char title[31];
        track_label(title,clock?15:30,s->reduced?0:player.elapsed);
        for(int j=0;j<4;j++){
            int a=4+2*((j*3+(s->reduced?0:s->time_ms/250))%5);
            fill_rect(fb,w,h,17+j*3,y+17-a,2,a,mint,256);
        }
        draw_text_sm(fb,w,h,35,y+7,title,0xfff8e1);
    }
    if(clock){
        int i=s->clock_alert?s->clock_alert-1:active[(s->time_ms/3500)%n];
        const char *names[]={"Timer","Focus","Watch"};
        char time[8];fmt_mmss(s->clock_alert?0:times[i],time);
        unsigned tint=i==0?0xffd680:i==1?mint:0xbad7ff;
        if(music)fill_rect(fb,w,h,133,y+5,1,14,mint,95);
        else fill_circle(fb,w,h,21,y+12,3,tint,256);
        draw_text_sm(fb,w,h,music?144:34,y+7,names[i],tint);
        draw_text_sm(fb,w,h,192,y+7,time,0xffffff);
    }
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
        if(!has_activity(s))draw_text_lg_c(fb,w,h,120,227,"Tigger ka fone",0xffedd0);
        fill_rrect(fb,w,h,49,260,142,32,16,0xc5e8cd,256);
        draw_text_md_c(fb,w,h,120,269,"OK se kholo",0x12382c);
        draw_text_sm_c(fb,w,h,120,300,"* se theme badlo",0xb3d3bd);
        return;
    }
    draw_text_sm_c(fb,w,h,120,34,date,0xffffff);
    draw_text_big_c(fb,w,h,121,49,hm,0x003333,3);
    draw_text_big_c(fb,w,h,120,47,hm,0xffffff,3);
    sticker(fb,w,h,5,26,114,42);
    sticker(fb,w,h,9,212,112,44);
    sticker(fb,w,h,11,24,189,40);
    sticker(fb,w,h,4,214,193,38);
    sticker(fb,w,h,8,24,266,32);
    sticker(fb,w,h,15,216,270,32);
    hero(s,fb,w,h,108);
    if(!has_activity(s))draw_text_lg_c(fb,w,h,121,228,"Tigger ka fone",0x002638);
    if(!has_activity(s))draw_text_lg_c(fb,w,h,120,226,"Tigger ka fone",0xffedaa);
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
    }else draw_text_sm_c(fb,w,h,92,57,"UP",0xffffff);
    scene(fb,w,h,124,27,108,70,16,4);
    int t=s->reduced?0:(s->time_ms/200)%6;
    fill_rrect(fb,w,h,147,87,63,5,2,0x141427,150);
    mini(fb,w,h,143,38-(t>3?6-t:t));
    stroke_rrect(fb,w,h,124,27,108,70,16,0xc1fffd,110);
}
#include "media_view.h"
static void draw_home(rf_state_t *s,uint16_t *fb,unsigned w,unsigned h){
    static const int ids[]={0,1,2,3,4,5,-1,7,-1,9,10,11};
    if(has_activity(s)){
        char hm[8],date[24];fmt_hhmm(s,hm);fmt_date(s,date);
        activity_bar(s,fb,w,h,25);
        scene(fb,w,h,8,53,224,44,12,s->green_lcd?0:4);
        fill_rrect(fb,w,h,12,57,216,36,10,0x061c26,190);
        draw_text_lg(fb,w,h,23,67,hm,0xfff5cb);
        draw_text_sm_c(fb,w,h,161,70,date,0xffffff);
    }else if(s->green_lcd){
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
        if(apps95[i]>=RF_APP_MUSIC)media_icon(fb,w,h,x,y+(i>=8?30:21),apps95[i],2);else if(i==4)flip_icon(fb,w,h,x,y+21);else if(ids[i]<0)draw_app_icon(fb,w,h,apps95[i],x-16,y+(i>=8?14:5),2);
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
    draw_text_sm_c(fb,w,h,131,299,kApps[apps95[s->selected]].name,0x080828);
    draw_text_sm(fb,w,h,194,299,"Lock",0x080828);
}
static void draw_ui_switch(uint16_t *fb,unsigned w,unsigned h,int x,int y,int on,unsigned on_col,unsigned off_col){
    rbevel_well(fb,w,h,x,y,28,14,0,on?on_col:off_col);
    rbevel_panel(fb,w,h,on?x+14:x+1,y+1,13,12,0,0xeef3f8);
}
static void draw_start_menu(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (!s->start_open) return;
    int g = s->green_lcd;
    unsigned ink=g?0x0d2b22:0x0c1e38;
    unsigned bar_l=g?0x185240:0x0c2461, bar_r=g?0x328564:0x1f6fd0;
    unsigned mint=g?0x93e6ae:0x6cf0d6, acc=g?0xffca72:0xff87b2;
    int mx = 8, my = 88, mw = 196, mh = 194;
    draw_win_frame(s, fb, w, h, mx, my, mw, mh, ink, mint);
    for(int i=0;i<22;i++){
        unsigned c=c_lerp(bar_l,bar_r,(i*256)/22);
        fill_rect(fb, w, h, mx + 3 + i, my + 3, 1, mh - 6, c, 256);
    }
    draw_banana(fb, w, h, mx + 6, my + 12, 0);
    const char *v = "KELA";
    for (int i = 0; v[i]; i++) { char ch[2] = { v[i], 0 }; draw_text_md_c(fb, w, h, mx + 14, my + 48 + i * 24, ch, acc); }
    const char *labels[8] = { "Lock Screen", s->reduced?"Reduced motion":"Smooth motion", "Control Center", "Games", "Outer display", "Hardware Info", "Restart (5s)", "Exit preview" };
    for (int i = 0; i < 8; i++) {
        int ry = my + 8 + i * 22;
        int sel = (i == s->start_idx);
        if (sel) rbevel_panel(fb, w, h, mx + 30, ry, mw - 37, 20, 7, bar_r);
        if (i == 0) draw_sprite(fb, w, h, kSprClock, mx + 34, ry + 2, 1, 255);
        else if (i == 1) draw_icon(fb, w, h, icon_themes_rgb, icon_themes_mask, mx + 34, ry + 2, 1);
        else if (i == 2) draw_sprite(fb, w, h, kSprSliders, mx + 34, ry + 2, 1, 255);
        else if (i == 3) draw_icon(fb, w, h, icon_snake_rgb, icon_snake_mask, mx + 34, ry + 2, 1);
        else if (i == 4) draw_icon(fb, w, h, icon_cover_rgb, icon_cover_mask, mx + 34, ry + 2, 1);
        else if (i == 5) draw_sprite(fb, w, h, kSprChip, mx + 34, ry + 2, 1, 255);
        else if (i == 6) draw_banana(fb, w, h, mx + 34, ry + 2, 0);
        else draw_icon(fb, w, h, icon_play_rgb, icon_play_mask, mx + 34, ry + 2, 1);
        draw_text_sm(fb, w, h, mx + 54, ry + 5, labels[i], sel ? 0xffffff : ink);
        if (i == 1) fill_circle(fb, w, h, mx + mw - 18, ry + 10, 4, s->reduced ? acc : (sel ? 0xffffff : bar_r), 256);
    }
}

static void draw_control_center(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if (!s->cc_open) return;
    int g = s->green_lcd;
    unsigned win=g?0xc7dbc9:0xcfd7e0, ink=g?0x0d2b22:0x0c1e38;
    unsigned bar_r=g?0x2d8060:0x1f6fd0, card=g?0xdcead9:0xe4e9ef;
    unsigned mint=g?0x93e6ae:0x6cf0d6, acc=g?0xffca72:0xff87b2;
    int cx = 14, cy = 78, cw = 212, ch = 198;
    draw_win_frame(s, fb, w, h, cx, cy, cw, ch, win, mint);
    draw_win_titlebar(s, fb, w, h, cx, cy, cw, 22, "Control Center");
    const char *rows[5] = { "Brightness", "Rear Torch", "Vibe Pulse", "Motion", "Exit preview" };
    for (int i = 0; i < 5; i++) {
        int ry = cy + 31 + i * 31;
        int sel = (i == s->cc_idx);
        if (sel) rbevel_panel(fb, w, h, cx + 10, ry, cw - 20, 26, 8, bar_r);
        else rbevel_panel(fb, w, h, cx + 10, ry, cw - 20, 26, 8, card);
        draw_text_sm(fb, w, h, cx + 18, ry + 8, rows[i], sel ? 0xffffff : ink);
        if (i == 0) {
            rbevel_well(fb, w, h, cx + 98, ry + 9, 92, 8, 4, g?0x0b241d:0x0d1c30);
            fill_rrect_hgrad(fb, w, h, cx + 100, ry + 11, (88 * s->brightness) / 100, 4, 2, mint, acc, 255);
        } else if (i == 1) draw_ui_switch(fb, w, h, cx + 162, ry + 6, s->torch_on, g?0x2e9a6b:0x1f6fd0, g?0x7d9986:0x8b99a8);
        else if (i == 2) {
            rbevel_panel(fb, w, h, cx + 148, ry + 5, 42, 16, 6, sel?0xeef4fa:win);
            draw_text_sm_c(fb, w, h, cx + 169, ry + 8, "TEST", ink);
        } else if (i == 3) {
            rbevel_panel(fb, w, h, cx + 130, ry + 5, 60, 16, 6, sel?0xeef4fa:win);
            draw_text_sm_c(fb, w, h, cx + 160, ry + 8, s->reduced?"Reduced":"Smooth", ink);
        } else {
            rbevel_panel(fb, w, h, cx + 138, ry + 5, 52, 16, 6, 0xffe4e7);
            draw_text_sm_c(fb, w, h, cx + 164, ry + 8, "REBOOT", 0xb82436);
        }
    }
}

/* Open App Renderer — Unified Rounded Aqua 95 */
static void draw_app_view(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    const rf_palette_t *p = &kPalettes[s->theme];
    const rf_app_meta_t *app = &kApps[s->active_app];

    if(s->active_app>=RF_APP_MUSIC){media_view(s,fb,w,h);return;}
    int g = s->green_lcd;
    unsigned win=g?0xc7dbc9:0xcfd7e0, card=g?0xddebd9:0xe6ebf1, card_hi=g?0x2c7e5f:0x1f6fd0;
    unsigned well=g?0x061b18:0x07182a, ink=g?0x0c2c22:0x0b1d38;
    unsigned mint=g?0x93e6ae:0x6cf0d6, acc=g?0xffca72:0xff87b2, fg=g?0xfff4cf:0xf1fff9;
    unsigned sub=g?0x2e5546:0x36506e, dim=g?0x456b5b:0x4f6884;

    if (s->active_app == RF_APP_COVER) {
        draw_win_frame(s, fb, w, h, 8, 28, 224, 252, win, mint);
        draw_win_titlebar(s, fb, w, h, 8, 28, 224, 22, "Cover");
        draw_text_sm_c(fb, w, h, 120, 56, "Outer display  128 x 160", sub);
        static uint16_t cov[128 * 160];
        render_cover_screen(s, cov, 128, 160);
        int ox = (240 - 128) / 2, oy = 74;
        rbevel_well(fb, w, h, ox - 2, oy - 2, 132, 164, 6, well);
        for (int y = 0; y < 160; y++)
            for (int x = 0; x < 128; x++) px_set(fb, w, h, ox + x, oy + y, cov[y * 128 + x]);
        draw_text_sm_c(fb, w, h, 120, 252, "OK se theme badlo", sub);
        goto footer;
    }

    draw_win_frame(s, fb, w, h, 6, 25, 228, 259, win, mint);
    draw_win_titlebar(s, fb, w, h, 6, 25, 228, 22, app->short_name);

    if(s->active_app==RF_APP_SNAKE || s->active_app==RF_APP_TTT || s->active_app==RF_APP_2048){
        int xo=s->active_app==RF_APP_TTT,snake=s->active_app==RF_APP_SNAKE;
        for(int side=0;side<2;side++){
            unsigned value=xo?(side?s->ttt_losses:s->ttt_wins):snake?(side?s->snake_best:s->snake_score):(side?s->g2048_best:s->g2048_score);
            char n[12];rf_utoa_buf(value,n,snake?3:0,10);
            int x=12+110*side;
            rbevel_well(fb,w,h,x,52,106,27,5,card);
            draw_text_sm(fb,w,h,x+7,61,xo?(side?"CPU O":"You X"):(side?"Best":"Score"),xo?(side?0xb82448:card_hi):sub);
            if(value>=10000)draw_text_sm_c(fb,w,h,x+73,61,n,ink);
            else draw_text_md_c(fb,w,h,x+76,59,n,ink);
        }
        const char *action=xo?(s->ttt_state?"OK  Replay":"OK  Place"):snake?
            (s->snake_over?"OK  Retry":s->snake_paused?"OK  Resume":"OK  Pause"):(s->g2048_over?"OK  Retry":"Reset");
        rbevel_panel(fb,w,h,10,288,128,27,6,card);
        rbevel_panel(fb,w,h,144,288,86,27,6,card);
        draw_text_md_c(fb,w,h,74,295,action,ink);
        draw_text_md_c(fb,w,h,187,295,"Back",ink);
    }

    if (s->active_app == RF_APP_PHONE) {
        rbevel_well(fb,w,h,15,54,210,112,0,g?0x0a2e25:0x007c7e);
        if(g)scene(fb,w,h,16,55,208,110,0,2);
        else {
            fill_rect(fb,w,h,16,55,208,110,0x008587,256);
            draw_sprite(fb,w,h,kSprPhone,80,71,5,256);
            sticker(fb,w,h,5,48,93,41);
            sticker(fb,w,h,11,192,129,39);
            sparkle(fb,w,h,55,140,4,0xffedaa);
            sparkle(fb,w,h,183,80,4,0xffffff);
        }
        rbevel_well(fb,w,h,15,174,210,64,11,g?0xf2f7e4:0xeaf4f3);
        if(s->dial_len) {
            int scale=s->dial_len<=6?3:s->dial_len<=9?2:1;
            draw_text_big_c(fb,w,h,120,206-8*scale,s->dial_num,ink,scale);
        } else draw_text_md_c(fb,w,h,120,199,"Number daalo",ink);
        rbevel_panel(fb,w,h,26,248,188,22,9,card);
        draw_text_sm_c(fb,w,h,120,254,s->dial_calling?"Call ke liye stock OS chahiye":"Offline  /  Call nahi lagegi",s->dial_calling?0xb82436:sub);
        rbevel_panel(fb,w,h,8,289,224,25,11,g?0xd6ebcb:0xdfe7f5);
        draw_text_sm(fb,w,h,20,297,s->dial_calling?"OK":s->dial_len?"Mitao":"",ink);
        draw_text_sm_c(fb,w,h,120,297,s->dial_len?"Call":"",ink);
        draw_text_sm(fb,w,h,220-5*FONT_SM_W,297,"Wapas",ink);
        return;
    } else if (s->active_app == RF_APP_MESSAGES) {
        static const unsigned avcols[4]={0x4bb9e6,0xe8739c,0x58c78a,0xeab34c};
        if (!s->msg_reading) {
            rbevel_well(fb,w,h,14,53,212,20,7,well);
            draw_text_sm(fb,w,h,24,59,"INBOX",mint);
            draw_text_sm(fb,w,h,164,59,"DEMO SMS",0xa4bfd4);
            for (int i = 0; i < 4; i++) {
                int ry = 79 + i * 45, sel = (i == s->msg_idx);
                rbevel_panel(fb,w,h,14,ry,212,40,9,sel?card_hi:card);
                fill_circle(fb,w,h,33,ry+20,12,avcols[i],256);
                char ini[2]={kMsgs[i].from[0],0};
                draw_text_md_c(fb,w,h,33,ry+14,ini,0xffffff);
                draw_text_md(fb,w,h,52,ry+7,kMsgs[i].from,sel?0xffffff:ink);
                draw_text_sm(fb,w,h,52,ry+24,kMsgs[i].preview,sel?mint:sub);
                if(sel) fill_circle(fb,w,h,214,ry+20,3,acc,256);
            }
            draw_text_sm_c(fb,w,h,120,264,"OK se padho  /  Sample inbox",dim);
        } else {
            rbevel_panel(fb,w,h,14,54,212,34,9,card);
            fill_circle(fb,w,h,33,71,12,avcols[s->msg_idx&3],256);
            char ini[2]={kMsgs[s->msg_idx].from[0],0};
            draw_text_md_c(fb,w,h,33,65,ini,0xffffff);
            draw_text_md(fb,w,h,52,65,kMsgs[s->msg_idx].from,ink);
            rbevel_well(fb,w,h,14,96,212,140,10,0xf8fbfd);
            draw_text_sm(fb,w,h,26,114,kMsgs[s->msg_idx].body1,ink);
            draw_text_sm(fb,w,h,26,134,kMsgs[s->msg_idx].body2,ink);
            draw_text_sm(fb,w,h,26,158,kMsgs[s->msg_idx].body3,card_hi);
            rbevel_panel(fb,w,h,142,208,72,18,7,card);
            draw_text_sm_c(fb,w,h,178,212,"DEMO ONLY",sub);
            draw_text_sm_c(fb,w,h,120,262,"OK se inbox mein wapas",dim);
        }
    } else if (s->active_app == RF_APP_GAMES) {
        const char *names[]={"Pocket Snake","Tic Tac Toe","2048"};
        const char *tips[]={"Wrap around the edges","Play against Classic","Merge matching tiles"};
        for(int i=0;i<3;i++){
            int y=59+66*i,sel=s->games_idx==i;
            rbevel_panel(fb,w,h,15,y,210,58,8,sel?0x123d56:card);
            draw_app_icon(fb,w,h,pocket_games[i],24,y+12,2);
            draw_text_md(fb,w,h,66,y+10,names[i],sel?0xffffff:ink);
            draw_text_sm(fb,w,h,66,y+34,tips[i],sel?0x91efca:sub);
        }
        draw_text_sm_c(fb,w,h,120,263,"UP / DOWN     OK to play",ink);
    } else if (s->active_app == RF_APP_CALC) {
        char disp[20], expr[24];
        if (s->calc_err) rf_strcpy(disp, "ERR / 0", sizeof(disp));
        else rf_itoa_buf(s->calc_cur, disp);
        static const char ops[5] = { ' ', '+', '-', 'x', '/' };
        /* Sunken classic Casio / Win95 LCD with live running expression line */
        rbevel_well(fb,w,h,16,54,208,48,9,g?0xe2f0d4:0xdff0ec);
        if (s->calc_op) {
            rf_itoa_buf(s->calc_acc, expr);
            int el=rf_strlen(expr);
            expr[el++]=' '; expr[el++]=ops[s->calc_op % 5]; expr[el]=0;
            draw_text_sm(fb,w,h,214-el*FONT_SM_W,59,expr,sub);
            char opch[2] = { ops[s->calc_op % 5], 0 };
            rbevel_panel(fb,w,h,22,60,20,18,5,card_hi);
            draw_text_md_c(fb,w,h,32,63,opch,0xffffff);
        }
        draw_text_sm(fb,w,h,23,86,"CALC",0x466d66);
        draw_text_lg(fb,w,h,214-rf_strlen(disp)*FONT_LG_W,72,disp,ink);
        static const char *const krows[4][4] = {
            {"7","8","9","U:+"}, {"4","5","6","D:-"}, {"1","2","3","R:x"}, {"+/-","0","C","L:/"}
        };
        static const rf_key_t kmap[4][4] = {
            {RF_KEY_7,RF_KEY_8,RF_KEY_9,RF_KEY_UP},
            {RF_KEY_4,RF_KEY_5,RF_KEY_6,RF_KEY_DOWN},
            {RF_KEY_1,RF_KEY_2,RF_KEY_3,RF_KEY_RIGHT},
            {RF_KEY_STAR,RF_KEY_0,RF_KEY_HASH,RF_KEY_LEFT}
        };
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++) {
                int bx = 16 + c * 53, by = 110 + r * 31;
                int is_op = (c == 3);
                int is_clr = (r == 3 && c == 2);
                int is_fn = (r == 3 && c == 0);
                int held = (s->last_key_down && s->last_key == kmap[r][c]);
                unsigned kc = is_op ? (g?0xd99b38:0x2b74c9) : is_clr ? 0xe06070 : is_fn ? (g?0xb2d2bc:0xc0cddb) : (g?0xf2f7eb:0xf4f7fb);
                if (held) rbevel_well(fb,w,h,bx,by,49,25,7,is_op?card_hi:win);
                else rbevel_panel(fb,w,h,bx,by,49,25,7,kc);
                draw_text_sm_c(fb,w,h,bx+24,by+(held?9:8),krows[r][c],(is_op||is_clr)?0xffffff:ink);
            }
        rbevel_panel(fb,w,h,16,238,208,24,9,card_hi);
        draw_text_sm_c(fb,w,h,120,245,"OK = EQUALS     LS = DEL",0xffffff);
        draw_text_sm_c(fb,w,h,120,267,"* +/-    # Clear    D-pad ops",dim);
    } else if (s->active_app == RF_APP_CLOCK) {
        const char *tabs[]={"Time","Watch","Focus","Timer"};
        int m=s->clock_mode;
        unsigned color=m==3?0xffca76:m==1?acc:mint;
        rbevel_panel(fb,w,h,14,54,212,24,8,card);
        for(int i=0;i<4;i++){
            int x=16+i*52;
            if(i==m)rbevel_panel(fb,w,h,x,56,52,20,7,card_hi);
            draw_text_sm_c(fb,w,h,x+26,61,tabs[i],i==m?0xffffff:ink);
        }
        int hh,mm,ss;get_clock(s,&hh,&mm,&ss,NULL);
        unsigned elapsed=watch_ms(s);
        unsigned value=m==1?elapsed:m==2?s->pomo_rem_ms:s->timer_left;
        unsigned pct=m==0?ss*100/60:m==1?elapsed%60000/600:m==2?value/15000:value*100/s->timer_total;
        int running=m==1?s->sw_running:m==2?s->pomo_running:s->timer_running;
        char t[8],date[24];
        fmt_date(s,date);
        if(m)fmt_mmss(value+(m==1?0:999),t);else fmt_hhmm(s,t);
        rbevel_panel(fb,w,h,14,85,212,137,10,card);
        rbevel_well(fb,w,h,18,89,204,129,8,well);
        draw_text_sm_c(fb,w,h,120,97,!m?date:m==1?"STOPWATCH":m==2?"FOCUS  /  25 MIN":"COUNTDOWN",color);
        digits(fb,w,h,120,118,t,5,fg);
        time_meter(fb,w,h,30,187,180,pct,color);
        draw_text_sm_c(fb,w,h,120,201,!m?"SECONDS":running?"RUNNING":!value && m!=1?"COMPLETE":
            (m==1?value!=0:m==2?value!=1500000:value!=s->timer_total)?"PAUSED":"READY",color);
        rbevel_panel(fb,w,h,25,230,190,23,9,card_hi);
        draw_text_sm_c(fb,w,h,120,237,!m?"Left / Right   Switch":running?"OK   Pause":"OK   Start / Resume",0xffffff);
        draw_text_sm_c(fb,w,h,120,264,!m?"Watch   Focus   Timer":m==3&&!running?"Up/Down min   LS Reset":"LS Reset   L/R Switch",dim);
    } else if (s->active_app == RF_APP_SETTINGS) {
        const char *labels[7] = { "Motion", "Brightness", "Auto-Lock", "Vibe Motor", "Keypad Test", "Outer display", "Theme" };
        for (int i = 0; i < 7; i++) {
            int ry = 53 + i * 30, sel = (i == s->settings_idx);
            rbevel_panel(fb,w,h,14,ry,212,26,8,sel?card_hi:card);
            draw_text_sm(fb,w,h,23,ry+8,labels[i],sel?0xffffff:ink);
            if (i == 0) {
                draw_ui_switch(fb,w,h,188,ry+6,!s->reduced,mint,g?0x7d9986:0x8b99a8);
                draw_text_sm(fb,w,h,132,ry+8,s->reduced?"Off":"Smooth",sel?mint:sub);
            } else if (i == 1) {
                rbevel_well(fb,w,h,118,ry+10,62,6,3,well);
                fill_rrect(fb,w,h,119,ry+11,(60*s->brightness)/100,4,2,mint,256);
                char b[8]; rf_utoa_buf((uint32_t)s->brightness,b,0,10);
                int k=rf_strlen(b); b[k++]='%'; b[k]=0;
                draw_text_sm(fb,w,h,188,ry+8,b,sel?0xffffff:ink);
            } else if (i == 2) {
                const char *al=(s->auto_lock_sec==0)?"OFF":(s->auto_lock_sec==20?"20s":"45s");
                rbevel_well(fb,w,h,176,ry+5,40,16,6,sel?well:win);
                draw_text_sm_c(fb,w,h,196,ry+8,al,sel?mint:ink);
            } else if (i == 6) {
                fill_circle(fb,w,h,158,ry+13,5,g?0x3a9b6f:0x008587,256);
                draw_text_sm(fb,w,h,168,ry+8,g?"Pine":"Teal 95",sel?0xffffff:ink);
            } else {
                rbevel_panel(fb,w,h,182,ry+5,34,16,6,sel?0xf0f5fa:win);
                draw_text_sm_c(fb,w,h,199,ry+8,"Open",ink);
            }
        }
        draw_text_sm_c(fb,w,h,120,266,"L/R Adjust   OK Open   RS Back",dim);
    } else if (s->active_app == RF_APP_SNAKE) {
        /* Games share Classic's Aqua 95 window, palette and controls. */
        fill_rrect(fb,w,h,8,86,224,164,6,0x233249,95);
        fill_rrect(fb,w,h,8,84,224,164,6,0x466734,256);
        fill_rrect(fb,w,h,8,82,224,164,6,0xc6fa69,256);
        fill_rect(fb,w,h,10,84,220,160,0x568c38,256);
        for(int row=0;row<13;row++)for(int c=0;c<18;c++){
            int x=12+c*12,y=86+row*12;
            fill_rect(fb,w,h,x,y,12,12,(row+c)&1?0x97d951:0xa5df59,256);
            if((row*31+c*13)%19==5){
                fill_rect(fb,w,h,x+4,y+6,1,3,0x80bd44,256);
                fill_rect(fb,w,h,x+6,y+5,1,3,0x80bd44,256);
            }
        }
        int fx=18+12*s->snake_food_x,fy=92+12*s->snake_food_y;
        fill_circle(fb,w,h,fx,fy+2,5,0x548834,180);
        fill_circle(fb,w,h,fx,fy+1,5,0xc01e48,256);
        fill_circle(fb,w,h,fx,fy,4,0xff3853,256);
        fill_rect(fb,w,h,fx-2,fy-2,2,2,fg,256);
        fill_rect(fb,w,h,fx,fy-6,1,3,0x69352a,256);
        fill_rrect(fb,w,h,fx+1,fy-6,4,2,1,0x167347,256);
        for(int shadow=1;shadow>=0;shadow--)for(int i=s->snake_len-1;i>=0;i--){
            int x=18+s->snake_x[i]*12,y=92+s->snake_y[i]*12+shadow*2;
            /* Union of equal-width strokes. No per-cell shadows at joints. */
            unsigned col=shadow?0x77ac41:c_lerp(0x6935ee,0xa45aff,256*i/s->snake_len);
            if(i+1<s->snake_len){
                int dx=(s->snake_x[i+1]-s->snake_x[i])*12,dy=(s->snake_y[i+1]-s->snake_y[i])*12;
                if(dx>=-12 && dx<=12 && dy>=-12 && dy<=12)
                    fill_rect(fb,w,h,x-4+(dx<0?dx:0),y-4+(dy<0?dy:0),dx?21:9,dy?21:9,col,256);
            }
            fill_rrect(fb,w,h,x-4,y-4,9,9,3,col,256);
            if(!i){
                int dx=(s->snake_dir==0)-(s->snake_dir==2),dy=(s->snake_dir==1)-(s->snake_dir==3);
                fill_rrect(fb,w,h,x-6,y-6,13,12,5,shadow?col:0x5023ba,256);
                if(shadow)continue;
                fill_rrect(fb,w,h,x-6,y-7,13,12,5,col,256);
                for(int k=-3;k<=3;k+=6){
                    int ex=x+2*dx+k*dy,ey=y-1+2*dy+k*dx;
                    fill_circle(fb,w,h,ex,ey,2,0xffffff,256);
                    fill_circle(fb,w,h,ex+dx,ey+dy,1,ink,256);
                }
            }
        }
        if(s->snake_over || s->snake_paused){
            rbevel_panel(fb,w,h,39,137,162,54,5,win);
            draw_text_lg_c(fb,w,h,120,145,s->snake_over==2?"You win":s->snake_over?"Game over":"Paused",ink);
            draw_text_sm_c(fb,w,h,120,172,s->snake_over?"OK to retry":"OK to resume",sub);
        }
        draw_text_sm_c(fb,w,h,120,257,"D-pad   /   2  4  6  8",sub);
        return;
    } else if (s->active_app == RF_APP_TETRIS) {
        int cell = 13, ox = 20, oy = 60;
        rbevel_well(fb, w, h, ox - 2, oy - 2, TET_COLS * cell + 4, TET_ROWS * cell + 4, 6, well);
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
        rbevel_well(fb, w, h, 160, 60, 66, 62, 7, well);
        draw_text_sm_c(fb, w, h, 193, 66, "NEXT", mint);
        uint16_t nmask = kTetShapes[s->tet_next][0];
        for (int i = 0; i < 4; i++) {
            int c = (nmask >> (i * 4)) & 0xF;
            fill_rrect(fb, w, h, 173 + (c & 3) * 10, 82 + (c >> 2) * 10, 8, 8, 1, kTetCols[s->tet_next], 255);
        }
        char n1[12], n2[12];
        rf_utoa_buf((uint32_t)s->tet_score, n1, 0, 10);
        rf_utoa_buf((uint32_t)s->tet_lines, n2, 0, 10);
        draw_text_sm(fb, w, h, 164, 138, "SCORE", sub); draw_text_md(fb, w, h, 164, 152, n1, ink);
        draw_text_sm(fb, w, h, 164, 180, "LINES", sub); draw_text_md(fb, w, h, 164, 194, n2, card_hi);
        draw_text_sm(fb, w, h, 164, 224, "OK Rot", dim);
        draw_text_sm(fb, w, h, 164, 238, "8 Drop", dim);
        if (s->tet_over) {
            fill_rrect(fb, w, h, 26, 130, 118, 52, 8, 0x090D16, 242);
            stroke_rrect(fb, w, h, 26, 130, 118, 52, 8, p->red, 255);
            draw_text_md_c(fb, w, h, 85, 140, "STACK FULL", p->red);
            draw_text_sm_c(fb, w, h, 85, 160, "OK Retry", p->text);
        }
        draw_text_sm_c(fb, w, h, 120, 266, "4/6 Move  5 Rot  RS Games", dim);
    } else if (s->active_app == RF_APP_2048) {
        static const unsigned tiles[]={0xe6edf6,0xb3eee5,0x98ccff,0xc6beff,0xffc2cb,0xffdc91,
            0x146e70,0x235eae,0x6651ad,0xb53959,0x994f0d};
        fill_rrect(fb,w,h,30,84,180,179,5,0x233249,105);
        rbevel_well(fb,w,h,31,82,178,178,3,g?0x145446:0x007b7e);
        for(int i=0;i<16;i++){
            unsigned v=s->g2048[i/4][i%4];
            int x=35+43*(i%4),y=86+43*(i/4);
            if(!v){rbevel_well(fb,w,h,x,y,41,41,3,g?0x266957:0x14666b);continue;}
            int level=0;
            for(unsigned t=v;t>2 && level<10;t>>=1)level++;
            rbevel_panel(fb,w,h,x,y,41,41,4,tiles[level]);
            char n[8];rf_utoa_buf(v,n,0,10);
            unsigned color=level<6?ink:0xffffff;
            if(v>=1000)draw_text_sm_c(fb,w,h,x+20,y+16,n,color);
            else if(v>=100)draw_text_md_c(fb,w,h,x+20,y+14,n,color);
            else draw_text_lg_c(fb,w,h,x+20,y+12,n,color);
        }
        draw_text_sm_c(fb,w,h,120,265,s->g2048_over?"No moves left":"D-pad to slide",sub);
        return;
    } else if (s->active_app == RF_APP_TTT) {
        fill_rrect(fb,w,h,30,84,180,179,5,0x233249,105);
        rbevel_well(fb,w,h,31,82,178,178,3,g?0x145446:0x007b7e);
        for(int i=0;i<9;i++){
            int x=35+57*(i%3),y=86+57*(i/3),sel=i==s->ttt_cur&&!s->ttt_state;
            unsigned bg=sel?card_hi:((i&1)?0xcadbee:card);
            rbevel_panel(fb,w,h,x,y,55,55,4,bg);
            if(sel)stroke_rrect(fb,w,h,x+5,y+5,45,45,2,0xffffff,200);
            if(s->ttt[i]==1){
                for(int j=-12;j<=12;j++){
                    fill_rect(fb,w,h,x+25+j,y+25+j,5,5,sel?0xffffff:card_hi,256);
                    fill_rect(fb,w,h,x+25-j,y+25+j,5,5,sel?0xffffff:card_hi,256);
                }
            }else if(s->ttt[i]==2){
                fill_circle(fb,w,h,x+27,y+27,16,sel?0xffdfaa:0xb82448,256);
                fill_circle(fb,w,h,x+27,y+27,10,bg,256);
            }
        }
        const char *st=s->ttt_state==1?"You win!":s->ttt_state==2?"Classic wins":s->ttt_state?"Draw":"Your turn";
        draw_text_sm_c(fb,w,h,120,265,st,ink);
        return;
    } else if (s->active_app == RF_APP_TORCH) {
        const char *modes[3] = { "Steady", "Pulse", "SOS" };
        rbevel_well(fb,w,h,64,56,112,96,16,well);
        if (s->torch_on) {
            fill_circle(fb,w,h,120,104,42,0xffe47a,52);
            fill_circle(fb,w,h,120,104,32,0xffe985,105);
        }
        fill_circle(fb,w,h,120,104,24,s->torch_on?0xfff1a8:0x1b3046,256);
        stroke_rrect(fb,w,h,96,80,48,48,24,s->torch_on?0xfff4bd:mint,190);
        draw_sprite(fb,w,h,kSprTorch,104,88,2,255);
        rbevel_panel(fb,w,h,68,160,104,24,10,s->torch_on?card_hi:card);
        draw_text_md_c(fb,w,h,120,166,s->torch_on?"ON":"OFF",s->torch_on?0xffffff:ink);
        char lv[16]; rf_utoa_buf((uint32_t)s->torch_level,lv,0,10);
        int k=rf_strlen(lv); lv[k++]='/'; lv[k++]='1'; lv[k++]='5'; lv[k]=0;
        draw_text_sm(fb,w,h,26,192,"Power",sub);
        draw_text_sm(fb,w,h,188,192,lv,ink);
        rbevel_well(fb,w,h,26,207,188,10,5,well);
        fill_rrect_hgrad(fb,w,h,28,209,(184*s->torch_level)/15,6,3,mint,acc,255);
        for (int i = 0; i < 3; i++) {
            int tx = 26 + i * 64, sel = (i == s->torch_mode);
            rbevel_panel(fb,w,h,tx,227,60,21,8,sel?card_hi:card);
            draw_text_sm_c(fb,w,h,tx+30,233,modes[i],sel?0xffffff:ink);
        }
        draw_text_sm_c(fb,w,h,120,261,"OK Toggle   U/D Level   LS Mode",dim);
    } else if (s->active_app == RF_APP_VIBE) {
        const char *modes[3] = { "Tap", "Double", "Strong" };
        int jitter = s->vibe_active ? (((int)s->frame & 1) ? 4 : -4) : 0;
        rbevel_well(fb,w,h,56,56,128,100,16,well);
        for (int r = 3; r >= 1; r--)
            draw_circle_ring(fb,w,h,120+jitter,106,22+r*9,20+r*9,s->vibe_active?acc:0x223b56,s->vibe_active?165:220);
        fill_circle(fb,w,h,120+jitter,106,24,s->vibe_active?acc:0x1b3f5e,256);
        draw_sprite(fb,w,h,kSprVibe,96+jitter,82,3,255);
        rbevel_panel(fb,w,h,64,164,112,24,10,s->vibe_active?card_hi:card);
        draw_text_md_c(fb,w,h,120,170,s->vibe_active?"BUZZING":"READY",s->vibe_active?0xffffff:ink);
        for (int i = 0; i < 3; i++) {
            int tx = 26 + i * 64, sel = (i == s->vibe_mode);
            rbevel_panel(fb,w,h,tx,202,60,22,8,sel?card_hi:card);
            draw_text_sm_c(fb,w,h,tx+30,208,modes[i],sel?0xffffff:ink);
        }
        draw_text_sm_c(fb,w,h,120,240,"SC2720 LDO_VIBR  0x40608E00",sub);
        draw_text_sm_c(fb,w,h,120,261,"OK Buzz   L/R Mode   RS Back",dim);
    } else if (s->active_app == RF_APP_KEYS) {
        const struct { rf_key_t k; const char *lbl; } grid[21] = {
            {RF_KEY_LSOFT,"LS"}, {RF_KEY_UP,"UP"},   {RF_KEY_RSOFT,"RS"},
            {RF_KEY_LEFT,"LF"},  {RF_KEY_OK,"OK"},   {RF_KEY_RIGHT,"RT"},
            {RF_KEY_DIAL,"CL"},  {RF_KEY_DOWN,"DN"}, {RF_KEY_POWER,"PW"},
            {RF_KEY_1,"1"},      {RF_KEY_2,"2"},     {RF_KEY_3,"3"},
            {RF_KEY_4,"4"},      {RF_KEY_5,"5"},     {RF_KEY_6,"6"},
            {RF_KEY_7,"7"},      {RF_KEY_8,"8"},     {RF_KEY_9,"9"},
            {RF_KEY_STAR,"*"},   {RF_KEY_0,"0"},     {RF_KEY_HASH,"#"},
        };
        rbevel_well(fb,w,h,22,52,196,190,11,g?0xaec6b2:0xb4c0ce);
        for (int i = 0; i < 21; i++) {
            int c = i % 3, r = i / 3;
            int kx = 32 + c * 60, ky = 60 + r * 25;
            int down = (grid[i].k == RF_KEY_POWER) ? s->power_down : (int)((s->key_mask >> (int)grid[i].k) & 1u);
            if (down) rbevel_well(fb,w,h,kx,ky,54,20,6,card_hi);
            else rbevel_panel(fb,w,h,kx,ky,54,20,6,card);
            draw_text_sm_c(fb,w,h,kx+27,ky+(down?6:5),grid[i].lbl,down?0xffffff:ink);
        }
        char lb[32] = "Last: "; const char *kn = key_name(s->last_key);
        int k = 6; for (int i = 0; kn[i] && k < 30; i++) lb[k++] = kn[i]; lb[k] = 0;
        rbevel_well(fb,w,h,56,247,128,17,7,card);
        draw_text_sm_c(fb,w,h,120,251,lb,card_hi);
        draw_text_sm_c(fb,w,h,120,268,"Right softkey se wapas",dim);
    } else if (s->active_app == RF_APP_SYSINFO) {
        rbevel_well(fb,w,h,12,51,216,226,10,well);
        char hbuf[24], tbuf[12];
        draw_text_md(fb, w, h, 20, 56, "Nokia 2660 Flip", p->gold);
        draw_text_sm(fb, w, h, 20, 72, "Unisoc T107 / UMS9117", mint);
        fill_rect(fb, w, h, 20, 84, 200, 1, 0x2e4b65, 160);
        rf_utoa_buf(s->info.chip_id, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 20, 91,  "Chip ID : 0x", 0x93b2cb); draw_text_sm(fb, w, h, 92, 91, hbuf, fg);
        rf_utoa_buf(s->info.lcd_id, hbuf, 8, 16);
        draw_text_sm(fb, w, h, 20, 105, "LCD ID  : 0x", 0x93b2cb); draw_text_sm(fb, w, h, 92, 105, hbuf, fg);
        fill_rect(fb,w,h,20,118,200,1,0x2e4b65,160);
        const rf_battery_t *b=&s->battery;
        draw_text_sm(fb,w,h,20,126,"Power",0x93b2cb);
        draw_text_sm(fb,w,h,104,126,charger_label(b),(b->charging||b->usb_online)?p->green:fg);
        draw_text_sm(fb,w,h,20,141,"Battery",0x93b2cb);
        battery_label(b,hbuf);
        draw_text_sm(fb,w,h,104,141,hbuf,fg);
        if (b->mv) {
            draw_text_sm(fb,w,h,20,156,"Voltage",0x93b2cb);
            rf_utoa_buf((uint32_t)b->mv,hbuf,0,10);
            int k=rf_strlen(hbuf); hbuf[k++]=' '; hbuf[k++]='m'; hbuf[k++]='V'; hbuf[k]=0;
            draw_text_sm(fb,w,h,104,156,hbuf,fg);
        } else {
            draw_text_sm(fb,w,h,20,156,"Trend",0x93b2cb);
            const char *trend = !b->raw ? "--" : !b->average ? "Sampling" :
                b->trend>0 ? "Rising" : b->trend<0 ? "Falling" : "Steady";
            draw_text_sm(fb,w,h,104,156,trend,fg);
        }
        draw_text_sm(fb,w,h,20,171,"ADC / Trim",0x93b2cb);
        if (b->average || b->raw) {
            rf_utoa_buf((uint32_t)(b->average?b->average:b->raw),hbuf,0,10);
            int k=rf_strlen(hbuf);
            if (b->trim>=0) {
                hbuf[k++]=' '; hbuf[k++]='('; hbuf[k++]='T';
                rf_utoa_buf((uint32_t)b->trim,hbuf+k,0,10);
                k=rf_strlen(hbuf); hbuf[k++]=')'; hbuf[k]=0;
            }
            draw_text_sm(fb,w,h,104,171,hbuf,fg);
        } else {
            draw_text_sm(fb,w,h,104,171,"--",fg);
        }
        draw_text_sm(fb,w,h,20,189,gauge_message(b),p->gold);
        fill_rect(fb,w,h,20,205,200,1,0x2e4b65,160);
        int hh,mm,ss; get_clock(s,&hh,&mm,&ss,NULL);
        tbuf[0]='0'+hh/10; tbuf[1]='0'+hh%10; tbuf[2]=':';
        tbuf[3]='0'+mm/10; tbuf[4]='0'+mm%10; tbuf[5]=':';
        tbuf[6]='0'+ss/10; tbuf[7]='0'+ss%10; tbuf[8]=0;
        draw_text_sm(fb,w,h,20,213,s->has_clock?"Local time":"Uptime",0x93b2cb);
        draw_text_sm(fb,w,h,104,213,tbuf,fg);
        draw_text_sm(fb,w,h,20,229,"SecBoot",0x93b2cb);
        if (s->info.is_real_hw) {
            draw_text_sm(fb,w,h,104,229,
                (s->info.sec_gate1 && s->info.sec_gate2)?"Locked (G1+G2)":
                s->info.sec_gate1?"Gate1 locked":
                s->info.sec_gate2?"Gate2 locked":"Check eFuses",
                (s->info.sec_gate1 || s->info.sec_gate2)?p->red:p->green);
        } else {
            draw_text_sm(fb,w,h,104,229,"Host preview",0x93b2cb);
        }
        draw_text_sm(fb,w,h,20,247,s->pwr_line[0]?s->pwr_line:"RAM only / Stock on reboot",mint);
        draw_text_sm(fb,w,h,20,261,s->pwr_line[0]?"Auto Deep Sleep on close":"Offline / No calls or SMS",0x93b2cb);
    } else if (s->active_app == RF_APP_THEMES) {
        rbevel_well(fb,w,h,82,66,76,76,38,well);
        draw_icon(fb,w,h,icon_themes_rgb,icon_themes_mask,104,88,2);
        rbevel_panel(fb,w,h,52,156,136,28,11,s->reduced?card:card_hi);
        draw_text_md_c(fb,w,h,120,164,s->reduced?"Reduced":"Smooth",s->reduced?ink:0xffffff);
        draw_text_sm_c(fb,w,h,120,202,"OK toggles animations",sub);
        draw_text_sm_c(fb,w,h,120,222,"* switches Teal 95 / Pine",card_hi);
    }

footer:
    rbevel_panel(fb, w, h, 8, 289, 224, 25, 11, g?0xd6ebcb:0xdfe7f5);
    draw_text_sm(fb, w, h, 20, 297, "Wapas", ink);
    draw_text_sm_c(fb, w, h, 120, 297, "Tigger ka fone", ink);
    draw_text_sm(fb, w, h, 220-4*FONT_SM_W, 297, "Exit", ink);
}

static void draw_toast(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    if(s->view==RF_VIEW_HOME && player.playing && !player.paused && !__builtin_memcmp(s->toast_text,"Playing: ",9))return;
    if (s->toast_timer_ms <= 0 || !s->toast_text[0]) return;
    const rf_palette_t *p = &kPalettes[s->theme];
    int tw = rf_strlen(s->toast_text) * FONT_SM_W + 24;
    if (tw < 92) tw = 92;
    int tx = ((int)w - tw) / 2, ty = 26;
    fill_rrect(fb, w, h, tx, ty, tw, 20, 10, p->bar_bg, 242);
    stroke_rrect(fb, w, h, tx, ty, tw, 20, 10, p->accent, 235);
    draw_text_sm_c(fb, w, h, (int)w / 2, ty + 5, s->toast_text, p->text);
}

#include "classic_overlay.h"

void rf_render(rf_state_t *s, uint16_t *fb, unsigned w, unsigned h) {
    s->theme=s->green_lcd?RF_THEME_GAMEBOY:RF_THEME_TEAL;
    if (w <= 160) {
        if (s->restarting && w == 128 && h == 160) draw_restart_cover(s, fb, w, h);
        else if (s->booting && w == 128 && h == 160) draw_cover_boot(s, fb, w, h);
        else render_cover_screen(s, fb, w, h);
        return;
    }
    if (s->restarting && w == 240 && h == 320) {
        draw_restart_screen(s, fb, w, h);
        return;
    }
    if (s->booting && w==240 && h==320) {
        draw_boot(s,fb,w,h);
        return;
    }
    fill_rect(fb,w,h,0,0,w,h,s->green_lcd?0x092d28:0x008183,256);
    if(s->green_lcd && s->view!=RF_VIEW_LOCK)mist_background(fb,w,h);
    draw_topbar(s, fb, w, h);
    if (s->view == RF_VIEW_LOCK) {
        draw_lock_screen(s, fb, w, h);
        if(has_activity(s))activity_bar(s,fb,w,h,221);
    } else if (s->view == RF_VIEW_APP) {
        draw_app_anim(s, fb, w, h);
    } else {
        draw_home(s, fb, w, h);
        if (s->start_open) draw_menu_anim(s, fb, w, h, 0);
        if (s->cc_open) draw_menu_anim(s, fb, w, h, 1);
    }
    draw_toast(s, fb, w, h);
    if (s->chg_popup && (s->battery.usb_online || s->battery.charging)) draw_charging_popup(s, fb, w, h, 0);
    if (s->volume_visible) draw_volume(s,fb,w,h);

}
