/**********************************************************************************
 * sys_params
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 12/2/26
 *
 * Version: 0.1 v68
 * 
 * Function:
 *      System-wide channel list and interrupt priorities
 **********************************************************************************/
#ifndef SYS_PARAMS_H
#define SYS_PARAMS_H

#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/******************************** Channels ******************************************/

/* Every measured PDB channel, used as the index for per-channel settings
 * (e.g. pdb_settings.cur_limit.transients[]).
 * LV charge voltage is not in this list: it is on ADC2 and handled by lv_charge.c */
typedef enum {
    PDB_CH1      = 0,
    PDB_CH2      = 1,
    PDB_CH3      = 2,
    PDB_CH4      = 3,
    PDB_CH5      = 4,
    PDB_CH6      = 5,
    PDB_CH7      = 6,
    PDB_CH8      = 7,
    PDB_BUS_CUR  = 8,
    PDB_BUS_VOLT = 9,
    PDB_NUM_CHANNELS            /* count (10), keep last */
} PDB_Channel_t;
/***************************** Channel Tuners ******************************************/
/* Tuners: shunt/gain tolerance correction */
#define LV_CHARGE_DIV_TUNER       	0.06f    	/* Div + offset */
#define BUS_VDIV_TUNER				0.07f		/* Div + offset */
#define INA240_TUNER_CH7       	 	1.000f
#define INA240_TUNER_CH8        		0.950f
#define INA240_TUNER_BUS        		0.94f

/******************************** ADC **************************************************/
#define ADC_QUANT4          4U
#define ADC_VREF_MV         3300UL
#define ADC_FULL_SCALE      4095UL
/* Macro for general ADC counts */
#define ADC_MV_TO_COUNTS(mv)  (((mv) * ADC_FULL_SCALE) / (ADC_VREF_MV))
#define ADC_MV_PER_COUNT      ((float)ADC_VREF_MV / (float)ADC_FULL_SCALE)     /* 0.8059 mV */

/******************************** Current / voltage sense (Rev A schematic) ************
 * Every ADC input also has a 1k / 1uF RC (~159 Hz) on the MCU sheet, no DC effect.
 *
 * CH1-CH6: LM74910 IMON current into R_IMON. VIMON = k * R_IMON * I_LOAD, k from the
 * schematic notes (0.3794 V/A @ 4.3k, 0.8824 V/A @ 10k, 5 mOhm shunt, 51 Ohm R_SET). */

#define IMON_V_PER_A_PER_OHM    (0.3794f / 4300.0f)
#define R_IMON_CH1_OHM          10000.0f
#define R_IMON_CH2_6_OHM        4300.0f
#define EFUSE_MA_PER_COUNT(r)   (ADC_MV_PER_COUNT / (IMON_V_PER_A_PER_OHM * (r)))

/* CH7 (fans), CH8 (pump), BUS_CUR: INA240A3 (gain 100) on a 500 uOhm shunt = 50 mV/A,
 * 16.1 mA/count.
 *   CH7/CH8: VS = 5V, REF1/REF2 grounded -> 0 A = 0 V, unidirectional, 66 A full scale
 *   BUS:     VS = 3V3 (same rail as VREF+), REF1 = VS, REF2 = GND -> 0 A = VS/2,
 *            bidirectional +-33 A, zero is exactly half scale (ratiometric) */

#define INA240_GAIN             100.0f
#define R_SENSE_INA_OHM         0.0005f
#define INA240_MA_PER_COUNT(tuner) ((tuner) * ADC_MV_PER_COUNT / (INA240_GAIN * R_SENSE_INA_OHM))
#define INA240_BUS_REF_COUNTS   ((float)ADC_FULL_SCALE / 2.0f)
#define BUS_MA_TO_COUNTS(mA)  (INA240_BUS_REF_COUNTS + (mA) / INA240_MA_PER_COUNT(INA240_TUNER_BUS))


