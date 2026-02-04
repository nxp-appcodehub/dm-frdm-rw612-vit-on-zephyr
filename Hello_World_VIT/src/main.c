/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <zephyr/kernel.h>
#include <zephyr/audio/dmic.h>

#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/drivers/gpio.h>

#include "arm_math.h"
#include "VIT_proc.h"
#include "VIT.h"
#include "PL_platformTypes_CortexM.h"
#include "VIT_Model_en.h"



LOG_MODULE_REGISTER(dmic_sample);

/* *********************************************************************************************************
*	DEFINES
********************************************************************************************************* */

#define LED1_NODE DT_ALIAS(led1)
#define LED2_NODE DT_ALIAS(led2)
#define LED3_NODE DT_ALIAS(led3)

#define DEMO_CHANNEL_NUM        2
#define DEMO_MAX_CHANNEL_NUM    2
#define PDM_BYTE_DEPTH          2

/* VIT DEFINES*/
#define DEVICE_ID VIT_RW610

#define VOICE_COMMANDS

#define MEMORY_ALIGNMENT    8 // in bytes

#define BYTE_DEPTH          2
#define VIT_CMD_TIME_SPAN   5.0
#define MODEL_LOCATION      VIT_MODEL_IN_FAST_MEM
#ifdef SPEECH_TO_INTENT
#define VIT_OPERATING_MODE (VIT_WAKEWORD_ENABLE | VIT_SPEECH2INTENT_ENABLE)
#else
#define VIT_OPERATING_MODE (VIT_WAKEWORD_ENABLE | VIT_VOICECMD_ENABLE)
#endif

#define VIT_MEM_INFO        1   // Print VIT memory usage
#define RECORD_MIC          0   // Save mic data into a buffer for debugging purposes. Can export data with debugger and import PCM data into Audacity SW.
#define CPU_PROFILING       1   // Enable VIT and VoiceSeeker profiling of CPU usage
#define MIC_DB              1   // Calculate dB of mic data

#define WINDOW_FRAMES       (1000 / DEMO_FRAME_MS)  // One measurement per ~1s

/*DMIC DEFINES*/
#define SAMPLE_RATE      16000
#define SAMPLE_BIT_WIDTH 16
#define BYTES_PER_SAMPLE sizeof(int16_t)
#define READ_TIMEOUT     1000  /* Milliseconds to wait for a block to be read */

/* Size of a block for 100 ms of audio data (16000 samples/sec * 0.1 sec = 1600 samples) */
//#define BLOCK_SIZE       (BYTES_PER_SAMPLE * (SAMPLE_RATE / 10))
#define BLOCK_SIZE       (SAMPLES_PER_FRAME * PDM_BYTE_DEPTH * DEMO_CHANNEL_NUM)

/* Memory slab for audio buffers */
#define BLOCK_COUNT      8  /* Increased for continuous processing */
K_MEM_SLAB_DEFINE_STATIC(mem_slab, BLOCK_SIZE, BLOCK_COUNT, 4);

/* Thread stack size */
#define DMIC_THREAD_STACK_SIZE 4096//2048
#define DMIC_THREAD_PRIORITY   2

/* DMIC Record Defines*/
#if RECORD_MIC
#define TEST_BUFF_DURATION  2U
#define TEST_BUFF_FRAMES    (TEST_BUFF_DURATION * 1000U / DEMO_FRAME_MS)
#define RECORD_BYTE_DEPTH   2
#define FRAME_SIZE          (SAMPLES_PER_FRAME * RECORD_BYTE_DEPTH * (DEMO_CHANNEL_NUM + 1))
#define TEST_BUFF_SIZE      (SAMPLES_PER_FRAME * RECORD_BYTE_DEPTH * (DEMO_MAX_CHANNEL_NUM + 1) * TEST_BUFF_FRAMES)
#endif


/* *********************************************************************************************************
*	VARIABLES
********************************************************************************************************* */
/*
 * A build error on this line means your board is unsupported.
 * See the sample documentation for information on how to fix this.
 */
static const struct gpio_dt_spec led1 = GPIO_DT_SPEC_GET(LED1_NODE, gpios);
static const struct gpio_dt_spec led2 = GPIO_DT_SPEC_GET(LED2_NODE, gpios);
static const struct gpio_dt_spec led3 = GPIO_DT_SPEC_GET(LED3_NODE, gpios);

uint16_t cmd_id = 0;

/*VIT Variables*/
static VIT_Handle_t             VITHandle = PL_NULL;            // VIT handle pointer
static VIT_InstanceParams_st    VITInstParams;                  // VIT instance parameters structure
static VIT_ControlParams_st     VITControlParams;               // VIT control parameters structure
static PL_MemoryTable_st        VITMemoryTable;                 // VIT memory table descriptor
static PL_BOOL                  InitPhase_Error = PL_FALSE;
static PL_INT8                  *pMemory[PL_NR_MEMORY_REGIONS]; 
static PL_INT16                 *VIT_InputData;
#ifdef AFE_VOICESEEKER
static AFE_VoiceSeeker_st       AFE_VoiceSeekerConfig;
#endif

