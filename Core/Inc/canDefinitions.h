#pragma once
#include <stdint.h>

/*
 * DEFINITIONS for motor controller usage as defined in this pdf:
 * https://www.cascadiamotion.com/_files/ugd/b5e2cb_e731a297509a4b2786cea7ef36199b7f.pdf
 * 
 * also for the rest of the car now.
 */ 

#define MC_CANSTRUCT typedef struct __attribute__((packed, scalar_storage_order("little-endian")))
#define VCU_CANSTRUCT MC_CANSTRUCT
#define DASH_CANSTRUCT MC_CANSTRUCT
#define BMS_CANSTRUCT MC_CANSTRUCT
#define DL_CANSTRUCT MC_CANSTRUCT
#define PDB_CANSTRUCT MC_CANSTRUCT

typedef int16_t     MC_Temperature;
typedef int16_t     MC_LowVoltage;
typedef int16_t     MC_Torque;
typedef int16_t     MC_HighVoltage;
typedef int16_t     MC_Current;
typedef int16_t     MC_Angle;
typedef int16_t     MC_AngularVelocity;
typedef uint8_t     MC_Boolean;
typedef int16_t     MC_Frequency;
typedef int16_t     MC_Time16;
typedef int32_t     MC_Time32;
typedef int16_t     MC_Flux;
typedef uint16_t    MC_ProportionalGain;
typedef uint16_t    MC_IntegralGain;
typedef uint16_t    MC_DerivativeGain;
typedef uint16_t    MC_LowPassFilterGain;
typedef uint16_t    MC_Pressure;
typedef int16_t     MC_Int;
typedef uint16_t    MC_UnsignedInt;
typedef uint8_t     MC_Byte;

#define DL_CANID_WHEELSPEED                0x001
#define DL_CANID_ACCEL                     0x002

#define DL_CANID_DASH_COMMAND              0x010
#define DL_CANID_DASH_BATTMODE             0x011

#define VCU_CANID_APPS_RAW                 0x101
#define VCU_CANID_BPS_RAW              	   0x102
#define VCU_CANID_CTRL_VEC                 0x103
#define VCU_CANID_VCU_STATE            	   0x104
#define VCU_CANID_PARAM_REVEAL             0x105
#define VCU_CANID_PARAM_CHANGE             0x106
#define VCU_CANID_PARAM_REQUEST            0x107

/* PDB, matches definitions/v68dbcnomultiplex.dbc (PD_*) */
#define PDB_CANID_STATUS                   0x300    /* PD_Status */
#define PDB_CANID_LOW_CHANNELS             0x301    /* PD_LowChannels */
#define PDB_CANID_HIGH_CHANNELS            0x302    /* PD_HighChannels */
#define PDB_CANID_CONTROL                  0x303    /* PD_ControlOrWhatever */
#define PDB_CANID_PWM                      0x304    /* PD_PWM */
#define PDB_CANID_SHUTDOWN_TAP_LOG         0x308    /* PD_ShutdownTap_Log */
#define PDB_CANID_PARAM_REVEAL             0x310    /* PD_Param_Reveal */
#define PDB_CANID_PARAM_CHANGE             0x311    /* PD_Param_Change */
#define PDB_CANID_PARAM_REQUEST            0x312    /* PD_Param_Request */

#define MC_CANID_TEMPERATURE1              0x0A0
#define MC_CANID_TEMPERATURE2              0x0A1
#define MC_CANID_TEMPERATURE3              0x0A2
#define MC_CANID_ANALOGINVOLTAGES          0x0A3
#define MC_CANID_DIGITALINPUT              0x0A4
#define MC_CANID_MOTORPOSITION             0x0A5
#define MC_CANID_CURRENTINFO               0x0A6
#define MC_CANID_VOLTAGEINFO               0x0A7
#define MC_CANID_FLUXINFO                  0x0A8
#define MC_CANID_INTERNALVOLTAGES          0x0A9          
#define MC_CANID_INTERNALSTATES            0x0AA
#define MC_CANID_FAULTCODES                0x0AB
#define MC_CANID_TORQUETIMER               0x0AC
#define MC_CANID_MIANDFLUXWEAKENINGINFO    0x0AD
#define MC_CANID_FIRMWAREINFO              0x0AE
#define MC_CANID_DIAGNOSTIC                0x0AF

