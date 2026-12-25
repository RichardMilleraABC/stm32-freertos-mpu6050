#ifndef __IMU_H
#define __IMU_H


#include "MPU6050.h"

void IMU_Calibrate(MPU6050 *MPU_Set);
void IMUupdate(MPU6050* MPU_Set, Angle* angle, float dt);

#endif