// To manage the input data to VoiceSeeker
static PL_INT32  TempData[SAMPLES_PER_FRAME * DEMO_MAX_CHANNEL_NUM];         // data in Float32 or int32_t

#if RECORD_MIC
static int8_t record_mic_buff[TEST_BUFF_SIZE];
static uint32_t AudioIoFrameCnt = 0;
#endif

#if CPU_PROFILING
static uint32_t cpu_profiling_count = 0;
static uint32_t cycles[WINDOW_FRAMES] = { 0 };
static uint32_t vs_cycles[WINDOW_FRAMES] = { 0 };
#endif

#if MIC_DB
static uint32_t mic_db_count = 0;
static float rms[DEMO_MAX_CHANNEL_NUM+1][WINDOW_FRAMES] = { 0 };
static float float_inputBuffer[SAMPLES_PER_FRAME] = { 0 };
#endif

uint8_t *superbuff;

/*DMIC Variables*/
/* Thread data */
static struct k_thread dmic_thread;
static K_THREAD_STACK_DEFINE(dmic_thread_stack, DMIC_THREAD_STACK_SIZE);

/* Flag to control thread execution */
static volatile bool dmic_running = false;


/* *********************************************************************************************************
*	PROTOTYPES
********************************************************************************************************* */
void DeInterleave(const PL_INT16 *pDataInput, PL_INT16 *pDataOutput, PL_UINT16 FrameSize, PL_UINT16 ChannelNumber);

/* Audio processing function prototype */
static void process_audio_data(uint8_t *audio_data, size_t size);

void ActionFromCommand (VIT_VoiceCommand_st VoiceCommand);

/* *********************************************************************************************************
*	CODE
********************************************************************************************************* */

#if CPU_PROFILING
static void enableCpuCycleCounter(void)
{
    /* Make sure the DWT trace function is enabled. */
    if (CoreDebug_DEMCR_TRCENA_Msk != (CoreDebug_DEMCR_TRCENA_Msk & CoreDebug->DEMCR))
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    }

    /* CYCCNT not supported on this device. */
    assert(DWT_CTRL_NOCYCCNT_Msk != (DWT->CTRL & DWT_CTRL_NOCYCCNT_Msk));

    /* Read CYCCNT directly if CYCCENT has already been enabled, otherwise enable CYCCENT first. */
    if (DWT_CTRL_CYCCNTENA_Msk != (DWT_CTRL_CYCCNTENA_Msk & DWT->CTRL))
    {
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
}

static uint32_t getCpuCycleCount(void)
{
    return DWT->CYCCNT;
}
#endif

VIT_ReturnStatus_en VIT_ModelInfo(void)
{
    VIT_ReturnStatus_en VIT_Status;
    VIT_ModelInfo_st Model_Info;
    VIT_Status = VIT_GetModelInfo(&Model_Info);
    if (VIT_Status != VIT_SUCCESS)
    {
        printk("VIT_GetModelInfo error: %d\r\n", VIT_Status);
        return VIT_INVALID_MODEL;
    }

    printk("\n  VIT Model info\r\n");
    printk("  VIT Model Release: 0x%04x\r\n", Model_Info.VIT_Model_Release);
    if (Model_Info.pLanguage != PL_NULL)
    {
        printk("  Language supported: %s \r\n", Model_Info.pLanguage);
    }
    printk("  Number of WakeWords supported : %d \r\n", Model_Info.NbOfWakeWords);

    printk("  Number of Commands supported : %d \r\n", Model_Info.NbOfVoiceCmds);

    if (!Model_Info.WW_VoiceCmds_Strings) // Check here if Model is containing WW and CMDs strings
    {
        printk("  VIT_Model integrating WakeWord and Voice Commands strings: NO\r\n");
    }
    else
    {
        const char *ptr;

        printk("  WakeWords supported : \r\n");
        ptr = Model_Info.pWakeWord_List;
        if (ptr != PL_NULL)
        {
            for (PL_UINT16 i = 0; i < Model_Info.NbOfWakeWords; i++)
            {
                printk("   '%s' \r\n", ptr);
                ptr += strlen(ptr) + 1; // to consider NULL char
            }
        }


        printk("  Voice commands supported: \r\n");
        ptr = Model_Info.pVoiceCmds_List;
        if (ptr != PL_NULL)
        {
            for (PL_UINT16 i = 0; i < Model_Info.NbOfVoiceCmds; i++)
            {
                printk("   '%s' \r\n", ptr);
                ptr += strlen(ptr) + 1; // to consider NULL char
            }
        }
    }

    /*
     *   VIT Get Library information
     */
    VIT_LibInfo_st Lib_Info;
    VIT_Status = VIT_GetLibInfo(&Lib_Info);
    if (VIT_Status != VIT_SUCCESS)
    {
        printk("VIT_GetLibInfo error: %d\r\n", VIT_Status);
        return VIT_INVALID_STATE;
    }
    printk("\n  VIT Lib Info\r\n");
    printk("  VIT LIB Release: 0x%04x\r\n", Lib_Info.VIT_LIB_Release);
    printk("  VIT Features supported by the lib: 0x%04x\r\n", Lib_Info.VIT_Features_Supported);
    printk("  Number of channels supported by VIT lib: %d\r\n", Lib_Info.NumberOfChannels_Supported);

    /*
     *   Configure VIT Instance Parameters
     */
    // Check that NUMBER_OF_CHANNELS is supported by VIT
    // Retrieve from VIT_GetLibInfo API the number of channel supported by the VIT lib
//    PL_UINT16 max_nb_of_Channels = Lib_Info.NumberOfChannels_Supported;
//    if (NUMBER_OF_CHANNELS > max_nb_of_Channels)
//    {
//        PRINTF("VIT lib is supporting only: %d channels\r\n", max_nb_of_Channels);
//        return VIT_INVALID_PARAMETER_OUTOFRANGE;
//    }
    return VIT_SUCCESS;
}

