#include "stm32f10x.h"                  // Device header
#include "math.h"
#include "IMU.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

#define Acc_Gain    0.00048828125f 
#define Gyro_Gr	    0.0010641f  
#define RadtoDeg    57.324841f	
#define G			9.80665f	
#define Kp_IMU 		1.0f       
#define Ki_IMU 		0.008f                   /* halfT 不再写死，由调用者传入实测 dt */


float GYRO_X_BIAS = 0.0f;
float GYRO_Y_BIAS = 0.0f;
float GYRO_Z_BIAS = 0.0f;


float q0 = 1, q1 = 0, q2 = 0, q3 = 0;   
float exInt = 0, eyInt = 0, ezInt = 0;   
float imuyaw,imuyawlast,iyaw,imux;		
		



void IMU_Calibrate(MPU6050 *MPU_Set)
{
    int32_t sumX = 0;
    int32_t sumY = 0;
    int32_t sumZ = 0;
    uint16_t i;

    for (i = 0; i < 300; i++)
    {
        MPU6050_GetData(MPU_Set);

        sumX += MPU_Set->GyroX;
        sumY += MPU_Set->GyroY;
        sumZ += MPU_Set->GyroZ;

        vTaskDelay(pdMS_TO_TICKS(2));
    }

    GYRO_X_BIAS = (float)sumX / 300.0f;
    GYRO_Y_BIAS = (float)sumY / 300.0f;
    GYRO_Z_BIAS = (float)sumZ / 300.0f;
}


void IMUupdate(MPU6050* MPU_Set, Angle* angle, float dt)
{
	float halfT = dt * 0.5f;   /* 积分半步长：一阶积分公式里用的是 dt/2 */

	float norm;   /* 向量模长 */
	float vx, vy, vz;
	float ex, ey, ez;
	
	
// 保存更新前的四元数
	float last_q0 = q0;
	float last_q1 = q1;
	float last_q2 = q2;
	float last_q3 = q3;
	
	float ax = MPU_Set->AccX; 	float ay = MPU_Set->AccY;	float az = MPU_Set->AccZ;
	float gx = MPU_Set->GyroX - GYRO_X_BIAS;
	float gy = MPU_Set->GyroY - GYRO_Y_BIAS;
	float gz = MPU_Set->GyroZ - GYRO_Z_BIAS;
	
	ax = (float)ax * Acc_Gain * G;  
	ay = (float)ay * Acc_Gain * G;  
	az = (float)az * Acc_Gain * G;

	gx = (float) gx * Gyro_Gr;  
	gy = (float) gy * Gyro_Gr;
	gz = (float) gz * Gyro_Gr;
    
	norm = sqrtf(ax*ax + ay*ay + az*az);
	if (norm < 1e-3f)            /* 加速度数据无效（全 0 / 异常值）直接跳过本轮 */
	{
		return;
	}
	ax = ax / norm;
	ay = ay / norm;
	az = az / norm;

	
	vx = 2*(q1*q3 - q0*q2);                                                                                                             
	vy = 2*(q0*q1 + q2*q3);
	vz = q0*q0 - q1*q1 - q2*q2 + q3*q3 ;
 
	
	ex = (ay*vz - az*vy) ;                                                                  
	ey = (az*vx - ax*vz) ;
	ez = (ax*vy - ay*vx) ;
  
	
	exInt = exInt + ex * Ki_IMU;                                 
	eyInt = eyInt + ey * Ki_IMU;
	ezInt = ezInt + ez * Ki_IMU;

	
	gx = gx + Kp_IMU*ex + exInt; 
	gy = gy + Kp_IMU*ey + eyInt;
	gz = gz + Kp_IMU*ez + ezInt;  


	// 使用同一组旧值计算新的四元数
	q0 = last_q0 + (-last_q1*gx - last_q2*gy - last_q3*gz)*halfT;
	
	q1 = last_q1 + (last_q0*gx + last_q2*gz - last_q3*gy)*halfT;
	
	q2 = last_q2 + (last_q0*gy - last_q1*gz + last_q3*gx)*halfT;
	
	q3 = last_q3 + (last_q0*gz + last_q1*gy - last_q2*gx)*halfT;
	

	norm = sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
	q0 = q0 / norm;
	q1 = q1 / norm;
	q2 = q2 / norm;
	q3 = q3 / norm;

	angle->Yaw += gz * RadtoDeg * dt;   /* 用实测周期积分，不再写死 0.2s */
	
	if (angle->Yaw > 180) 
	{
		angle->Yaw -= 360;
	} 
	else if (angle->Yaw < -180) 
	{
		angle->Yaw += 360;
	}    
	//Yaw

		angle->Roll  = -asinf(2.0f * q1 * q3 - 2.0f * q0 * q2)*RadtoDeg; // Roll

		angle->Pitch = atan2f(2.0f * q2 * q3 + 2.0f * q0 * q1, q0*q0 - q1*q1 - q2*q2 + q3*q3)* RadtoDeg; // Pitch
}




