#ifndef MUGEN_TITLE_VIDEO_H
#define MUGEN_TITLE_VIDEO_H

typedef struct TitleVideo TitleVideo;

TitleVideo *TitleVideo_Create(int item);
void TitleVideo_Free(TitleVideo *video);
void TitleVideo_SetPlayback(TitleVideo *video, int active);
/* Draws the latest frame, centered behind the menu and fitted to its viewport. */
int TitleVideo_Draw(TitleVideo *video, float width, float height);
int TitleVideo_DrawSlide(TitleVideo *video, float width, float height, int ticks, int duration, float distance);

#ifdef __ANDROID__
#include <jni.h>
void TitleVideo_Bind(JNIEnv *env, JavaVM *vm);
#endif

#endif