/**
 * @brief Initialization of VIT
 */
int VIT_Initialize(void *arg)
{
    VIT_ReturnStatus_en VIT_Status = VIT_SUCCESS;
    uint16_t i, minIdx; /* loop index */
    int32_t temp32;     /* temporary address */
    int16_t j;          /* loop index */
    uint16_t order[PL_NR_MEMORY_REGIONS];

#if CPU_PROFILING
    enableCpuCycleCounter();
    cpu_profiling_count = 0;
#endif
#if MIC_DB
    mic_db_count = 0;
#endif

    VIT_Status = VIT_SetModel(VIT_Model_en, MODEL_LOCATION);

    if (VIT_Status != VIT_SUCCESS)
    {
        return VIT_Status;
    }

    VIT_Status = VIT_ModelInfo();
    if (VIT_Status != VIT_SUCCESS)
    {
        return VIT_Status;
    }
    /*
     *   Configure VIT Instance Parameters
     */
    VITInstParams.SampleRate_Hz   = VIT_SAMPLE_RATE;
    VITInstParams.SamplesPerFrame = SAMPLES_PER_FRAME;
    VITInstParams.NumberOfChannel = _1CHAN;
    VITInstParams.DeviceId        = DEVICE_ID;
    VITInstParams.APIVersion      = VIT_API_VERSION;

    /*
     *   VIT get memory table: Get size info per memory type
     */
    VIT_Status = VIT_GetMemoryTable(PL_NULL, // VITHandle param should be NULL
                                    &VITMemoryTable, &VITInstParams);
    if (VIT_Status != VIT_SUCCESS)
    {
        LOG_ERR("VIT_GetMemoryTable error: %d\r\n", VIT_Status);
        return VIT_Status;
    }

    /* Initialize order variable */
    for (i = 0; i < PL_NR_MEMORY_REGIONS; i++)
    {
        order[i] = i;
    }

    /* Sort region indexes by region size */
    for (i = 0; i < (PL_NR_MEMORY_REGIONS - 1); i++)
    {
        minIdx = i;
        for (j = i + 1; j < PL_NR_MEMORY_REGIONS; j++)
            if (VITMemoryTable.Region[order[j]].Size < VITMemoryTable.Region[order[minIdx]].Size)
                minIdx = j;

        /* Swap indexes */
        temp32        = order[minIdx];
        order[minIdx] = order[i];
        order[i]      = temp32;
    }

    float total_size_allocated = 0;
    /*
     *   Reserve memory space: Malloc for each memory type
     */
    for (j = (PL_NR_MEMORY_REGIONS - 1); j >= 0; j--)
    {
        /* Log the memory size */
        if (VITMemoryTable.Region[order[j]].Size != 0)
        {
            // reserve memory space
            // NB: VITMemoryTable.Region[PL_MEMREGION_PERSISTENT_FAST_DATA] should be allocated
            //      in the fastest memory of the platform (when possible) - this is not the case in this example.
            pMemory[j] = malloc(VITMemoryTable.Region[order[j]].Size + MEMORY_ALIGNMENT);
            if (!pMemory[j])
            {
                return VIT_INVALID_NULLADDRESS;
            }
            VITMemoryTable.Region[order[j]].pBaseAddress = (void *)pMemory[j];

#if VIT_MEM_INFO
            printk(" VITMemoryTable.Region[");
            printk("%s", order[j] == PL_PERSISTENT_SLOW_DATA ? "SLOW_DATA" :
            		order[j] == PL_PERSISTENT_FAST_DATA ? "FAST_DATA" :
            		order[j] == PL_PERSISTENT_FAST_COEF ? "FAST_COEF" :
            		order[j] == PL_TEMPORARY_FAST ? "TEMP_FAST" : "UNKNOWN");
            //printk("] @ 0x%x", VITMemoryTable.Region[order[j]].pBaseAddress);
            //printk(" Size = %.1f kB\r\n", (float)(VITMemoryTable.Region[order[j]].Size) / 1024.0f);
            total_size_allocated += (float)(VITMemoryTable.Region[order[j]].Size) / 1024.0f;
#endif
        }
    }

#if VIT_MEM_INFO
    float vit_model_size_kb = (float) sizeof(VIT_Model_en) / 1024.0f;
    float vit_model_ram_size = 0;

    //printk(" RAM Allocated = %.1f kB\r\n", total_size_allocated);
    if (MODEL_LOCATION == VIT_MODEL_IN_SLOW_MEM)
        printk(" VIT_MODEL_IN_ROM");
    else if (MODEL_LOCATION == VIT_MODEL_IN_FAST_MEM)
        printk(" VIT_MODEL_IN_RAM");

    printk(" @ 0x%x",(unsigned int) &VIT_Model_en);
    printk(" Size = %.1f kB\r\n", (double) vit_model_size_kb);
    

    if (((int) &VIT_Model_en[0] & 0xFF000000) == 0x08000000)
    {
        vit_model_ram_size = 0; // Model placed in flash
    }
    else if (((int) &VIT_Model_en[0] & 0xFF000000) == 0x20000000)
    {
        vit_model_ram_size = vit_model_size_kb; // Model placed in RAM (CM33 system bus)
    }

    //printk("\r\n VIT Total RAM = %.1f kB\r\n", total_size_allocated + vit_model_ram_size);
#endif

    /*
     *    Create VIT Instance
     */
    VITHandle  = PL_NULL; // force to null address for correct memory initialization
    VIT_Status = VIT_GetInstanceHandle(&VITHandle, &VITMemoryTable, &VITInstParams);
    if (VIT_Status != VIT_SUCCESS)
    {
        InitPhase_Error = PL_TRUE;
        LOG_ERR("VIT_GetInstanceHandle error: %d\r\n", VIT_Status);
    }

    /*
     *    Test the reset (OPTIONAL)
     */
    if (!InitPhase_Error)
    {
        VIT_Status = VIT_ResetInstance(VITHandle);
        if (VIT_Status != VIT_SUCCESS)
        {
            InitPhase_Error = PL_TRUE;
            LOG_ERR("VIT_ResetInstance error: %d\r\n", VIT_Status);
        }
    }

    /*
     *   Set and Apply VIT control parameters
     */
    VITControlParams.OperatingMode     = VIT_OPERATING_MODE;
    VITControlParams.Feature_LowRes    = PL_FALSE;
    VITControlParams.Command_Time_Span = VIT_CMD_TIME_SPAN;

    if (!InitPhase_Error)
    {
        VIT_Status = VIT_SetControlParameters(VITHandle, &VITControlParams);
        if (VIT_Status != VIT_SUCCESS)
        {
            InitPhase_Error = PL_TRUE;
            LOG_ERR("VIT_SetControlParameters error: %d\r\n", VIT_Status);
            return VIT_Status;
        }
    }

#ifdef AFE_VOICESEEKER
    AFE_VoiceSeekerConfig.vsl_config.device_id = Device_RW610_CM33_NO_DSP;
    //AFE_VoiceSeekerConfig.vsl_config.num_mics = 2;
    int16_t VS_Status = AFE_VoiceSeeker_Init(&AFE_VoiceSeekerConfig, SAMPLES_PER_FRAME,
            NUMBER_OF_CHANNELS, VOICESEEKER_ENABLE);


    if (VS_Status != AFE_VOICESEEKER_SUCCESS)
    {
        LOG_ERR("AFE_VoiceSeeker_Init error: %d\r\n", VIT_Status);
    }
    else
    {
        VIT_Status = VIT_SUCCESS;
    }
#endif

    printk("\n[VIT] Started\r\n");
    return VIT_Status;
}