#define MC_CANID_HIGHSPEEDMESSAGE          0x0B0

#define MC_CANID_COMMAND                   0x0C0
#define MC_CANID_PARAMCOM                  0x0C1
#define MC_CANID_PARAMREQ                  0x0C2

#define MC_PFAULT_POST_DESATURATION_Pos     0x00
#define MC_PFAULT_POST_OVERCURRENT_Pos      0x01
#define MC_PFAULT_ACCELERATOR_SHORT_Pos     0x02
#define MC_PFAULT_ACCELERATOR_OPEN_Pos      0x03
#define MC_PFAULT_CURRENT_SENSOR_LOW_Pos    0x04
#define MC_PFAULT_CURRENT_SENSOR_HIGH_Pos   0x05
#define MC_PFAULT_MODULE_TEMP_LOW_Pos       0x06
#define MC_PFAULT_MODULE_TEMP_HIGH_Pos      0x07

#define MC_PFAULT_PCB_TEMP_LOW_Pos          0x08
#define MC_PFAULT_PCB_TEMP_HIGH_Pos         0x09
#define MC_PFAULT_DRIVER_TEMP_LOW_Pos       0x0A
#define MC_PFAULT_DRIVER_TEMP_HIGH_Pos      0x0B
#define MC_PFAULT_5V_SENSE_LOW_Pos          0x0C
#define MC_PFAULT_5V_SENSE_HIGH_Pos         0x0D
#define MC_PFAULT_12V_SENSE_LOW_Pos         0x0E
#define MC_PFAULT_12V_SENSE_HIGH_Pos        0x0F

#define MC_PFAULT_2V5_SENSE_LOW_Pos         0x10
#define MC_PFAULT_2V5_SENSE_HIGH_Pos        0x11
#define MC_PFAULT_1V5_SENSE_LOW_Pos         0x12
#define MC_PFAULT_1V5_SENSE_HIGH_Pos        0x13
#define MC_PFAULT_DC_BUS_VOLT_HIGH_Pos      0x14
#define MC_PFAULT_DC_BUS_VOLT_LOW_Pos       0x15
#define MC_PFAULT_PRECHARGE_TIMEOUT_Pos     0x16
#define MC_PFAULT_PRECHARGE_FAILURE_Pos     0x17

#define MC_PFAULT_EEPROM_CHECKSUM_Pos       0x18
#define MC_PFAULT_EEPROM_OUT_OF_RANGE_Pos   0x19
#define MC_PFAULT_EEPROM_UPDATE_REQ_Pos     0x1A
#define MC_PFAULT_OVERVOLT_DURING_INIT_Pos  0x1B
#define MC_PFAULT_BRAKE_SHORTED_Pos         0x1E
#define MC_PFAULT_BRAKE_OPEN_Pos            0x1F   

#define MC_PFAULT_POST_DESATURATION         (1ULL << MC_PFAULT_POST_DESATURATION_Pos)
#define MC_PFAULT_POST_OVERCURRENT          (1ULL << MC_PFAULT_POST_OVERCURRENT_Pos)
#define MC_PFAULT_ACCELERATOR_SHORT         (1ULL << MC_PFAULT_ACCELERATOR_SHORT_Pos)
#define MC_PFAULT_ACCELERATOR_OPEN          (1ULL << MC_PFAULT_ACCELERATOR_OPEN_Pos)
#define MC_PFAULT_CURRENT_SENSOR_LOW        (1ULL << MC_PFAULT_CURRENT_SENSOR_LOW_Pos)
#define MC_PFAULT_CURRENT_SENSOR_HIGH       (1ULL << MC_PFAULT_CURRENT_SENSOR_HIGH_Pos)
#define MC_PFAULT_MODULE_TEMP_LOW           (1ULL << MC_PFAULT_MODULE_TEMP_LOW_Pos)
#define MC_PFAULT_MODULE_TEMP_HIGH          (1ULL << MC_PFAULT_MODULE_TEMP_HIGH_Pos)

