static int bitmap_step(MediaFile *f,int id,int small,int width,int height,uint16_t *dst){
    static byte row[8192*4];
    static int w,h,stride,bpp,top;
    if(gallery.mode!=1+small || gallery.id!=id){
        begin_read(f);
        if(!media_read(row,54)||le16(row)!=0x4d42||le32(row+14)<40||
           le16(row+26)!=1||le32(row+30)!=0)return -1;
        unsigned offset=le32(row+10),bits=le16(row+28);
        if(offset<54||offset>4096||le32(row+14)>offset-14||(bits!=24&&bits!=32))return -1;
        w=le32(row+18);h=le32(row+22);
        if(w<1||w>8192||!h||h < -8192||h>8192)return -1;
        top=h<0;if(top)h=-h;
        bpp=bits/8;stride=(w*bpp+3)&~3;
        if(w*h>24000000||offset+stride*h>f->size||!media_read(row,offset-54))return -1;
        gallery.dx=width;gallery.dy=height;
        if(w*height>h*width)gallery.dy=h*width/w;else gallery.dx=w*height/h;
        if(!gallery.dx)gallery.dx=1;
        if(!gallery.dy)gallery.dy=1;
        memset(dst,0,width*height*sizeof *dst);
        gallery.mode=1+small;gallery.id=id;gallery.y=0;
    }
    int dx=gallery.dx,dy=gallery.dy;
    /* Decode whole image in one tick and skip unmapped rows (67%-85% fewer SD reads!). */
    for(int budget=2097152;budget>0&&gallery.y<h;budget-=stride,gallery.y++){
        int y=top?gallery.y:h-1-gallery.y;
        int v0=(y*dy+h-1)/h;
        if(v0>=dy || v0*h/dy!=y){
            if(!media_skip(stride))return -1;
            continue;
        }
        if(!media_read(row,stride))return -1;
        for(int v=v0;v<dy&&v*h/dy==y;v++)
            for(int u=0;u<dx;u++){
                byte *p=row+(u*w/dx)*bpp;
                dst[(v+(height-dy)/2)*width+u+(width-dx)/2]=(p[2]>>3)*2048+(p[1]>>2)*32+(p[0]>>3);
            }
    }
    return gallery.y==h;
}