/**
 * @brief VIT Execute
 */
int VIT_Execute(void *arg, void *inputBuffer, int size)
{
    VIT_ReturnStatus_en VIT_Status = VIT_SUCCESS;
    VIT_VoiceCommand_st VoiceCommand; // Voice Command info
    VIT_WakeWord_st WakeWord;         // Wakeword info
    VIT_DetectionStatus_en VIT_DetectionResults = VIT_NO_DETECTION; // VIT detection result

#if CPU_PROFILING
    uint32_t tic = 0, toc = 0;
    uint32_t vs_tic = 0, vs_toc = 0;
#endif


    if (size != SAMPLES_PER_FRAME * DEMO_CHANNEL_NUM * BYTE_DEPTH)
    {
        printk("Input buffer format issue\r\n");
        return VIT_INVALID_FRAME_SIZE;
    }

    /*
    *   AFE VoiceSeeker Process
    */

    // Convert from float interleaved to float non-interleaved (Multichannel case)
    if (NUMBER_OF_CHANNELS > _1CHAN)
    {

#ifdef AFE_VOICESEEKER
        // De-Interleaved input streams to TempData
        // In place processing not supported
        DeInterleave(inputBuffer, (PL_INT16*) TempData, SAMPLES_PER_FRAME, DEMO_MAX_CHANNEL_NUM);

        PL_FLOAT *InputTempDataFloat = (float*) TempData;
        PL_INT16 *InputTempDataINT16 = (PL_INT16*) TempData;

        // Convert  INT16 Q15 data to Float data
#define INV_32768   3.0517578125e-05f
        for (PL_UINT16 i = FrameSize; i > 0; i--)
        {
            InputTempDataFloat[i - 1] = ((float) InputTempDataINT16[i - 1]) * INV_32768;
        }

        // AFE VoiceSeeker Processing : in place processing
        PL_INT16 VoiceSeekerStatus = 0;
#if CPU_PROFILING
        __disable_irq();
        vs_tic = getCpuCycleCount();
#endif
        VoiceSeekerStatus = AFE_VoiceSeeker_Process(&AFE_VoiceSeekerConfig, (float*) TempData,
                sizeof(PL_FLOAT) * SAMPLES_PER_FRAME * NUMBER_OF_CHANNELS);
#if CPU_PROFILING
        vs_toc = getCpuCycleCount();
        __enable_irq();
#endif

        if (VoiceSeekerStatus == AFE_VOICESEEKER_ERROR)
        {
            LOG_ERR("VoiceSeeker Error\n");
            return AFE_VOICESEEKER_ERROR;
        }
        else
        {
            // Convert VoiceSeeker output from Float data to INT16 Q15 data
            VIT_InputData = (PL_INT16*) TempData;
            for (PL_UINT16 i = 0; i < SAMPLES_PER_FRAME; i++)
            {
                VIT_InputData[i] = (PL_INT16) ((float) InputTempDataFloat[i] * 32768);
            }
        }
#endif

    }
    else
    {
        DeInterleave(inputBuffer, (PL_INT16*) TempData, SAMPLES_PER_FRAME, DEMO_MAX_CHANNEL_NUM);
        VIT_InputData = (PL_INT16*) TempData;             //Configure address of VIT_InputBuffer
    }

    /*
    *   VIT Process
    */

#if RECORD_MIC
     // Copy float vector to debug_buffer
     if (AudioIoFrameCnt * FRAME_SIZE < TEST_BUFF_SIZE )
     {
//         memcpy((void *)&record_mic_buff[AudioIoFrameCnt * FRAME_SIZE % TEST_BUFF_SIZE], (void *)VIT_InputData, FRAME_SIZE);

         PL_INT16 *InputTempRecordMic = (PL_INT16*) &record_mic_buff[AudioIoFrameCnt * SAMPLES_PER_FRAME * RECORD_BYTE_DEPTH % TEST_BUFF_SIZE];
//         PL_INT16 *InputTempRecordMic = (PL_INT16*) &record_mic_buff[AudioIoFrameCnt * FRAME_SIZE % TEST_BUFF_SIZE];
         PL_INT16 *pDataInput = (PL_INT16*) inputBuffer;

         for (PL_UINT16 i = 0; i < SAMPLES_PER_FRAME; i++)
         {
             InputTempRecordMic[i] = pDataInput[(i * NUMBER_OF_CHANNELS)];
//             InputTempRecordMic[i*5 + 0] = pDataInput[(i * NUMBER_OF_CHANNELS) + 0];
//             InputTempRecordMic[i*5 + 1] = pDataInput[(i * NUMBER_OF_CHANNELS) + 1];
//             InputTempRecordMic[i*5 + 2] = pDataInput[(i * NUMBER_OF_CHANNELS) + 2];
//             InputTempRecordMic[i*5 + 3] = pDataInput[(i * NUMBER_OF_CHANNELS) + 3];
//             InputTempRecordMic[i*5 + 4] = VIT_InputData[i];
         }
     }
     else if ( AudioIoFrameCnt * FRAME_SIZE == TEST_BUFF_SIZE )
     {
         printk("[VIT] Saved %ds of %d-ch mic data to record_mic_buff\r\n", TEST_BUFF_DURATION, NUMBER_OF_CHANNELS);
         printk("[VIT] %d bytes @ 0x%x\r\n", TEST_BUFF_SIZE, &record_mic_buff);
     }
     AudioIoFrameCnt++;
#endif

#if CPU_PROFILING
     __disable_irq();
    tic = getCpuCycleCount();
#endif
    VIT_Status = VIT_Process(VITHandle,
                             (void*)VIT_InputData, // temporal audio input data
                             &VIT_DetectionResults);
#if CPU_PROFILING
    toc = getCpuCycleCount();
     __enable_irq();
#endif
    if (VIT_Status != VIT_SUCCESS)
    {
        LOG_ERR("VIT_Process error: %d\r\n", VIT_Status);
        return VIT_Status; // will stop processing VIT and go directly to MEM free
    }

    if (VIT_DetectionResults == VIT_WW_DETECTED)
    {
        // Retrieve id of the WakeWord detected
        // String of the Command can also be retrieved (when WW and CMDs strings are integrated in Model)
        VIT_Status = VIT_GetWakeWordFound(VITHandle, &WakeWord);
        if (VIT_Status != VIT_SUCCESS)
        {
            LOG_ERR("VIT_GetWakeWordFound error : %d\r\n", VIT_Status);
            return VIT_Status; // will stop processing VIT and go directly to MEM free
        }
        else
        {
            // Retrieve WakeWord Name : OPTIONAL
            // Check first if WakeWord string is present
            if (WakeWord.pName != PL_NULL)
            {
                printk("\r\n - WW: %s", WakeWord.pName);
            }
#ifdef AFE_VOICESEEKER
            AFE_VoiceSeeker_TriggerFound(&AFE_VoiceSeekerConfig, WakeWord.StartOffset);
#endif
            /*Set event WW detect*/
            //you can add an event here to trigger an action in another thread or function when the WW is detected
        }
    }
#if defined(VOICE_COMMANDS)
    else if (VIT_DetectionResults == VIT_VC_DETECTED)
    {
        // Retrieve id of the Voice Command detected
        // String of the Command can also be retrieved (when WW and CMDs strings are integrated in Model)
        VIT_Status = VIT_GetVoiceCommandFound(VITHandle, &VoiceCommand);
        if (VIT_Status != VIT_SUCCESS)
        {
            LOG_ERR("VIT_GetVoiceCommandFound error: %d\r\n", VIT_Status);
            return VIT_Status; // will stop processing VIT and go directly to MEM free
        }
        else
        {
            printk("\r\n - CMD %d: ", VoiceCommand.Id);
            /*An optimal way to process VIT CMDS is to set an Event to process it on other thread*/
            
            set_cmd_id_value(VoiceCommand.Id);
            // Retrieve CMD Name: OPTIONAL
            // Check first if CMD string is present
            if (VoiceCommand.pName != PL_NULL)
            {
                printk(" %s", VoiceCommand.pName);
            }
            ActionFromCommand(VoiceCommand);
        }
    }
#endif
#if CPU_PROFILING
    uint32_t avg_cycles = 0, max_cycles = 0;
    uint32_t max_index = 0;

    cycles[cpu_profiling_count % WINDOW_FRAMES] = toc - tic;
    vs_cycles[cpu_profiling_count % WINDOW_FRAMES] = vs_toc - vs_tic;

    if (cpu_profiling_count == 0)
    {
        printk("\r\n VIT MHz\tVoiceSeeker MHz");
        printk("\r\n Avg\tMax\tAvg\tMax");
    }
    /* Calculate CPU usage for one window */
    if ((cpu_profiling_count + 1) % WINDOW_FRAMES == 0)
    {
        /* VIT */
        arm_mean_q31((q31_t*)cycles, WINDOW_FRAMES, (q31_t*)&avg_cycles);
        arm_max_q31((q31_t*)cycles, WINDOW_FRAMES, (q31_t*)&max_cycles, &max_index);

        /* Adjust for 1s of CPU usage depending on window size */
        printk("\r\n %.1f",(double) (((float) avg_cycles * WINDOW_FRAMES) / 1000000.0f));
        printk("\t%.1f",(double) (((float) max_cycles * WINDOW_FRAMES) / 1000000.0f));

        /* VoiceSeeker */
        arm_mean_q31((q31_t*)vs_cycles, WINDOW_FRAMES, (q31_t*)&avg_cycles);
        arm_max_q31((q31_t*)vs_cycles, WINDOW_FRAMES, (q31_t*)&max_cycles, &max_index);

        /* Adjust for 1s of CPU usage depending on window size */
        printk("\t%.1f",(double) (((float) avg_cycles * WINDOW_FRAMES) / 1000000.0f));
        printk("\t%.1f",(double) (((float) max_cycles * WINDOW_FRAMES) / 1000000.0f));
    }
    cpu_profiling_count++;
#endif

#if MIC_DB
    {
        //float sum[DEMO_MAX_CHANNEL_NUM] = { 0 };

        arm_q15_to_float(VIT_InputData, &float_inputBuffer[0], SAMPLES_PER_FRAME);
        /* Get RMS value */
        arm_rms_f32(&float_inputBuffer[0], SAMPLES_PER_FRAME, &rms[DEMO_MAX_CHANNEL_NUM][mic_db_count % WINDOW_FRAMES]);

        if (mic_db_count == 0)
        {
            printk("\tVSK dB");
        }
        /* Calculate average values for the selected window */
        if ((mic_db_count + 1) % WINDOW_FRAMES == 0)
        {
            float avg_rms = 0;
            float value_dB = 0;
            //float value_dBFS = 0;

            arm_mean_f32(&rms[DEMO_MAX_CHANNEL_NUM][0], WINDOW_FRAMES, &avg_rms);

            /* Convert to dB and dBFS */
            value_dB = 20 * log10f(avg_rms);
            //value_dBFS = 20 * log10f(avg_rms) + 3.0103f;

            printk("\t%.1f",(double) value_dB);
        }
    }

    DeInterleave(inputBuffer, (PL_INT16*) TempData, SAMPLES_PER_FRAME, DEMO_MAX_CHANNEL_NUM);

    for (uint8_t ch = 0; ch < DEMO_MAX_CHANNEL_NUM; ch++)
    {
        //float sum[DEMO_MAX_CHANNEL_NUM] = { 0 };

        PL_INT16 *InputTempDataINT16 = (PL_INT16*) TempData;

        arm_q15_to_float(&InputTempDataINT16[SAMPLES_PER_FRAME * ch], &float_inputBuffer[0], SAMPLES_PER_FRAME);
        /* Get RMS value */
        arm_rms_f32(&float_inputBuffer[0], SAMPLES_PER_FRAME, &rms[ch][mic_db_count % WINDOW_FRAMES]);

        if (mic_db_count == 0)
        {
            printk("\tch%d dB", ch);
        }
        /* Calculate average values for the selected window */
        if ((mic_db_count + 1) % WINDOW_FRAMES == 0)
        {
            float avg_rms[DEMO_MAX_CHANNEL_NUM] = { 0 };
            float value_dB[DEMO_MAX_CHANNEL_NUM] = { 0 };
            //float value_dBFS[DEMO_MAX_CHANNEL_NUM] = { 0 };

            arm_mean_f32(&rms[ch][0], WINDOW_FRAMES, &avg_rms[ch]);

            /* Convert to dB and dBFS */
            value_dB[ch] = 20 * log10f(avg_rms[ch]);
            //value_dBFS[ch] = 20 * log10f(avg_rms[ch]) + 3.0103f;

            printk("\t%.1f", (double) value_dB[ch]);
        }
    }
    mic_db_count++;
#endif

    return VIT_Status;
}

