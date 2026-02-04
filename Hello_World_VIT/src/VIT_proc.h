/*
 * Copyright 2020-2024, 2026 NXP
 * 
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _VIT_PROC_H_
#define _VIT_PROC_H_


#include "PL_platformTypes_CortexM.h"
#include "VIT.h"

#define VIT_WW_DETECT       (1 << 0)
#define VIT_CMD_DETECT      (1 << 1)

#define DEMO_FRAME_MS       (30)    // Only 10 or 30 ms supported by VIT
#define SAMPLES_PER_FRAME   (VIT_SAMPLE_RATE * DEMO_FRAME_MS / 1000U)



/* 1: Use mic distances of 4MicA config of 8CH-DMIC board  */
/* 0: Use mic distances of 2 on-board DMICs of RD-RW61X IPA-2A/V2 */
#define MIC_4CH_CONFIG              1

#ifdef AFE_VOICESEEKER
#define VOICESEEKER_ENABLE          1
#if MIC_4CH_CONFIG
#define NUMBER_OF_CHANNELS          4
#else
#define NUMBER_OF_CHANNELS          2
#endif
#else
#define NUMBER_OF_CHANNELS          1
#endif


#define VIT_CMD_0		0
#define VIT_CMD_1		1
#define VIT_CMD_2		2
#define VIT_CMD_3		3
#define VIT_CMD_4		4
#define VIT_CMD_5		5
#define VIT_CMD_6		6
#define VIT_CMD_7		7
#define VIT_CMD_8		8
#define VIT_CMD_9		9
#define VIT_CMD_10		10
#define VIT_CMD_11		11
#define VIT_CMD_12		12
#define VIT_CMD_13		13
#define VIT_CMD_14		14
#define VIT_CMD_15		15

#define UNKNOWN_CMD				VIT_CMD_0
#define HI_CMD      			VIT_CMD_1
#define HELLO_CMD	    		VIT_CMD_2
#define	GOODBYE_CMD				VIT_CMD_3
#define	BLUE_LIGHT  			VIT_CMD_4
#define	RED_LIGHT				VIT_CMD_5
#define	GREEN_LIGHT				VIT_CMD_6
#define	WHITE_LIGHT				VIT_CMD_7
#define	TELL_ME_SMTNG			VIT_CMD_8
#define LIGHT_OFF				VIT_CMD_9
#define	RANDOM_NUMBER			VIT_CMD_10





typedef int (*VIT_Initialize_T)(void *arg);
typedef int (*VIT_Execute_T)(void *arg, void *inputBuffer, int size);
typedef int (*VIT_Deinit_T)(void);

extern VIT_Initialize_T VIT_Initialize_func;
extern VIT_Execute_T VIT_Execute_func;
extern VIT_Deinit_T VIT_Deinit_func;

uint16_t get_cmd_id_value(void);

void set_cmd_id_value(uint16_t val);

void VIT_Task(void *pvParameters);

#endif
