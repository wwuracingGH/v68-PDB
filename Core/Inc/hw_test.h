/**********************************************************************************
 * hw_test.h
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Updated: 11/29/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      Bench bring-up harness. Only built with `make HW_TEST=1`, see HW_TEST.md.
 *      Commands on CAN 0x3F0 (either bus) or the hwt_dbg mailbox (debugger),
 *      replies and a 500 ms heartbeat on 0x3F1.
 **********************************************************************************/
#ifndef HW_TEST_H
#define HW_TEST_H

#ifdef HW_TEST
#include <stdint.h>
#include "can.h"

#define HWT_CANID_CMD       0x3F0U  /* bench PC -> PDB, accepted on either bus */
#define HWT_CANID_REPLY     0x3F1U  /* PDB -> bench PC, on the bus the command came in on */

#define HW_TEST_TASK_PRIO   2
#define HW_TEST_TASK_STACK  512U    /* words */

void hw_test_init(void);                        /* before vTaskStartScheduler() */
void hw_test_can_rx(const CAN_Message_t *msg);  /* from Shared_processCAN */
void HW_Test_Task(void *params);
#endif

#endif