/* BUS_VOLT: R5 6.5k over R7 1k (divide by 7.5) -> 6.04 mV/count, 24.75 V full scale */
/* Note: due to the resistor tolerances DIV must be calculated by observing ADC outputs */
#define BUS_VDIV                7.5f + BUS_VDIV_TUNER
#define BUS_MV_PER_COUNT        (ADC_MV_PER_COUNT * BUS_VDIV)

/******************************** DAC (DAC53608) ******************************************/
/* DAC53608 outputs. CH1-CH6 use the same index as PDB_Channel_t (PDB_CH1 = 0 ...) */
typedef enum {
    PDB_DAC_12VOUT,         /* VOUTA */
    PDB_DAC_5AVOUT,         /* VOUTB */
    PDB_DAC_CH1,            /* VOUTC */
    PDB_DAC_CH2,             /* VOUTD */
    PDB_DAC_CH3,             /* VOUTE */
    PDB_DAC_CH4,             /* VOUTF */
    PDB_DAC_CH5,             /* VOUTH, Rev A swap */
    PDB_DAC_CH6             /* VOUTG, Rev A swap */

} PDB_DAC_t;

#define DAC_NUM_CH          8U
#define DAC_VREF_MV         3300UL
#define DAC_FULL_SCALE      1024
#define DAC_VREF_V          3.3f

/* LM74910 ILIM network, CH1-CH6 (NOT the 12V/5V rails: those DAC outputs drive TPS25921 ILIM).
 * I_trip = 9.83*R_SET/R_SENSE * (1.22/R_ILIM + (1.22 - V_DAC)/R_DAC)
 * With 33k/56k: I_trip = 5.891 - 1.7905*V_DAC  ->  code 0 = 5.89 A, ~5.77 mA per code,
 * zero crossing at ~code 1021 (not a guaranteed off state, use EN) */
#define ILIM_VREF_V         1.22f
#define CS_GAIN             9.83f
#define R_SENSE_OHM         0.005f
#define R_ILIM_OHM          33000.0f
#define R_DAC_OHM           56000.0f
#define R_SET_OHM           51.0f
#define CUR_MA_TO_DAC_COUNTS(mA) ((DAC_FULL_SCALE / DAC_VREF_V)         \
                                * (ILIM_VREF_V + R_DAC_OHM              \
                                * (ILIM_VREF_V / R_ILIM_OHM             \
                                - (0.001f * (mA) * R_SENSE_OHM)         \
                                / (CS_GAIN * R_SET_OHM))))

/****************************** LV Charge *********************************************/
extern TaskHandle_t lv_charge_task_handle;

#define LV_CHARGE_DIV				7.5f + LV_CHARGE_DIV_TUNER
/* Macro for LV mv */
#define LV_MV_TO_COUNTS(mv)  (((mv) * ADC_FULL_SCALE) /  ((LV_CHARGE_DIV) * ADC_VREF_MV))
/******************************* Lamp Check Duration ************************************/
#define LAMP_CHECK_DURATION_MS 3000U

/**************************** Function PRIO *********************************************/
/* Located in each .c for modularity */

/**************************** Task PRIO *************************************************/
/*tskIDLE_PRIORITY*/
#define CAN1_RX_TASK_PRIORITY       3
#define CAN2_RX_TASK_PRIORITY       2
#define LV_CHARGE_TASK_PRIO         7
#define SHUTDOWN_LOG_TASK_PRIO      6
#define CURRENT_LOG_TASK_PRIO       4
#define PDB_CTRL_TASK_PRIO          8
#define FLASH_SAVE_TASK_PRIO        1
#define SLOW_TASK_PRIO              1
#define FAN_SWEEP_TASK_PRIO         1
#define FAN_SWEEP_PERIOD_MS         10000U  /* full up+down cycle */

/* Words, not bytes! */
#define CAN_RX_TASK_STACK           512U
#define LV_CHARGE_TASK_STACK        256U
#define SHUTDOWN_LOG_TASK_STACK     512U
#define CURRENT_LOG_TASK_STACK      512U
#define PDB_CTRL_TASK_STACK         512U
#define FLASH_SAVE_TASK_STACK       512U
#define FAN_SWEEP_TASK_STACK        128U

#endif