int VIT_Deinit(void)
{
    VIT_ReturnStatus_en VIT_Status; /* Function call status */
                                    // retrieve size of the different MEM tables allocated
    VIT_Status =
        VIT_GetMemoryTable(VITHandle, // Should provide VIT_Handle to retrieve the size of the different MemTabs
                           &VITMemoryTable, &VITInstParams);
    if (VIT_Status != VIT_SUCCESS)
    {
        LOG_ERR("VIT_GetMemoryTable error: %d\r\n", VIT_Status);
        return VIT_Status;
    }

    // Free the MEM tables
    for (int i = 0; i < PL_NR_MEMORY_REGIONS; i++)
    {
        if (VITMemoryTable.Region[i].Size != 0)
        {
            k_free((PL_INT8 *)pMemory[i]);
            pMemory[i] = NULL;
        }
    }

#ifdef AFE_VOICESEEKER
    AFE_VoiceSeeker_Delete(&AFE_VoiceSeekerConfig);
#endif

    return VIT_Status;
}

//  de-Interleave Multichannel signal
//   example:  A1.B1.C1.A2.B2.C2.A3.B3.C3....An.Bn.Cn   (3 Channels case : A, B, C)
//             will become
//             A1.A2.A3....An.B1.B2.B3....Bn.C1.C2.C3....Cn