#define MC_PFAULT_PCB_TEMP_LOW              (1ULL << MC_PFAULT_PCB_TEMP_LOW_Pos)
#define MC_PFAULT_PCB_TEMP_HIGH             (1ULL << MC_PFAULT_PCB_TEMP_HIGH_Pos)
#define MC_PFAULT_DRIVER_TEMP_LOW           (1ULL << MC_PFAULT_DRIVER_TEMP_LOW_Pos)
#define MC_PFAULT_DRIVER_TEMP_HIGH          (1ULL << MC_PFAULT_DRIVER_TEMP_HIGH_Pos)
#define MC_PFAULT_5V_SENSE_LOW              (1ULL << MC_PFAULT_5V_SENSE_LOW_Pos)
#define MC_PFAULT_5V_SENSE_HIGH             (1ULL << MC_PFAULT_5V_SENSE_HIGH_Pos)
#define MC_PFAULT_12V_SENSE_LOW             (1ULL << MC_PFAULT_12V_SENSE_LOW_Pos)
#define MC_PFAULT_12V_SENSE_HIGH            (1ULL << MC_PFAULT_12V_SENSE_HIGH_Pos)

#define MC_PFAULT_2V5_SENSE_LOW             (1ULL << MC_PFAULT_2V5_SENSE_LOW_Pos)
#define MC_PFAULT_2V5_SENSE_HIGH            (1ULL << MC_PFAULT_2V5_SENSE_HIGH_Pos)
#define MC_PFAULT_1V5_SENSE_LOW             (1ULL << MC_PFAULT_1V5_SENSE_LOW_Pos)
#define MC_PFAULT_1V5_SENSE_HIGH            (1ULL << MC_PFAULT_1V5_SENSE_HIGH_Pos)
#define MC_PFAULT_DC_BUS_VOLT_LOW           (1ULL << MC_PFAULT_DC_BUS_VOLT_LOW_Pos)
#define MC_PFAULT_DC_BUS_VOLT_HIGH          (1ULL << MC_PFAULT_DC_BUS_VOLT_HIGH_Pos)
#define MC_PFAULT_PRECHARGE_TIMEOUT         (1ULL << MC_PFAULT_PRECHARGE_TIMEOUT_Pos)
#define MC_PFAULT_PRECHARGE_FAILURE         (1ULL << MC_PFAULT_PRECHARGE_FAILURE_Pos)

#define MC_PFAULT_EEPROM_CHECKSUM           (1ULL << MC_PFAULT_EEPROM_CHECKSUM_Pos)
#define MC_PFAULT_EEPROM_OUT_OF_RANGE       (1ULL << MC_PFAULT_EEPROM_OUT_OF_RANGE_Pos)
#define MC_PFAULT_EEPROM_UPDATE_REQ         (1ULL << MC_PFAULT_EEPROM_UPDATE_REQ_Pos)
#define MC_PFAULT_OVERVOLT_DURING_INIT      (1ULL << MC_PFAULT_OVERVOLT_DURING_INIT_Pos)
#define MC_PFAULT_BRAKE_SHORTED             (1ULL << MC_PFAULT_BRAKE_SHORTED_Pos)
#define MC_PFAULT_BRAKE_OPEN                (1ULL << MC_PFAULT_BRAKE_OPEN_Pos)   

#define MC_RFAULT_OVERSPEED_Pos             0x20
#define MC_RFAULT_OVERCURRENT_Pos           0x21
#define MC_RFAULT_OVERVOLTAGE_Pos           0x22
#define MC_RFAULT_OVERTEMP_Pos              0x23
#define MC_RFAULT_ACCELERATOR_SHORTED_Pos   0x24      
#define MC_RFAULT_ACCELERATOR_OPEN_Pos      0x25
#define MC_RFAULT_DIRECTION_COMMAND_Pos     0x26
#define MC_RFAULT_INV_RESPONSE_TIMEOUT_Pos  0x27

#define MC_RFAULT_GATE_DESATURATION_Pos     0x28
#define MC_RFAULT_HARDWARE_OVERCURRENT_Pos  0x29
#define MC_RFAULT_HARDWARE_UNDERVOLTAGE_Pos 0x2A
#define MC_RFAULT_CAN_COMMAND_LOST_Pos      0x2B
#define MC_RFAULT_MOTOR_OVERTEMP_Pos        0x2C

