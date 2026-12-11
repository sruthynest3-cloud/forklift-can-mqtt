#include "forklift_fsm.h"
#include <string.h>

void forklift_init(ForkliftTelemetry *t) {
    memset(t, 0, sizeof(*t));
    t->state = STATE_OFF;
    t->direction = DIR_NEUTRAL;
    t->drive_mode = 1;
    t->battery_voltage = 48.5f;
    t->battery_soc = 85;
    t->battery_temp = 28;
    t->bat_state = BAT_NORMAL;
    t->motor_temp = 30;
    t->controller_temp = 29;
    t->fault_code = FAULT_NONE;
}

bool forklift_handle_command(ForkliftTelemetry *t, uint8_t cmd) 
{
    if (cmd == CMD_START) {
        if (t->state == STATE_FAULT || t->fault_code != FAULT_NONE || t->battery_soc == 0) {
            return false;
        }
        t->state = STATE_MOVING;
        t->direction = DIR_FORWARD;
        return true;
    }
    if (cmd == CMD_STOP) {
        if (t->state != STATE_FAULT) {
            t->state = STATE_OFF;
        }
        t->direction = DIR_NEUTRAL;
        t->speed_kmh = 0.0f;
        t->motor_rpm = 0;
        t->motor_torque = 0;
        return true;
    }
    if (cmd == CMD_CHARGE) {
        if (t->state == STATE_FAULT || t->fault_code != FAULT_NONE) {
            return false;
        }
        t->state = STATE_CHARGING;
        t->bat_state = BAT_CHARGING;
        t->direction = DIR_NEUTRAL;
        t->speed_kmh = 0.0f;
        t->motor_rpm = 0;
        t->motor_torque = 0;
        return true;
    }
    if (cmd == CMD_RESET_FAULT) {
        if (t->motor_temp > 100 || t->battery_voltage < 40.0f || t->fault_code != FAULT_NONE) {
            return false;
        }
        t->state = STATE_OFF;
        t->bat_state = (t->battery_soc <= 20) ? BAT_LOW : BAT_NORMAL;
        return true;
    }
    if (cmd == CMD_INJECT_OVERTEMP) {
        forklift_inject_fault(t, FAULT_OVERTEMP);
        return true;
    }
    if (cmd == CMD_CLEAR_FAULT) {
        forklift_clear_fault_condition(t);
        t->state = STATE_OFF;
        t->bat_state = (t->battery_soc <= 20) ? BAT_LOW : BAT_NORMAL;
        return true;
    }
    return false;
}

void forklift_inject_fault(ForkliftTelemetry *t, MotorFaultCode code) {
    t->fault_code = code;
    if (code == FAULT_OVERTEMP) {
        t->motor_temp = 115;
    }
    t->state = STATE_FAULT;
    t->speed_kmh = 0.0f;
    t->motor_rpm = 0;
}

void forklift_clear_fault_condition(ForkliftTelemetry *t) {
    t->fault_code = FAULT_NONE;
    if (t->motor_temp > 100) {
        t->motor_temp = 45;
    }
}

void forklift_step_100ms(ForkliftTelemetry *t) 
{
    t->motion_counter++;
    if (t->state == STATE_MOVING) 
    {
        if (t->speed_kmh < 15.0f) t->speed_kmh += 0.2f;
        if (t->speed_kmh > 15.0f) t->speed_kmh = 15.0f;
        t->motor_rpm = (uint16_t)(t->speed_kmh * 200.0f);
        t->motor_torque = 45;
        t->battery_current = 24.5f;
        if (t->battery_voltage > 42.0f) t->battery_voltage -= 0.001f;
        if (t->motion_counter % 10 == 0 && t->battery_soc > 0) 
        {
            t->battery_soc -= 1;
        }
        if (t->motor_temp < 65) t->motor_temp += 1;

        if (t->battery_soc == 0) {
            t->bat_state = BAT_FAULT;
            t->fault_code = FAULT_SENSOR;
            t->state = STATE_FAULT;
            t->direction = DIR_NEUTRAL;
            t->speed_kmh = 0.0f;
            t->motor_rpm = 0;
            t->motor_torque = 0;
            t->battery_current = 0.0f;
        } else if (t->battery_soc <= 20) {
            t->bat_state = BAT_LOW;
        }
    } else if (t->state == STATE_CHARGING) {
        t->speed_kmh = 0.0f;
        t->motor_rpm = 0;
        t->motor_torque = 0;
        t->battery_current = -15.0f;
        t->bat_state = BAT_CHARGING;
        if (t->battery_voltage < 52.0f) t->battery_voltage += 0.02f;
        if (t->battery_soc < 100) 
         {
            t->battery_soc += 1;
        }
        if (t->battery_soc >= 100) {
            t->bat_state = BAT_NORMAL;
        }
    } else {//t->state=STATE_OFF || t->state=STATE_IDLE
        t->speed_kmh = 0.0f;
        t->motor_rpm = 0;
        t->motor_torque = 0;
        t->battery_current = 0.5f;
        if (t->motor_temp > 30 && t->fault_code == FAULT_NONE) {
            t->motor_temp -= 1;
        }
    }
}
