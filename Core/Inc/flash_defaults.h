/**********************************************************************************
 * flash_defaults.h
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Uptdated: 11/6/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      Holds the default values of PDB settings.
 * TODO: Configure default values.
 **********************************************************************************/
#ifndef FLASH_DEFAULTS_H
#define FLASH_DEFAULTS_H

#define DEFAULT_LIMIT_CODE          762U /****************** TODO:NEEDEDEED FIX */
#define test_lim  762U
//CH_CFG_DELAY_NONE

/********************** Channel Defaults ****************************************/
/* LIMIT: DAC code, 0 = highest limit (~2.8 A), 1023 = lowest (~64 mA) (BE CAREFUL)
 *        CH1-CH6 only, CH7/CH8/charge have no DAC
 * DELAY: ms after PDB_STARTUP begins, CH_CFG_DELAY_NONE = startup never turns it on
 * CTRL:  1 = can be switched on/off      LOG:  1 = logged
 * LAMP:  1 = lamp check runs when startup turns this channel on
 * TODO: real per-channel limits and lamp checks */
#define DEFAULT_CH1_LIMIT           DEFAULT_LIMIT_CODE
#define DEFAULT_CH1_DELAY           0U
#define DEFAULT_CH1_CTRL            1U
#define DEFAULT_CH1_LOG             1U
#define DEFAULT_CH1_LAMP            1U

#define DEFAULT_CH2_LIMIT           DEFAULT_LIMIT_CODE
#define DEFAULT_CH2_DELAY           100U
#define DEFAULT_CH2_CTRL            1U
#define DEFAULT_CH2_LOG             1U
#define DEFAULT_CH2_LAMP            0U

#define DEFAULT_CH3_LIMIT           DEFAULT_LIMIT_CODE
#define DEFAULT_CH3_DELAY           200U
#define DEFAULT_CH3_CTRL            1U
#define DEFAULT_CH3_LOG             1U
#define DEFAULT_CH3_LAMP            0U

#define DEFAULT_CH4_LIMIT           DEFAULT_LIMIT_CODE
#define DEFAULT_CH4_DELAY           450U
#define DEFAULT_CH4_CTRL            1U
#define DEFAULT_CH4_LOG             1U
#define DEFAULT_CH4_LAMP            0U

#define DEFAULT_CH5_LIMIT           362U
#define DEFAULT_CH5_DELAY           700U
#define DEFAULT_CH5_CTRL            1U
#define DEFAULT_CH5_LOG             1U
#define DEFAULT_CH5_LAMP            0U

/* Shutdown circuit */
#define DEFAULT_CH6_LIMIT           DEFAULT_LIMIT_CODE
#define DEFAULT_CH6_DELAY           0U
#define DEFAULT_CH6_CTRL            1U
#define DEFAULT_CH6_LOG             1U
#define DEFAULT_CH6_LAMP            0U

/* Fans, no DAC */
#define DEFAULT_CH7_DELAY           0U
#define DEFAULT_CH7_CTRL            1U
#define DEFAULT_CH7_LOG             1U
#define DEFAULT_CH7_LAMP            0U

/* Pump, no DAC */
#define DEFAULT_CH8_DELAY           5000U
#define DEFAULT_CH8_CTRL            1U
#define DEFAULT_CH8_LOG             1U
#define DEFAULT_CH8_LAMP            0U

/* LV charge path, lv_charge.c owns it: only CTRL and LOG are params */
#define DEFAULT_CHARGE_CTRL         0U
#define DEFAULT_CHARGE_LOG          0U

/************************ Rail Current Limit Defaults *****************************/
/* CH0 rail limits in mA, 386-1544 mA*/
#define DEFAULT_12V_LIMIT           RAIL_MA_TO_DAC_COUNTS(1000.0f, RAIL_TUNER_12V)  /* 984 */
#define DEFAULT_5V_LIMIT            RAIL_MA_TO_DAC_COUNTS(1000.0f, RAIL_TUNER_5V)   /* 542 */

/************************ Default LV_Thresholds ***********************************/
/* LV charge window 14.0-14.6 V, in ADC2 counts */


#define DEFAULT_LV_THRESH_HIGH      LV_MV_TO_COUNTS(14600UL)            /* 3623 */
#define DEFAULT_LV_THRESH_LOW       LV_MV_TO_COUNTS(14000UL)            /* 3474 */

#define DEFAULT_BUS_CUR_CHARGE_LIMIT_LOW	BUS_MA_TO_COUNTS(-100) /* Nominal 0 */
#define DEFAULT_BUS_CUR_CHARGE_LIMIT_HIGH	BUS_MA_TO_COUNTS(-2500) /*-2A*/

#define DEFAULT_FAN_PWM_FREQ        500U
#define DEFAULT_FAN_PWM             75U
#define DEFAULT_PUMP_PWM            100U

#define DEFAULT_ADC_SAMPLE_US       100U
#define DEFAULT_ADC_OVERSAMPLE      16U
#define DEFAULT_ADC_PRESCALER       4U

#endif
