#ifndef MUGEN_TITLE_VIDEO_H
#define MUGEN_TITLE_VIDEO_H

typedef struct TitleVideo TitleVideo;

TitleVideo *TitleVideo_Create(int item);
void TitleVideo_Free(TitleVideo *video);
void TitleVideo_SetPlayback(TitleVideo *video, int active, int focused);
/* Draws the latest frame, centered on x and anchored at its bottom edge. */
int TitleVideo_Draw(TitleVideo *video, float x, float y, float max_edge);

#ifdef __ANDROID__
#include <jni.h>
void TitleVideo_Bind(JNIEnv *env, JavaVM *vm);
#endif

#endif
