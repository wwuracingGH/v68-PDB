/**********************************************************************************
 * control.h
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/23/26
 *
 * Version: 0.1 v68
 * 
 * Function:
 *      System control and state.
 **********************************************************************************/
#ifndef CONTROL_H
#define CONTROL_H

#include <stdint.h>
#include "shutdown_log.h"
typedef enum {
    PDB_STATE_IDLE,
    PDB_STATE_INIT,
    PDB_STATE_STARTUP,
    PDB_STATE_RUNNING,
    PDB_STATE_CHARGING,
    PDB_STATE_CH_SHUTDOWN
} PDB_OP_STATE_t;

typedef struct {
    PDB_OP_STATE_t op_state;
    uint16_t shutdown_state;
    
} PDB_STATE_t;

extern PDB_STATE_t PDB_state;

#endif