#define MC_RFAULT_BRAKE_SHORT_Pos           0x30
#define MC_RFAULT_BRAKE_OPEN_Pos            0x31
#define MC_RFAULT_MODULEA_OVERTEMP_Pos      0x32
#define MC_RFAULT_MODULEB_OVERTEMP_Pos      0x33
#define MC_RFAULT_MODULEC_OVERTEMP_Pos      0x34
#define MC_RFAULT_PCB_OVERTEMP_Pos          0x35
#define MC_RFAULT_GATEDRIVER_1_OVERTEMP_Pos 0x36
#define MC_RFAULT_GATEDRIVER_2_OVERTEMP_Pos 0x37

#define MC_RFAULT_GATEDRIVER_3_OVERTEMP_Pos 0x38
#define MC_RFAULT_CURRENT_SENSOR_FAULT_Pos  0x39
#define MC_RFAULT_RESOLVER_DISCONNECTED_Pos 0x3E

#define MC_RFAULT_OVERSPEED                 (1ULL << MC_RFAULT_OVERSPEED_Pos)
#define MC_RFAULT_OVERCURRENT               (1ULL << MC_RFAULT_OVERCURRENT_Pos)
#define MC_RFAULT_OVERVOLTAGE               (1ULL << MC_RFAULT_OVERVOLTAGE_Pos)
#define MC_RFAULT_OVERTEMP                  (1ULL << MC_RFAULT_OVERTEMP_Pos)
#define MC_RFAULT_ACCELERATOR_SHORTED       (1ULL << MC_RFAULT_ACCELERATOR_SHORTED_Pos)
#define MC_RFAULT_ACCELERATOR_OPEN          (1ULL << MC_RFAULT_ACCELERATOR_OPEN_Pos)
#define MC_RFAULT_DIRECTION_COMMAND         (1ULL << MC_RFAULT_DIRECTION_COMMAND_Pos)
#define MC_RFAULT_INV_RESPONSE_TIMEOUT      (1ULL << MC_RFAULT_INV_RESPONSE_TIMEOUT_Pos)

#define MC_RFAULT_GATE_DESATURATION         (1ULL << MC_RFAULT_GATE_DESATURATION_Pos)
#define MC_RFAULT_HARDWARE_OVERCURRENT      (1ULL << MC_RFAULT_HARDWARE_OVERCURRENT_Pos)
#define MC_RFAULT_HARDWARE_UNDERVOLTAGE     (1ULL << MC_RFAULT_HARDWARE_UNDERVOLTAGE_Pos)
#define MC_RFAULT_CAN_COMMAND_LOST          (1ULL << MC_RFAULT_CAN_COMMAND_LOST_Pos)
#define MC_RFAULT_MOTOR_OVERTEMP            (1ULL << MC_RFAULT_MOTOR_OVERTEMP_Pos)

#define MC_RFAULT_BRAKE_SHORT               (1ULL << MC_RFAULT_BRAKE_OPEN_Pos)
#define MC_RFAULT_BRAKE_OPEN                (1ULL << MC_RFAULT_BRAKE_SHORT_Pos)
#define MC_RFAULT_MODULEA_OVERTEMP          (1ULL << MC_RFAULT_MODULEA_OVERTEMP_Pos)
#define MC_RFAULT_MODULEB_OVERTEMP          (1ULL << MC_RFAULT_MODULEB_OVERTEMP_Pos)
#define MC_RFAULT_MODULEC_OVERTEMP          (1ULL << MC_RFAULT_MODULEC_OVERTEMP_Pos)
#define MC_RFAULT_PCB_OVERTEMP              (1ULL << MC_RFAULT_PCB_OVERTEMP_Pos)
#define MC_RFAULT_GATEDRIVER_1_OVERTEMP     (1ULL << MC_RFAULT_GATEDRIVER_1_OVERTEMP_Pos)
#define MC_RFAULT_GATEDRIVER_2_OVERTEMP     (1ULL << MC_RFAULT_GATEDRIVER_2_OVERTEMP_Pos)

#define MC_RFAULT_GATEDRIVER_3_OVERTEMP     (1ULL << MC_RFAULT_GATEDRIVER_3_OVERTEMP_Pos)
#define MC_RFAULT_CURRENT_SENSOR_FAULT      (1ULL << MC_RFAULT_CURRENT_SENSOR_FAULT_Pos)
#define MC_RFAULT_RESOLVER_DISCONNECTED     (1ULL << MC_RFAULT_RESOLVER_DISCONNECTED_Pos)


