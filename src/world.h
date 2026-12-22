/* Original two-pixel landscape tiles. Coordinates are local to each panel. */
static void world(uint16_t *p,int width,int height,int style){
    static const unsigned skies[][5]={
        {0x225aba,0x98eeff,0x4887ad,0x255fab,0x52b9ce},
        {0x101e3a,0x63c998,0x225b59,0x103f48,0x2d897c},
        {0x604496,0xffb575,0x945b78,0x573e88,0xeb8890},
        {0x143876,0x8cdaff,0x5279b1,0x265491,0x5bd6ee},
        {0x592980,0xff91bf,0x86569c,0x49347c,0xcc6eb3},
        {0x092c38,0x8dd78c,0x346254,0x144040,0x549d72}};
    const unsigned *c=skies[style];
    int W=width/2,H=height/2,sea=H*59/100,sun=W*(style%2?31:68)/100;
    int sy=sea*74/100,r=H/22+2;
#define B(x,y,a,b,col) fill_rect(p,width,height,2*(x),2*(y),2*(a),2*(b),col,256)
    for(int j=0;j<H;j++) B(0,j,W,1,j<sea?c_lerp(c[0],c[1],256*j/sea):c_lerp(c[4],c[3],256*(j-sea)/(H-sea)));
    for(int i=0;i<38;i++){
        int x=(i*37+7)%W,y=(i*i*7+11)%sea;
        if(style%2)B(x,y,1,1,0xfff8ce);
        else if(i<5){
            fill_rect(p,width,height,2*x,2*y,34,4,0xffffff,105);
            fill_rect(p,width,height,2*x+8,2*y-4,14,4,0xffffff,105);
        }
    }
    for(int k=4;k>0;k--)fill_rect(p,width,height,2*(sun-r-k),2*(sy-r-k),4*(r+k),4*(r+k),0xffeaab,26);
    B(sun-r,sy-r,2*r,2*r,style%2?0xdfffe8:0xfff4b2);
    for(int i=0;i<2;i++)for(int x=0;x<W;x+=3){
        int v=(x/3+style*3+i*7)%16;
        int n=1+(v>8?16-v:v)*(sea/5+2)/8;
        if(i)n=n/2+((x/3)%3);
        B(x,sea-n,3,n,i?c[3]:c[2]);
        if(style==3&&n>5)B(x,sea-n,3,2,0xf2fcff);
    }
    for(int j=sea;j<H;j++){
        B((j*41)%W,j,3+j%6,1,c[4]);
        if(j%3) B(sun-r+(j*7)%6,j,2*r-j%4,1,j%2?0xffdb9d:0xfff6c8);
    }
    for(int side=0;side<2;side++){
        int X=side?W-1:0,dir=side?-1:1;
        int top=sea-2+(side^(style%2))*H/9;
        unsigned grass=style==3?0xe3faff:style%2?0x77c86a:0xace554;
        for(int i=0;i<5;i++){
            int len=W*(18+5*i)/100,y=top+i*(H/16+1),x=side?W-len:0;
            B(x,y,len,H-y,0x52363c);
            for(int j=0;j<len;j+=3)for(int k=2;k<H-y;k+=3)
                B(x+j,y+k,3,3,((j*13+k*7)%11)<5?0x825343:0x68423e);
            B(x,y,len,3,0x367548); B(x,y,len,1,grass);
            for(int j=1;j<len;j+=4)B(x+j,y+1,2,1,0x529146);
        }
        int x=X+dir*(W/10),u=H/45+1,y=top-6*u;
        B(x-u,y,2*u,6*u,0x452937);B(x-u,y,u,6*u,0x916044);
        unsigned leaf=style==4?0xed709e:style%2?0x105447:0x288049;
        unsigned lit=style==4?0xffc4cc:style%2?0x389967:0x7ac848;
        for(int i=0;i<3;i++){
            int a=(5-i)*u,b=y+(2-i*2)*u;
            B(x-a,b,2*a,2*u+1,leaf);
            B(x-a,b,2*a,u,lit);
            for(int j=0;j<2*a;j+=3)B(x-a+j,b+(j+i)%3,1,1,lit);
            if(style==3)B(x-a,b,2*a,1,0xffffff);
        }
        for(int i=0;i<3;i++){
            int a=X+dir*(W/5+i*3),b=top+(H/16+1)*(1+i/2);
            B(a,b-2,1,2,0x588c40);B(a,b-3,2,2,i==1?0xffdb62:0xff6971);
        }
    }
    for(int j=0;j<H/6;j++)B(0,H-H/6+j,W,1,c_lerp(0x22553e,0x0a2532,j*256/(H/6)));
#undef B
}
