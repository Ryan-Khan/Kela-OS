// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include <stddef.h>
extern int ums9117_cm4_mailbox_h4_write(const uint8_t*,size_t,size_t*);
extern int ums9117_cm4_mailbox_h4_read(uint8_t*,size_t,size_t*);
extern const uint8_t *ums9117_cm4_setup_rx_prefix(size_t*);
char nearby[6][18];
unsigned nearby_count;
static uint8_t frame[258];
static unsigned used,sent,accepted;
static void remember(const uint8_t *p){
    static const char digits[]="0123456789ABCDEF";
    char name[18];
    for(unsigned i=0;i<6;i++){
        unsigned x=p[5-i];
        name[3*i]=digits[x>>4];name[3*i+1]=digits[x&15];
        name[3*i+2]=i==5?0:':';
    }
    for(unsigned i=0;i<nearby_count;i++){
        unsigned k=0;
        while(k<17&&nearby[i][k]==name[k])k++;
        if(k==17)return;
    }
    if(nearby_count<6){
        for(unsigned j=0;j<18;j++)nearby[nearby_count][j]=name[j];
        nearby_count++;
    }
}
static int consume(void){
    unsigned n=frame[2];
    if(frame[1]==15){
        if(n!=4||frame[5]!=1||frame[6]!=4||frame[3])return -71;
        accepted=1;
    }else if(frame[1]==2||frame[1]==0x22){
        if(!accepted||!n||n!=1+14*frame[3])return -71;
        for(unsigned i=0;i<frame[3];i++)remember(frame+4+i*14);
    }else if(frame[1]==1){
        return accepted&&n==1&&!frame[3]?0:-71;
    }else if(frame[1]==0x10)return -5;
    return -115;
}
int inquiry_begin(void){
    size_t n;
    const uint8_t *p=ums9117_cm4_setup_rx_prefix(&n);
    if(n>=sizeof frame)return -71;
    for(unsigned i=0;i<n;i++)frame[i]=p[i];
    used=n; nearby_count=sent=accepted=0;
    return 0;
}
int inquiry_poll(void){
    // General inquiry, 5.12 seconds, six responses. Transport aligns to 8.
    static const uint8_t cmd[16]={1,1,4,5,0x33,0x8b,0x9e,4,6};
    size_t n;
    if(sent<sizeof cmd){
        int rc=ums9117_cm4_mailbox_h4_write(cmd+sent,sizeof cmd-sent,&n);
        if(rc)return rc;
        sent+=n;
        if(sent<sizeof cmd)return -115;
    }
    uint8_t data[64];
    int rc=ums9117_cm4_mailbox_h4_read(data,sizeof data,&n);
    if(rc)return rc;
    for(unsigned i=0;i<n;i++){
        if(!used&&data[i]!=4)return -71;
        frame[used++]=data[i];
        if(used>=3&&used==3u+frame[2]){
            rc=consume();used=0;
            if(rc!=-115)return rc;
        }
    }
    return -115;
}