#define EightByteEndianSwap(data)   \
( (((data) >> 56) & 0x00000000000000FF) | (((data) >> 40) & 0x000000000000FF00) | \
  (((data) >> 24) & 0x0000000000FF0000) | (((data) >>  8) & 0x00000000FF000000) | \
  (((data) <<  8) & 0x000000FF00000000) | (((data) << 24) & 0x0000FF0000000000) | \
  (((data) << 40) & 0x00FF000000000000) | (((data) << 56) & 0xFF00000000000000) ) 

/* Defined in can.c, one copy for the whole build */
extern const char* const MC_Post_Errors[32];
extern const char* const MC_Run_Errors[32];

MC_CANSTRUCT  {
    MC_Temperature      moduleATemp;
    MC_Temperature      moduleBTemp;
    MC_Temperature      moduleCTemp;
    MC_Temperature      gateDriverBoardTemp;
} MC_Temperature1;

MC_CANSTRUCT  {
    MC_Temperature      controlBoardTemp;
    MC_Temperature      rtdInput1Temp;
    MC_Temperature      rtdInput2Temp;
    MC_Temperature      rtdInput3Temp;
} MC_Temperature2;

MC_CANSTRUCT  {
    MC_Temperature      rtdInput4Temp;
    MC_Temperature      rtdInput5Temp;
    MC_Temperature      motorTemp;
    MC_Torque           torqueShudder;
} MC_Temperature3;

MC_CANSTRUCT {
    MC_LowVoltage       AnalogIn1;
    MC_LowVoltage       AnalogIn2;
    MC_LowVoltage       AnalogIn3;
    MC_LowVoltage       AnalogIn4;
} MC_AnalogInVoltages;

MC_CANSTRUCT {
    MC_Boolean          digitalInput1;
    MC_Boolean          digitalInput2;
    MC_Boolean          digitalInput3;
    MC_Boolean          digitalInput4;
    MC_Boolean          digitalInput5;
    MC_Boolean          digitalInput6;
    MC_Boolean          digitalInput7;
    MC_Boolean          digitalInput8;
} MC_DigitalInput;

MC_CANSTRUCT {
    MC_Angle            motorAngle;
    MC_AngularVelocity  motorSpeed;
    MC_Frequency        electricalOutputFrequency;
    MC_Angle            deltaResolverFiltered;
} MC_MotorPosition; 

MC_CANSTRUCT {
    MC_Current          phaseACurrent;
    MC_Current          phaseBCurrent;
    MC_Current          phaseCCurrent;
    MC_Current          dcBusCurrent;
} MC_CurrentInfo;

MC_CANSTRUCT {
    MC_Current          dcBusVoltage;
    MC_Current          outputVoltage;
    MC_Current          VABVoltage;
    MC_Current          VBCVoltage;
} MC_VoltageInfo;   

MC_CANSTRUCT {
    MC_Flux             fluxCommand;
    MC_Flux             fluxFeedback;
    MC_Current          ldFeedback;
    MC_Current          lqFeedback;
} MC_FluxInfo;

MC_CANSTRUCT  {
    MC_LowVoltage       ref1Point5V;
    MC_LowVoltage       ref2Point5V;
    MC_LowVoltage       ref5V;
    MC_LowVoltage       ref12V;
} MC_InternalVoltages;

MC_CANSTRUCT {
    MC_Byte             vsmState;
    MC_Byte             _RESERVED1;
    MC_Byte             inverterState;
    MC_Byte             relayState;
    uint8_t             inverterRunMode             : 1;
    uint8_t             selfSensingAssistEnable     : 1;
    uint8_t             _RESERVED2                  : 3;
    uint8_t             inverterActiveDischargeMode : 3;
    MC_Boolean          inverterCommandMode         : 4;
    uint8_t             rollingCounterValue         : 4;
    MC_UnsignedInt      whateverElse;
} MC_InternalStates;

MC_CANSTRUCT {
    uint32_t            postErrors;
    uint32_t            runtimeErrors;
} MC_FaultCodes;

MC_CANSTRUCT {
    MC_Torque           commandedTorque;
    MC_Torque           torqueFeedback;
    MC_Time32           powerOnTimer;
} MC_TorqueTimer;

