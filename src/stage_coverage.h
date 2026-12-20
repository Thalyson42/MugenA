#ifndef MUGEN_STAGE_COVERAGE_H
#define MUGEN_STAGE_COVERAGE_H
/* Conservative, draw-independent geometry. Bounds are endpoint-exclusive. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct StageRect { double l,t,r,b; } StageRect;
#define STAGE_COVER_MAX 128
static int StageRectValid(StageRect r)
{
    return isfinite(r.l)&&isfinite(r.t)&&isfinite(r.r)&&isfinite(r.b)&&r.l<r.r&&r.t<r.b;
}
static StageRect StageRectIntersect(StageRect a,StageRect b)
{
    StageRect r={fmax(a.l,b.l),fmax(a.t,b.t),fmin(a.r,b.r),fmin(a.b,b.b)};
    return r;
}
static int StageRectCompare(const void *a,const void *b)
{
    double x=((const StageRect *)a)->l,y=((const StageRect *)b)->l;
    return (x>y)-(x<y);
}
static int StageDoubleCompare(const void *a,const void *b)
{
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
static int StageRectsCover(const StageRect *rects,int n,StageRect view)
{
    if (n<1||n>STAGE_COVER_MAX||!StageRectValid(view)) return 0;
    double rows[2*STAGE_COVER_MAX+2]; int ny=0;
    rows[ny++]=view.t; rows[ny++]=view.b;
    for (int i=0;i<n;++i) {
        if (!StageRectValid(rects[i])) continue;
        if (rects[i].t>view.t&&rects[i].t<view.b) rows[ny++]=rects[i].t;
        if (rects[i].b>view.t&&rects[i].b<view.b) rows[ny++]=rects[i].b;
    }
    qsort(rows,ny,sizeof(*rows),StageDoubleCompare);
    for (int y=0;y+1<ny;++y) {
        if (rows[y]==rows[y+1]) continue;
        StageRect spans[STAGE_COVER_MAX]; int count=0;
        for (int i=0;i<n;++i)
            if (StageRectValid(rects[i])&&rects[i].t<=rows[y]&&rects[i].b>=rows[y+1]) spans[count++]=rects[i];
        qsort(spans,count,sizeof(*spans),StageRectCompare);
        double covered=view.l;
        for (int i=0;i<count&&covered<view.r;++i) {
            if (spans[i].l>covered) return 0;
            if (spans[i].r>covered) covered=spans[i].r;
        }
        if (covered<view.r) return 0;
    }
    return 1;
}

#ifdef MUGEN_PLATFORM_ANDROID
/* Extract before texture upload. Alpha must be fully opaque for a coverage
 * proof. Indexed zero is transparent, RGB is opaque, RGBA uses byte alpha. */
static void StageSpriteOpacity(Sprite *spr,const void *data,size_t size,int bpp)
{
    int bytes=bpp/8,w=spr->w,h=spr->h;
    memset(spr->opaque_rows,0,sizeof(spr->opaque_rows));
    spr->mostly_opaque=0;
    if (!data||w<1||h<1||h>65535||(bpp!=8&&bpp!=24&&bpp!=32)||
        (size_t)w>size/(size_t)h/(size_t)bytes) return;
    const unsigned char *pixels=data;
    size_t transparent=0; int start=-1,band=0;
    for (int y=0;y<=h;++y) {
        int solid=y<h;
        if (y<h) for (int x=0;x<w;++x) {
            const unsigned char *p=pixels+((size_t)y*w+x)*bytes;
            int alpha=bpp==8 ? (p[0]?255:0) : bpp==32 ? p[3] : 255;
            transparent+=alpha<255;
            if (alpha<255) solid=0;
        }
        if (solid) {if(start<0) start=y;}
        else if(start>=0) {
            if (band<SPRITE_OPAQUE_BANDS) {
                spr->opaque_rows[band][0]=(unsigned short)start;
                spr->opaque_rows[band++][1]=(unsigned short)y;
            }
            start=-1;
        }
    }
    spr->mostly_opaque=transparent<=(size_t)w*h/100;
}
#endif
#endif