// Simple helper function for de-interleaving Multichannel stream
// The caller function shall ensure that all arguments are correct.
// In place processing not supported
void DeInterleave(const PL_INT16 *pDataInput, PL_INT16 *pDataOutput, PL_UINT16 FrameSize, PL_UINT16 ChannelNumber)
{

    for (PL_UINT16 ichan = 0; ichan < ChannelNumber; ichan++)
    {
        for (PL_UINT16 i = 0; i < FrameSize; i++)
        {
            pDataOutput[i+(ichan*FrameSize)] = pDataInput[(i*ChannelNumber)+ichan];
        }
    }
    return;
}

/**
 * @brief DMIC reading thread function
 * 
 * This thread continuously reads audio data from the DMIC
 */
static void dmic_thread_fn(void *arg1, void *arg2, void *arg3)
{
    const struct device *dmic_dev = (const struct device *)arg1;
    int ret;
    
    LOG_INF("DMIC thread started");
    
    while (dmic_running) {
        void *buffer;
        uint32_t size;
        
        /* Read audio data from DMIC */
        ret = dmic_read(dmic_dev, 0, &buffer, &size, READ_TIMEOUT);
        if (ret < 0) {
            LOG_ERR("DMIC read failed: %d", ret);
            //k_sleep(K_MSEC(10));  /* Small delay before retry */
            continue;
        }
        
        /* Process the audio data */
        process_audio_data(buffer, size);
        
        /* Free the buffer when done */
        k_mem_slab_free(&mem_slab, buffer);
    }
    
    LOG_INF("DMIC thread exiting");
}

