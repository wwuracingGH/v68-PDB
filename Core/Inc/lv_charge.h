/**********************************************************************************
 * lv_charge.h
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 12/13/29/26
 *
 * Version: 0.1 v68
 *
 * Function:
 **********************************************************************************/
#ifndef LV_CHARGE_H
#define LV_CHARGE_H

#define LV_CHARGE_PRIO      6U

typedef enum {
    idle,
    init,
    charging
} Charge_State_t;

void lv_charge_init(void);
void lv_charge_on(void);
void lv_charge_off(void);
void LV_Charge_Task(void *params);
void switch_lv_charge_state(Charge_State_t next_state);
void LV_Charge_Settle_Task(void *params);

extern volatile Charge_State_t lv_charge_state;


#endif
