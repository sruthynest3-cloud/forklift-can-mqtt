#include "can_codec.h"
#include <string.h>

static void write_u16_be(uint8_t *buf, uint16_t val) //uint16_t val = 1500;1500 =0x05DC
//write_u16_be() separates a 16-bit value into two bytes.
{
    buf[0] = (uint8_t)((val >> 8) & 0xFFU);//05(big endian system so msb with 05)
    buf[1] = (uint8_t)(val & 0xFFU);//DC
}

static uint16_t read_u16_be(const uint8_t *buf) //read_u16_be() combines two bytes into a 16-bit value.
{
    return (uint16_t)(((uint16_t)buf[0] << 8) | (uint16_t)buf[1]);
}

void encode_motion_frame(const ForkliftTelemetry *t, uint8_t data[8]) //converts forklift motion information into an 8-byte CAN data field.
{
    memset(data, 0, 8);//intializes all bytes to zero
    uint16_t raw_speed = (uint16_t)(t->speed_kmh * 10.0f);//CAN data uses integer bytes
    data[0] = (uint8_t)t->state;//if STATE_MOVING=2, then DATA[0]=02
    data[1] = (uint8_t)t->direction;
    write_u16_be(&data[2], raw_speed);//speed=25.5,raw_speed =255=0x00FF,data[2]=00,data[3]=FF
    write_u16_be(&data[4], t->motor_rpm);
    data[6] = t->drive_mode;
    data[7] = t->motion_counter;
}

bool decode_motion_frame(const uint8_t data[8], size_t len, ForkliftTelemetry *out) //Pointer to the structure where decoded information will be stored.
{
    if (len != 8 || out == NULL || data[0] > STATE_FAULT || data[1] > DIR_REVERSE) {
        return false;
    }
    out->state = (VehicleState)data[0];//The function converts it into the corresponding VehicleState enum value.
    //(VehicleState)data[0]->typecasting, means "Treat this numeric value as a VehicleState enum value."
    out->direction = (Direction)data[1];
    out->speed_kmh = (float)read_u16_be(&data[2]) / 10.0f;//read_u16_be(&data[2])=255
    out->motor_rpm = read_u16_be(&data[4]);
    out->drive_mode = data[6];
    out->motion_counter = data[7];
    return true;
}

void encode_battery_frame(const ForkliftTelemetry *t, uint8_t data[8]) {
    memset(data, 0, 8);
    uint16_t raw_v = (uint16_t)(t->battery_voltage * 10.0f);
    int16_t raw_i = (int16_t)(t->battery_current * 10.0f);//why init16_t, the current value can be negative or positive, +ve current->battery discharging, -ve current->battery charging
    write_u16_be(&data[0], raw_v);
    write_u16_be(&data[2], (uint16_t)raw_i);//why uint16_t? The cast preserves the 16-bit two's-complement representation on the systems targeted by this code.
    data[4] = t->battery_soc;
    data[5] = (uint8_t)t->battery_temp;
    data[6] = (uint8_t)t->bat_state;
    data[7] = t->battery_counter;
}

bool decode_battery_frame(const uint8_t data[8], size_t len, ForkliftTelemetry *out) {
    if (len != 8 || out == NULL || data[4] > 100U || data[6] > BAT_FAULT) {
        return false;
    }
    out->battery_voltage = (float)read_u16_be(&data[0]) / 10.0f;
    out->battery_current = (float)((int16_t)read_u16_be(&data[2])) / 10.0f;
    out->battery_soc = data[4];
    out->battery_temp = (int8_t)data[5];
    out->bat_state = (BatteryState)data[6];
    out->battery_counter = data[7];
    return true;
}

void encode_motor_frame(const ForkliftTelemetry *t, uint8_t data[8]) {
    memset(data, 0, 8);
    data[0] = (uint8_t)t->motor_temp;
    data[1] = (uint8_t)t->controller_temp;
    data[2] = t->motor_torque;
    data[3] = (uint8_t)t->fault_code;
}

bool decode_motor_frame(const uint8_t data[8], size_t len, ForkliftTelemetry *out) {
    if (len != 8 || out == NULL || data[2] > 100U || data[3] > FAULT_SENSOR) {
        return false;
    }
    out->motor_temp = (int8_t)data[0];
    out->controller_temp = (int8_t)data[1];
    out->motor_torque = data[2];
    out->fault_code = (MotorFaultCode)data[3];
    return true;
}

void encode_cmd_frame(uint8_t cmd, uint8_t data[8]) {
    if (data == NULL) {
        return;
    }
    memset(data, 0, 8);
    data[0] = cmd;
}

void encode_ack_frame(uint8_t cmd, bool accepted, uint8_t data[8]) {
    memset(data, 0, 8);
    data[0] = cmd;
    data[1] = accepted ? 1U : 0U;
}