MC_CANSTRUCT {
    MC_UnsignedInt      modulationIndex;
    MC_Current          fluxWeakening;
    MC_Current          ldCommand;
    MC_Current          lqCommand;
} MC_MIandFluxWeakeningInfo;

MC_CANSTRUCT {
    MC_UnsignedInt      version;
    MC_UnsignedInt      softwareVersion;
    MC_UnsignedInt      dateCodeMMDD;
    MC_UnsignedInt      dateCodeYYYY;
} MC_FirmwareInfo; 

MC_CANSTRUCT {
    uint32_t a, b;
} MC_Diagnostic; 

MC_CANSTRUCT {
    MC_Torque           torqueCommand;
    MC_Torque           torqueFeedback;
    MC_AngularVelocity  motorSpeed;
    MC_HighVoltage      dcBusVoltage;
} MC_HighSpeed;

MC_CANSTRUCT {
    MC_Torque           torqueCommand;
    MC_AngularVelocity  speedCommand;
    MC_Boolean          directionCommand;
    MC_Byte             inverterEnable : 1;
    MC_Byte             inverterDischarge : 1;
    MC_Byte             speedEnableMode   : 1;
    MC_Byte             _RESERVED : 5;
    MC_Torque           torqueLimit;
} MC_Command;

MC_CANSTRUCT {
    uint16_t parameterAdress;
    uint8_t  readWrite;
    uint8_t _RESERVED;
    uint16_t LowData;
    uint16_t HighData;
} MC_ParameterCommand;

DL_CANSTRUCT {
    uint16_t wheelSpeed_FL;
    uint16_t wheelSpeed_FR;
    uint16_t wheelSpeed_BL;
    uint16_t wheelSpeed_BR;
} DL_WheelSpeed;

DL_CANSTRUCT {
    uint16_t carAccel_X;
    uint16_t carAccel_Y;
    uint16_t yawRate;
    /* steering angle ? */
} DL_CarAcceleration;

VCU_CANSTRUCT {
	uint16_t apps1;
	uint16_t apps2;
	uint16_t apps3;
	uint16_t apps4;
} VCU_AppsRaw;

VCU_CANSTRUCT {
	uint16_t fbps;
	uint16_t rbps;
} VCU_BpsRaw;

VCU_CANSTRUCT {
    uint8_t state;
	uint8_t faultCounter    : 7;
    uint8_t pLatch          : 1;
    uint16_t lastValidTorqueReq;
} VCU_VCUState;

VCU_CANSTRUCT {
	uint32_t setValue;
	uint16_t id;
} VCU_ParamReveal;

VCU_CANSTRUCT {
	uint32_t setValue;
	uint16_t id : 15;
	uint16_t write : 1;
} VCU_ParamSet;

VCU_CANSTRUCT {
	uint16_t id;
} VCU_ParamReq;

/******************************** PDB **************************************************/
PDB_CANSTRUCT {             /* 0x300 PD_Status, 7 bytes */
    int16_t lv_voltage;     /* PD_LV_System_Voltage, 0.001 V */
    int16_t lv_current;     /* PD_LV_System_Current, 0.001 A */
    uint8_t shutdown;       /* PD_Shutdown_Status */
    uint8_t charging;       /* PD_Charging_Status */
    uint8_t channels;       /* PD_Channel_Status */
} PDB_Status;

PDB_CANSTRUCT {             /* 0x301 PD_LowChannels, 8 bytes */
    int16_t ch1;            /* PD_Current_Channel1, 0.001 A */
    int16_t ch2;
    int16_t ch3;
    int16_t ch4;
} PDB_LowChannels;

PDB_CANSTRUCT {             /* 0x302 PD_HighChannels, 8 bytes */
    int16_t ch5;            /* PD_Current_Channel5, 0.001 A */
    int16_t ch6;
    int16_t ch7;
    int16_t ch8;
} PDB_HighChannels;

PDB_CANSTRUCT {             /* 0x303 PD_ControlOrWhatever, 8 bytes, placeholder in the DBC */
    uint64_t idk;           /* PD_IDK */
} PDB_Control;

PDB_CANSTRUCT {             /* 0x304 PD_PWM, 2 bytes, sent on change + every 100 ms */
    uint8_t fan;            /* PD_Fan_Duty, % */
    uint8_t pump;           /* PD_Pump_Duty, % */
} PDB_PWM;

