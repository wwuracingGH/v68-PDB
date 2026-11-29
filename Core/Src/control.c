/**********************************************************************************
 * control.c
 * 
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/23/26
 * 
 * Version: 0.1 v68
 * 
 * Function:
 **********************************************************************************/
#include <stdint.h>
#include <string.h>     /* memcpy, memcmp */
#include "stm32h5xx.h"
#include "sys_params.h"
#include "main.h"
#include "flash.h"
#include "canDefinitions.h"

#include "config.h"
#include "delay.h"

#include "lv_charge.h"
#include "pwm.h"
#include "shutdown_log.h"
#include "channel_control.h"
#include "control.h"
#include "can.h"
#include "adc_dma.h"

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "queue.h"
#include "semphr.h"
 
void PDB_state_change(PDB_OP_STATE_t next_state, uint16_t new_shutdown) {
    taskENTER_CRITICAL();
    if (new_shutdown != NULL_SHUTDOWN) {
        PDB_state.shutdown_state = new_shutdown;
    }
    taskEXIT_CRITICAL();
}
/**********************************************************************************
 * Shared_processCAN
 * 
 * Function:
 **********************************************************************************/
void Shared_processCAN(CAN_Message_t *msg) {
    switch (msg->id) {
    case PDB_CANID_PARAM_CHANGE: {
        PDB_ParamSet ps;
        memcpy(&ps, msg->data, sizeof ps);
        /* TODO: settings_set(ps.id, ps.setValue, ps.write); */
        break;
    }
    case PDB_CANID_PARAM_REQUEST: {
        PDB_ParamReq rq;
        memcpy(&rq, msg->data, sizeof rq);
        PDB_ParamReveal rv = { .id = rq.id };
        uint32_t val;
        if (settings_get(rq.id, &val) != 0) {
            break;                          /* unknown ID: no reply */
        }
        rv.setValue = val;                  /* via a local: setValue is in a packed struct */

        CAN_sendmessage(msg->bus_id == CAN1_BUS ? FDCAN1 : FDCAN2, /* selects bus */
                        PDB_CANID_PARAM_REVEAL, sizeof rv, (uint8_t *)&rv);
        break;
    }
    default:
        break;      /* garbage */
    }
}

/********************************** FreeRTOS Tasks ********************************/

/**********************************************************************************
 * PDB_CTRL_Task
 *
 * Function:
 *      PDB state machine. Placeholder: highest priority task (PDB_CTRL_TASK_PRIO),
 *      so it must block every loop or nothing below it ever runs.
 **********************************************************************************/
void PDB_CTRL_Task(void *params) {
    (void)params;

    for (;;) {
        /* TODO: state machine */
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}


// void Shared_processCAN(CAN_Message_t* msg) {
//     uint32_t tick = GetTick();
//     if (msg->bus_id == CAN1_BUS) 
//         car_state.last_can_timestamp1 = tick; 
//     if (msg->bus_id == CAN2_BUS)
//         car_state.last_can_timestamp2 = tick; 

//     switch (msg->id) {
//         case MC_CANID_HIGHSPEEDMESSAGE:
//             memcpy_32((uint32_t*)&car_state.mc_hsmsg, msg->data, 2);
//             car_state.mc_hsmsg_timestamp = tick;
//             break;
//         case DL_CANID_ACCEL:
//             memcpy_32((uint32_t*)&car_state.dl_accel, msg->data, 2);
//             car_state.dl_accel_timestamp = tick;
//             break;
//         case DL_CANID_WHEELSPEED:
//             memcpy_32((uint32_t*)&car_state.dl_wheelspeed, msg->data, 2);
//             car_state.dl_wheelspeed_timestamp = tick;
//             break;
//         case MC_CANID_FAULTCODES:
//             memcpy_32((uint32_t*)&car_state.mc_faults, msg->data, 2);
//             car_state.mc_faults_timestamp = tick;
//             break;
//         case MC_CANID_VOLTAGEINFO:
//             memcpy_32((uint32_t*)&car_state.mc_vinfo, msg->data, 2);
//             car_state.mc_vinfo_timestamp = tick;
//             break;
//         case MC_CANID_INTERNALSTATES:
//             memcpy_32((uint32_t*)&car_state.mc_istates, msg->data, 2);
//             car_state.mc_istates_timestamp = tick;
//             break;
//         /* TODO: Reprogram/Reveal */
//         case VCU_CANID_PARAM_CHANGE:
//         	VCU_ParamSet* ps = (VCU_ParamSet*)msg->data;
//         	FLASH_storeVal(ps->id, ps->setValue, ps->write);
//         	apps_mult = CTRL_getADCMultiplers(&car_params->adc_bounds);
//         	break;
//         case VCU_CANID_PARAM_REQUEST:
//         	VCU_ParamReq* rq = (VCU_ParamReq*)msg->data;
//         	VCU_ParamReveal rv = { FLASH_getVal(rq->id), rq->id };
//         	CAN_sendmessage(msg->bus_id ? DATA_CAN : CTRL_CAN, VCU_CANID_PARAM_REVEAL, 6, (uint8_t*)&rv);
//             break;
//         default:
//             break;
//     }

