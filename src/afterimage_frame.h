#ifndef MUGEN_AFTERIMAGE_FRAME_H
#define MUGEN_AFTERIMAGE_FRAME_H

/* A recorded frame (0x114 bytes; AfterImage.frames holds AFTERIMAGE_FRAMES of them). */
typedef struct AfterImageFrame {
    int sprite;             /* 0x000 slot of the sprite in the animation's sprite set, -1 = none */
    int layer;              /* 0x004 sort key of the animation (AnimState.layer) */
    DrawParams dp;          /* 0x008 draw parameters, position and scale in game space */
    PalFx palfx;            /* 0x068 rebuilt by AfterImage_Draw */
    PalRemap remap;         /* 0x090 remapping of the owner when recorded */
} AfterImageFrame;
MUGEN_ASSERT_OFFSET(AfterImageFrame, dp, 0x008);
MUGEN_ASSERT_OFFSET(AfterImageFrame, palfx, 0x068);
MUGEN_ASSERT_OFFSET(AfterImageFrame, remap, 0x090);
MUGEN_ASSERT_SIZE(AfterImageFrame, 0x114);

#define AFTERIMAGE_FRAMES 60

#endif
