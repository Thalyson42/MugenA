#ifndef MUGEN_SIMUL_CAMERA_H
#define MUGEN_SIMUL_CAMERA_H

enum { SIMUL_CAMERA_DEFAULT, SIMUL_CAMERA_ZOOM_OUT, SIMUL_CAMERA_DYNAMIC, SIMUL_CAMERA_COUNT };

#ifdef MUGEN_PLATFORM_ANDROID
extern int g_simulCameraMode;
extern int g_onlineSimulCameraMode;
const char *Options_SimulCameraName(int mode);
void Camera_DrawAirView(void);
#endif

#endif