/**
 * @brief Process audio data
 * 
 * This function processes the audio data received from the DMIC using VIT_Execute
 */
static void process_audio_data(uint8_t *audio_data, size_t size)
{
	VIT_Execute(NULL, audio_data, size);
}

/**
 * @brief Start DMIC processing
 * 
 * Configures and starts the DMIC, then creates a thread for continuous reading
 */
static int start_dmic_processing(const struct device *dmic_dev)
{
    int ret;
    
    /* Configure DMIC */
    struct pcm_stream_cfg stream = {
        .pcm_rate = SAMPLE_RATE,
        .pcm_width = SAMPLE_BIT_WIDTH,
        .mem_slab  = &mem_slab,
        .block_size = 3840,
    };
    
    struct dmic_cfg cfg = {
        .io = {
            .min_pdm_clk_freq = 2400000,
            .max_pdm_clk_freq = 4800000,
            .min_pdm_clk_dc   = 48,
            .max_pdm_clk_dc   = 52,
        },
        .streams = &stream,
        .channel = {
            .req_num_streams = 1,
            .req_num_chan = 2, //DEMO_CHANNEL_NUM,
            .req_chan_map_lo = dmic_build_channel_map(0, 0, PDM_CHAN_LEFT) | dmic_build_channel_map(1, 0, PDM_CHAN_RIGHT),
        },
    };
    
    /* Set PCM rate and block size */
    cfg.streams[0].pcm_rate = SAMPLE_RATE;
    cfg.streams[0].block_size = BLOCK_SIZE;
    
    LOG_INF("Configuring DMIC: rate=%u Hz, width=%u bits, block_size=%u bytes",
            cfg.streams[0].pcm_rate, cfg.streams[0].pcm_width, cfg.streams[0].block_size);
    
    /* Configure the DMIC driver */
    ret = dmic_configure(dmic_dev, &cfg);
    if (ret < 0) {
        LOG_ERR("Failed to configure DMIC: %d", ret);
        return ret;
    }
    
    /* Start the DMIC */
    ret = dmic_trigger(dmic_dev, DMIC_TRIGGER_START);
    if (ret < 0) {
        LOG_ERR("Failed to start DMIC: %d", ret);
        return ret;
    }
    
    /* Set thread control flag */
    dmic_running = true;
    
    /* Create and start DMIC reading thread */
    k_thread_create(&dmic_thread, dmic_thread_stack, DMIC_THREAD_STACK_SIZE,
                    dmic_thread_fn, (void *)dmic_dev, NULL, NULL,
                    DMIC_THREAD_PRIORITY, 0, K_NO_WAIT);
    
    k_thread_name_set(&dmic_thread, "dmic_thread");
    
    LOG_INF("DMIC processing started");
    return 0;
}



