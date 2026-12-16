#ifndef MUGEN_SCREEN_FORMAT_H
#define MUGEN_SCREEN_FORMAT_H
#include <math.h>

/* A fullscreen backdrop may be centred or anchored to either edge. */
static inline int Screen_CoverBackdrop(DrawParams *parent, const DrawParams *frame,
                                       const Sprite *sprite, double width, double height)
{
    if (width <= height || height <= 0 || frame->angle || frame->angle_y || frame->angle_z ||
        frame->top_stretch != 1 || frame->bottom_stretch != 1 || frame->width_ratio != 1)
        return 0;
    unsigned flip = frame->flip ^ frame->flip2;
    double sx = frame->scale_x * frame->scale2_x * ((flip & DRAW_FLIP_H) ? -1 : 1);
    double sy = frame->scale_y * frame->scale2_y * ((flip & DRAW_FLIP_V) ? -1 : 1);
    double w = fabs(sprite->w * sx), h = fabs(sprite->h * sy);
    double cx = frame->x + (.5 * sprite->w - sprite->x) * sx;
    double cy = frame->y + (.5 * sprite->h - sprite->y) * sy;
    if (w >= width || w < 1.28 * height || h < .95 * height || fabs(cy - height/2) > .06 * height)
        return 0;
    double tolerance = width * .04;
    if (fabs(cx - width/2) > tolerance && fabs(cx - w/2) > tolerance &&
        fabs(cx + w/2 - width) > tolerance) return 0;
    double zoom = fmax(width/w, height/h);
    if (zoom > 1.75) return 0;
    parent->x = width/2 + (parent->x - cx) * zoom;
    parent->y = height/2 + (parent->y - cy) * zoom;
    parent->scale_x *= zoom;
    parent->scale_y *= zoom;
    return 1;
}
#endif
