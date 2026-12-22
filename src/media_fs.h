/* Read-only, single-reader FAT16/FAT32 for 512-byte logical sectors.
 * Mount on first library open or manual refresh. No NAND access. */
#include <string.h>
#ifdef UMS9117
#include "common.h"
#include "syscode.h"
#include "sdio.h"
#if CLASSIC_USB_ACK
#include "usbio.h"
#endif
static int card_start(void){sdio_init();return sdcard_init();}
static int sector_read(unsigned n, unsigned char *p){
    int result=sdio_read_block(n,p);
#ifdef CLASSIC_STANDALONE
    extern void feed_output(void);
    feed_output();
#endif
    return result;
}
#else
#include <stdio.h>
static FILE *image;
void media_image(const char *path){
    if(image)fclose(image);
    image=path ? fopen(path,"rb") : NULL;
}
static int card_start(void){return !image;}
static int sector_read(unsigned n,unsigned char *p){
    return !image || fseek(image,(long)n*512,SEEK_SET) || fread(p,1,512,image)!=512;
}
#endif

typedef unsigned char byte;
enum { TRACKS=1024, PICTURES=1024, DIRS=512, TITLE=62 };
typedef struct { unsigned cluster, size; char name[TITLE]; int type; } MediaFile;
enum { MP3=1, WAV, JPG, BMP };
static struct {
    unsigned fat,root,root_n,first,limit,spc,fat32,total;
    MediaFile song[TRACKS], pic[PICTURES], ringtone;
    int songs,pics,scanned,incomplete,ringtone_found;
    unsigned dirs[DIRS],ndirs;
} disk;
static byte block[512] __attribute__((aligned(64)));
static byte allocation[512] __attribute__((aligned(64)));
static unsigned fat_cached;
static unsigned le16(const byte *p){ return p[0]+(p[1]<<8); }
static unsigned le32(const byte *p){ return le16(p)+(le16(p+2)<<16); }
static int valid(unsigned c){return c>=2 && c<disk.limit;}
static unsigned next_cluster(unsigned c){
    if(!valid(c))return 1;
    unsigned stride=disk.fat32?4:2, lba=disk.fat+(c*stride)/512;
    if(lba!=fat_cached){
        fat_cached=0;
        if(sector_read(lba,allocation))return 1;
        fat_cached=lba;
    }
    byte *p=allocation+(c*stride)%512;
    unsigned val=disk.fat32 ? le32(p)&0xfffffff:le16(p);
    if(val>=(disk.fat32?0xffffff8u:0xfff8u))return 0;
    return valid(val)&&c!=val ? val:1;
}
static int is_boot(void){
    return le16(block+510)==0xaa55 && le16(block+11)==512 && block[13] &&
        !(block[13]&(block[13]-1)) && le16(block+14) && (block[16]==1||block[16]==2);
}
static const char *sd_err = "Check FAT32 microSD";
static int mount_fat(void){
    unsigned base=0, capacity=~0u;
    if(card_start()){sd_err="SD not detected";return 0;}
    if(sector_read(0,block)){sd_err="SD read error";return 0;}
    if(le16(block+510)!=0xaa55){sd_err="SD not FAT16/32";return 0;}
    if(!is_boot()){
        if(!memcmp(block+3,"EXFAT",5)){sd_err="exFAT unsupported";return 0;}
        int found=0;
        for(int i=446;i<510;i+=16){
            int t=block[i+4];
            if(t==7){sd_err="exFAT/NTFS card";continue;}
            if(t==4||t==6||t==11||t==12||t==14){
                base=le32(block+i+8);capacity=le32(block+i+12);found=1;break;
            }
        }
        if(!found||!base){if(!base)sd_err="No FAT partition";return 0;}
        if(sector_read(base,block)){sd_err="SD part read fail";return 0;}
        if(!memcmp(block+3,"EXFAT",5)){sd_err="exFAT unsupported";return 0;}
        if(!is_boot()){sd_err="Bad FAT header";return 0;}
    }
    unsigned n=le16(block+19),f=le16(block+22),r=le16(block+14);
    if(!n)n=le32(block+32);
    if(!f)f=le32(block+36);
    if(!n||n>capacity||n>~base||!f||f>0x200000u){sd_err="Bad FAT geometry";return 0;}
    disk.spc=block[13];disk.root_n=(le16(block+17)+15)/16;
    unsigned skip=r+block[16]*f+disk.root_n;
    if(skip>=n){sd_err="Bad FAT layout";return 0;}
    unsigned count=(n-skip)/disk.spc;
    if(count<4085 || count>0xfffffee){sd_err="Need FAT16/FAT32";return 0;}
    disk.fat32=count>=65525;disk.limit=count+2;
    if((disk.limit+(disk.fat32?127:255))/(disk.fat32?128:256)>f){sd_err="Bad FAT size";return 0;}
    disk.first=base+skip;disk.fat=base+r;disk.total=n;
    disk.root=disk.fat32?le32(block+44):0;
    fat_cached=0;
    if(!(disk.fat32 ? !disk.root_n && valid(disk.root) && !le16(block+22)
                    : disk.root_n && le16(block+22))){sd_err="Bad FAT root";return 0;}
    sd_err=NULL;
    return 1;
}
static unsigned data_lba(unsigned c){return disk.first+(c-2)*disk.spc;}
static char lower_char(char c){return c>='A' && c<='Z'?c+32:c;}
static int same(const char *p,const char *q){
    while(*p && lower_char(*p)==*q){++p;++q;}
    return !*p && !*q;
}
#ifdef CLASSIC_STANDALONE
static unsigned slot_cluster,slot_id,btkeys_lba;
static int btkeys_loaded;
static void check_btkeys(byte *p,unsigned c){
    if(p[11]&1)return;
    static byte hdr[512] __attribute__((aligned(64)));
    if(sector_read(data_lba(c),hdr))return;
    if(memcmp(hdr,"BTKEYSV1",8))return;
    btkeys_lba=data_lba(c);
#ifdef UMS9117
    if(!btkeys_loaded){
        extern void bt_keys_load(const byte *sec512);
        bt_keys_load(hdr);
        btkeys_loaded=1;
    }
#else
    btkeys_loaded=1;
#endif
}
int btkeys_ready(void){return btkeys_lba!=0;}
int btkeys_save(const byte *sec512){
#if defined(UMS9117) || defined(CAMERA_TEST)
    if(!btkeys_lba||!sec512||memcmp(sec512,"BTKEYSV1",8))return 0;
    static byte tmp[512] __attribute__((aligned(64)));
    memcpy(tmp,sec512,512);
    extern int sdio_write_camera_block(unsigned,byte*);
    if(sdio_write_camera_block(btkeys_lba,tmp)||sector_read(btkeys_lba,block))return 0;
    return !memcmp(tmp,block,512);
#else
    (void)sec512;
    return 0;
#endif
}
static int blank_sector_buf(const byte *buf,unsigned id,unsigned i){
    const char *magic="ClassicSlotV1";
    for(int j=0;j<16;j++)if(buf[j]!=(j<13?magic[j]:0))return 0;
    if(le32(buf+16)!=id||le32(buf+20)!=i)return 0;
    for(int j=24;j<512;j++)if(buf[j])return 0;
    return 1;
}
static int blank_sector(unsigned id,unsigned i){
    return blank_sector_buf(block,id,i);
}
static int reserved_photo(byte *p,unsigned c){
    if(p[0]!='C'||p[1]!='A'||p[2]!='M'||p[8]!='B'||p[9]!='M'||p[10]!='P')return 0;
    unsigned id=0;
    for(int j=3;j<8;j++){
        if(p[j]<'0'||p[j]>'9')return 0;
        id=id*10+p[j]-'0';
    }
    static byte header[512] __attribute__((aligned(64)));
    if(sector_read(data_lba(c),header))return 1;
    if(le16(header)==0x4d42)return 0;
    /* Require the full ClassicSlotV1 header so an interrupted ClassicPending
       file is hidden without permanently blocking subsequent free slots. */
    if(!(p[11]&1)&&!slot_cluster&&blank_sector_buf(header,id,0)){
        slot_cluster=c;slot_id=id;
    }
    return 1;
}
#endif
static void record_entry(byte *p,char *longname){
    unsigned c=le16(p+26)+(disk.fat32?(le16(p+20)<<16):0);
    if(!valid(c)||p[0]=='.'||(p[11]&14))return;
    if(p[11]&16){
        for(unsigned i=0;i<disk.ndirs;++i)if(disk.dirs[i]==c)return;
        if(disk.ndirs<DIRS)disk.dirs[disk.ndirs++]=c;
        else disk.incomplete=1;
        return;
    }
#ifdef CLASSIC_STANDALONE
    if(!*longname && le32(p+28)==512 && !memcmp(p,"BTKEYS  BIN",11)){check_btkeys(p,c);return;}
#endif
    char alias[13]={0};int len=0;
    for(int i=0;i<11;++i){
        if(i==8)alias[len++]='.';
        if(p[i]!=' ')alias[len++]=p[i]>=32 && p[i]<127?p[i]:'_';
    }
    char *name=*longname?longname:alias,*ext=NULL;
    for(char *q=name;*q;q++)if(*q=='.')ext=q;
    if(!ext || ext==name)return;
    int type=same(ext+1,"jpg")||same(ext+1,"jpeg")||same(ext+1,"jfif")?JPG:same(ext+1,"bmp")?BMP:same(ext+1,"mp3")?MP3:same(ext+1,"wav")?WAV:0;
    unsigned size=le32(p+28);
    if(!type||!size||(size-1)/512>=disk.total)return;
#ifdef CLASSIC_STANDALONE
    if(type==BMP && size==2401*512 && !*longname && reserved_photo(p,c))return;
#endif
    if(type==MP3 && (same(name,"ringtone.mp3") || !memcmp(p,"RINGTONEMP3",11))){
        disk.ringtone.type=MP3;disk.ringtone.size=size;disk.ringtone.cluster=c;
        memcpy(disk.ringtone.name,"RINGTONE.MP3",13);
        disk.ringtone_found=1;
    }
    MediaFile *a;
    if(type>=JPG && disk.pics<PICTURES)a=&disk.pic[disk.pics++];
    else if(type<JPG && disk.songs<TRACKS)a=&disk.song[disk.songs++];
    else {disk.incomplete=1;return;}
    a->type=type;a->size=size;a->cluster=c;
    int i=0;
    for(;i<TITLE-1 && name+i<ext;++i)a->name[i]=name[i]=='_'?' ':name[i];
    a->name[i]=0;
}
/* Keep long filename state across sectors. Yield regularly to the keypad and hinge. */
static struct {
    unsigned dir,c,slow,sector,hops,budget;
    char lfn[261];
    int seq,check;
} scan;
static int parse_entries(void){
    for(byte *p=block;p<block+512;p+=32){
        if(!*p)return 1;
        if(*p==229){scan.seq=-1;continue;}
        if(p[11]==15){
            int j=*p&31;
            if(!j || j>20){scan.seq=-1;continue;}
            if(*p&64){scan.seq=j;scan.lfn[j*13]=0;scan.check=p[13];}
            if(scan.seq!=j || scan.check!=p[13]){scan.seq=-1;continue;}
            static const byte offset[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
            for(int k=0;k<13;++k){
                unsigned u=le16(p+offset[k]);
                scan.lfn[(j-1)*13+k]=!u||u==65535?0:u>=32 && u<127?(char)u:'?';
            }
            --scan.seq;continue;
        }
        byte sum=0;
        for(int k=0;k<11;++k)sum=((sum>>1)|(sum<<7))+p[k];
        if(scan.seq!=0||sum!=scan.check)scan.lfn[0]=0;
        record_entry(p,scan.lfn);scan.seq=-1;
    }
    return 0;
}
static void start_directory(void){
    scan.c=scan.slow=disk.dirs[scan.dir];
    scan.sector=scan.hops=0;
    scan.seq=-1;
}
static void start_scan(void){
#ifdef CLASSIC_STANDALONE
    slot_cluster=0;
    btkeys_lba=0;
#endif
    disk.songs=disk.pics=disk.ndirs=disk.incomplete=disk.ringtone_found=0;
    disk.scanned=-1;
    if(!mount_fat())return;
    disk.scanned=0;
    disk.dirs[disk.ndirs++]=disk.root;
    scan.dir=0;
    scan.budget=8192;
    start_directory();
}
static int scan_step(void){
    if(disk.scanned<0)return 1;
    for(int chunk=0;chunk<8;chunk++){
        unsigned c=scan.c,base=c?data_lba(c):disk.first-disk.root_n;
        if(!scan.budget || sector_read(base+scan.sector,block)){
            disk.incomplete=1;
            disk.scanned=1;
            return 1;
        }
        --scan.budget;
        if(!parse_entries()){
            if(++scan.sector<(c?disk.spc:disk.root_n))continue;
            scan.sector=0;
            if(c){
                scan.c=next_cluster(c);
                if(++scan.hops%2==0)scan.slow=next_cluster(scan.slow);
                if(scan.c){
                    if(scan.c!=1 && scan.c!=scan.slow && scan.hops<8192)continue;
                    disk.incomplete=1;
                }
            }
        }
        if(++scan.dir>=disk.ndirs){disk.scanned=1;return 1;}
        start_directory();
    }
    return 0;
}
typedef struct {unsigned c,pos,size,slow,hops;} Reader;
static Reader stream;
static void begin_read(MediaFile *f){stream=(Reader){f->cluster,0,f->size,f->cluster,0};}
static int media_skip(unsigned n){
    if(n>stream.size-stream.pos)return 0;
    while(n){
        unsigned left_sec=512-(stream.pos%512);
        unsigned take=n<left_sec?n:left_sec;
        unsigned next_pos=stream.pos+take;
        if(stream.pos && (stream.pos%512)==0 && ((stream.pos/512)%disk.spc)==0){
            stream.c=next_cluster(stream.c);
            if(++stream.hops%2==0)stream.slow=next_cluster(stream.slow);
            if(!valid(stream.c)||stream.c==stream.slow||stream.hops>65536)return 0;
        }
        stream.pos=next_pos;
        n-=take;
    }
    return 1;
}
static int media_read(byte *out,unsigned n){
    if(n>stream.size-stream.pos)return 0;
    while(n){
        unsigned at=stream.pos%512,sector=(stream.pos/512)%disk.spc;
        if(!at){
            if(!sector && stream.pos){
                stream.c=next_cluster(stream.c);
                if(++stream.hops%2==0)stream.slow=next_cluster(stream.slow);
                if(!valid(stream.c)||stream.c==stream.slow)return 0;
            }
            if(sector_read(data_lba(stream.c)+sector,block))return 0;
        }
        unsigned take=512-at<n?512-at:n;
        memcpy(out,block+at,take);out+=take;n-=take;stream.pos+=take;
    }
    return 1;
}