/**
 * @brief Main function
 */
int main(void)
{
    const struct device *const dmic_dev = DEVICE_DT_GET(DT_NODELABEL(dmic0));
    int ret;
	VIT_ReturnStatus_en VIT_Status = VIT_SUCCESS;
    
    LOG_INF("VIT TEST");

    /*
    RGB LED
    */
    ret = gpio_pin_configure_dt(&led1, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 0;
	}
    ret = gpio_pin_configure_dt(&led2, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 0;
	}
    ret = gpio_pin_configure_dt(&led3, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 0;
	}

	VIT_Status = VIT_Initialize(NULL);
    if (VIT_Status != VIT_SUCCESS)
    {
        LOG_ERR("[VIT] Initialize error: %d\r\n", VIT_Status);
    }
    
    /* Check if DMIC device is ready */
    if (!device_is_ready(dmic_dev)) {
        LOG_ERR("%s is not ready", dmic_dev->name);
        return -1;
    }
    
    /* Start DMIC processing */
    ret = start_dmic_processing(dmic_dev);
    if (ret < 0) {
        return -1;
    }
    
    /* Main application loop */
    LOG_INF("Application running...");
    
    while (1) {
        k_sleep(K_SECONDS(15));
    }
    
    /* This point is never reached */
    return 0;
}

VIT_Initialize_T VIT_Initialize_func = VIT_Initialize;
VIT_Execute_T VIT_Execute_func       = VIT_Execute;
VIT_Deinit_T VIT_Deinit_func         = VIT_Deinit;

void set_cmd_id_value(uint16_t val)
{
	cmd_id = val;
}

uint16_t get_cmd_id_value(void)
{
	return cmd_id;
}

void ActionFromCommand (VIT_VoiceCommand_st VoiceCommand)
{
    switch (VoiceCommand.Id)
    {
    case UNKNOWN_CMD:
        printk("\r\nNo Command Detected, check the supported commands\r\n");
        break;
    case HI_CMD:
        printk("\r\nHello World!\r\n");
        break;    
    case HELLO_CMD:
        printk("\r\nHello There!\r\n");
        break;    
    case GOODBYE_CMD:
        printk("\r\nGoodbye!!!\r\n");
        break;    
    case BLUE_LIGHT:
        gpio_pin_set_dt(&led2,0);
        gpio_pin_set_dt(&led1,0);
        gpio_pin_set_dt(&led3,1);
        break;    
    case RED_LIGHT:
        gpio_pin_set_dt(&led1,0);
        gpio_pin_set_dt(&led3,0);
        gpio_pin_set_dt(&led2,1);
        break;    
    case GREEN_LIGHT:
        gpio_pin_set_dt(&led2,0);
        gpio_pin_set_dt(&led3,0);
        gpio_pin_set_dt(&led1,1);
        break;    
    case WHITE_LIGHT:
        gpio_pin_set_dt(&led1,1);
        gpio_pin_set_dt(&led2,1);
        gpio_pin_set_dt(&led3,1);
        break;    
    case TELL_ME_SMTNG:
        printk("\r\nS O M E T H I N G\r\n");
        break;    
    case LIGHT_OFF:
        gpio_pin_set_dt(&led1,0);
        gpio_pin_set_dt(&led2,0);
        gpio_pin_set_dt(&led3,0);
        break;    
    case RANDOM_NUMBER:
        uint32_t rnd = sys_rand32_get();
        uint32_t value = rnd % 101; // RNG from 0 - 100
        printk(" %d\n", value);
        break;    
    
    default:
        printk("No Command Detected, check the supported commands\r\n");
        break;
    }
}