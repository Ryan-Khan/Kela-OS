#include "src/ryanos_flip_ui.h"
static rf_state_t s;
static uint16_t fb[320*240];
void boot(int h,int m,int sec,int d,int mo,int y,int dow){
 rf_init(&s,0,0); rf_set_clock(&s,h,m,sec,d,mo,y,dow);
}
void key(int k){rf_key_event(&s,k,1);rf_key_event(&s,k,0);}
const char *number(void){
 return s.view==RF_VIEW_APP && s.active_app==RF_APP_PHONE && !s.dial_calling?s.dial_num:"";
}
int frame(unsigned t,unsigned char *out){
 rf_tick(&s,t);rf_render(&s,fb,240,320);
 for(int i=0;i<240*320;i++){
 unsigned c=fb[i]; *out++=(c>>8)&248;*out++=(c>>3)&252;*out++=(c<<3)&248;
 }
 return s.exit_requested;
}
int current(void){
 if(s.cc_open)return 16;
 if(s.view==RF_VIEW_HOME)return -1-s.selected;
 return s.view==RF_VIEW_APP?s.active_app:99;
}
void coverframe(unsigned t,unsigned char *out){
 static uint16_t cover[128*160];
 rf_tick(&s,t);rf_render(&s,cover,128,160);
 for(int i=0;i<128*160;i++){
 unsigned c=cover[i]; *out++=(c>>8)&248;*out++=(c>>3)&252;*out++=(c<<3)&248;
 }
}
