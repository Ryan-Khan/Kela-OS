#include <stdint.h>
// Caller owns power sequencing and bus recovery. Return -1 for a NACK,
// -2 for any other bus error, or the byte read from the selected register.
int classic_camera_id(int (*read_reg)(uint8_t,uint8_t))
{
    if (!read_reg) return -2;
    int found=0;
    for (int i=0;i<2;i++) {
        uint8_t addr=i?0x6e:0x21, reg=i?0xfc:0xf0;
        int first=0;
        for (int repeat=0;repeat<2;repeat++) {
            int hi=read_reg(addr,reg);
            if (hi==-1 && !repeat) break;
            if ((unsigned)hi>255) return -2;
            int lo=read_reg(addr,reg+1);
            if ((unsigned)lo>255) return -2;
            int id=(hi<<8)|lo;
            if (!repeat) {first=id; continue;}
            if (id!=first) return -2;
            if (i ? (id==0x3803 || id==0x20a6) : id==0x232a) {
                if (found) return -3;
                found=id;
            }
        }
    }
    return found;
}