PDB_CANSTRUCT {             /* 0x311 PD_Param_Change, 6 bytes */
    uint32_t setValue;
    uint16_t id    : 15;
    uint16_t write : 1;     /* 1 = also save to flash */
} PDB_ParamSet;

PDB_CANSTRUCT {             /* 0x312 PD_Param_Request, 2 bytes */
    uint16_t id;
} PDB_ParamReq;

PDB_CANSTRUCT {             /* 0x310 PD_Param_Reveal, 6 bytes */
    uint32_t setValue;
    uint16_t id;
} PDB_ParamReveal;

PDB_CANSTRUCT {             /* 0x308 PD_ShutdownTap_Log, 8 bytes */
    uint32_t tick;          /* ms since boot when it changed */
    uint8_t  sig;           /* shutdown_t that changed */
    uint8_t  active;        /* 1 = new shutdown, 0 = cleared */
    uint16_t state;         /* all taps after this change, bit n = shutdown_t n */
} PDB_ShutdownTap_Log;

/* Frame lengths from the DBC, catches a layout that drifts */
_Static_assert(sizeof(PDB_Status)          == 7, "PD_Status is 7 bytes");
_Static_assert(sizeof(PDB_LowChannels)     == 8, "PD_LowChannels is 8 bytes");
_Static_assert(sizeof(PDB_HighChannels)    == 8, "PD_HighChannels is 8 bytes");
_Static_assert(sizeof(PDB_Control)         == 8, "PD_ControlOrWhatever is 8 bytes");
_Static_assert(sizeof(PDB_PWM)             == 2, "PD_PWM is 2 bytes");
_Static_assert(sizeof(PDB_ParamSet)        == 6, "PD_Param_Change is 6 bytes");
_Static_assert(sizeof(PDB_ParamReq)        == 2, "PD_Param_Request is 2 bytes");
_Static_assert(sizeof(PDB_ParamReveal)     == 6, "PD_Param_Reveal is 6 bytes");
_Static_assert(sizeof(PDB_ShutdownTap_Log) == 8, "PDB_ShutdownTap_Log is 8 bytes");
/* END PDB */

/* 4 bytes if normal, 8 bytes if lapped */
DL_CANSTRUCT {
    uint16_t current_time; /* current time, in 100ths of a second */
    int16_t pred_delta; /* predicted delta, in 100ths of a second */
    uint16_t best_lap_time; /* best lap time, in 100ths of a second - for delta calculation */
    uint16_t last_lap_time; /* last lap time, in 100ths of a second - for delta calculation */
} DASH_TimeCommand;

VCU_CANSTRUCT {
    uint8_t battery_percentage; /* battery percentage */
    uint8_t mode; /* boolean; do we switch mode this frame */
} DASH_BattCommand;

BMS_CANSTRUCT {
    uint16_t discharge_limit;
    uint16_t charge_limit;
    uint32_t _RESERVED;
} BMS_Limits;

BMS_CANSTRUCT {
    uint16_t relayState;
    uint16_t failsafeState;
    uint16_t DCT_status1;
    uint16_t DCT_status2;
} BMS_FaultsAndStatus;

BMS_CANSTRUCT {
    uint16_t pack_voltage;
    uint16_t pack_current;
    uint16_t pack_open_voltage;
    uint16_t pack_resistance;
} BMS_InstaneousValues;

BMS_CANSTRUCT {
    uint16_t pack_soc;
    uint16_t pack_amphours;
    uint16_t adaptive_soc;
} BMS_InferredValues;

BMS_CANSTRUCT {
    
} BMS_CellVoltageInfo;

BMS_CANSTRUCT {

} BMS_CellTempInfo;

BMS_CANSTRUCT {

} BMS_CellOpenVoltageInfo;

BMS_CANSTRUCT {

} BMS_CellResistanceInfo;

BMS_CANSTRUCT {

} BMS_Whatever1;

BMS_CANSTRUCT {

} BMS_Whatever2;

BMS_CANSTRUCT {
    uint16_t ac_current_limit;
    uint16_t ac_power_limit;
    uint16_t ac_voltage;
    uint8_t  ac_plug_state;
    uint8_t  _reserved;
} BMS_J1772Info;
