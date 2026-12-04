#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "can_codec.h"
#include "config_loader.h"
#include "forklift_fsm.h"
#include "mqtt_gateway.h"

static void test_gw_01_motion_json_positive(void) {
    ForkliftTelemetry t;
    forklift_init(&t);
    t.state = STATE_MOVING;
    t.direction = DIR_FORWARD;
    t.speed_kmh = 12.5f;
    char *json = gateway_motion_to_json(&t);
    assert(json != NULL && strstr(json, "\"state\":\"MOVING\"") != NULL);
    free(json);
}

static void test_gw_02_battery_json_positive(void) {
    ForkliftTelemetry t;
    forklift_init(&t);
    t.bat_state = BAT_LOW;
    char *json = gateway_battery_to_json(&t);
    assert(json != NULL && strstr(json, "\"bat_state\":\"LOW\"") != NULL);
    free(json);
}

static void test_gw_03_motor_json_positive(void) {
    ForkliftTelemetry t;
    forklift_init(&t);
    t.fault_code = FAULT_OVERTEMP;
    char *json = gateway_motor_to_json(&t);
    assert(json != NULL && strstr(json, "\"fault\":\"OVERTEMP\"") != NULL);
    free(json);
}

static void test_gw_04_ack_and_alert_json_positive(void) {
    char *ack = gateway_ack_to_json(CMD_START, true);
    assert(ack != NULL && strstr(ack, "\"accepted\":true") != NULL);
    free(ack);

    char *alert = gateway_alert_to_json("MOTOR_OVERTEMP", 115.0, 95.0);
    assert(alert != NULL && strstr(alert, "\"alert\":\"MOTOR_OVERTEMP\"") != NULL);
    free(alert);
}

static void test_gw_05_enum_fallbacks_boundary(void) {
    ForkliftTelemetry t;
    forklift_init(&t);
    t.state = (VehicleState)99;
    t.direction = (Direction)99;
    t.bat_state = (BatteryState)99;
    t.fault_code = (MotorFaultCode)99;
    char *m = gateway_motion_to_json(&t);
    char *b = gateway_battery_to_json(&t);
    char *mot = gateway_motor_to_json(&t);
    assert(strstr(m, "UNKNOWN") && strstr(b, "UNKNOWN") && strstr(mot, "UNKNOWN"));
    free(m); free(b); free(mot);
}

static void test_gw_06_parse_cmd_positive(void) {
    uint8_t cmd = 0;
    assert(gateway_parse_cmd_json("{\"cmd\":\"START\"}", &cmd) && cmd == CMD_START);
    assert(gateway_parse_cmd_json("{\"cmd\":\"stop\"}", &cmd) && cmd == CMD_STOP);
    assert(gateway_parse_cmd_json("{\"cmd\":\"INJECT_FAULT\"}", &cmd) && cmd == CMD_INJECT_OVERTEMP);
    assert(gateway_parse_cmd_json("{\"cmd\":\"RESET_FAULT\"}", &cmd) && cmd == CMD_CLEAR_FAULT);
    assert(gateway_parse_cmd_json("{\"command\":3}", &cmd) && cmd == CMD_RESET_FAULT);
}

static void test_gw_07_parse_cmd_negative_boundary(void) {
    uint8_t cmd = 0;
    assert(!gateway_parse_cmd_json(NULL, &cmd));
    assert(!gateway_parse_cmd_json("{\"cmd\":\"START\"}", NULL));
    assert(!gateway_parse_cmd_json("{bad_json", &cmd));
    assert(!gateway_parse_cmd_json("{\"cmd\":\"INVALID\"}", &cmd));
    assert(!gateway_parse_cmd_json("{\"cmd\":0}", &cmd));
    assert(!gateway_parse_cmd_json("{\"cmd\":6}", &cmd));
}

static void test_gw_08_null_serializers_negative(void) {
    assert(gateway_motion_to_json(NULL) == NULL);
    assert(gateway_battery_to_json(NULL) == NULL);
    assert(gateway_motor_to_json(NULL) == NULL);
    assert(gateway_alert_to_json(NULL, 10.0, 5.0) == NULL);
}

static void test_gw_09_route_motion_frame_positive(void) {
    AppConfig cfg;
    config_set_defaults(&cfg);
    ForkliftTelemetry t;
    forklift_init(&t);
    struct can_frame f = { .can_id = CAN_ID_MOTION, .can_dlc = 8 };
    encode_motion_frame(&t, f.data);

    char topic[128] = {0}, atop[128] = {0};
    char *json = NULL, *ajson = NULL;
    gateway_route_can_frame(&cfg, &f, topic, sizeof(topic), &json, atop, sizeof(atop), &ajson);
    assert(strcmp(topic, "warehouse/forklift/FK001/motion") == 0 && json != NULL && ajson == NULL);
    free(json);
}

static void test_gw_10_route_battery_low_alert_boundary(void) {
    AppConfig cfg;
    config_set_defaults(&cfg);
    ForkliftTelemetry t;
    forklift_init(&t);
    t.battery_soc = 15; /* Below 20% threshold */
    struct can_frame f = { .can_id = CAN_ID_BATTERY, .can_dlc = 8 };
    encode_battery_frame(&t, f.data);

    char topic[128] = {0}, atop[128] = {0};
    char *json = NULL, *ajson = NULL;
    gateway_route_can_frame(&cfg, &f, topic, sizeof(topic), &json, atop, sizeof(atop), &ajson);
    assert(json != NULL && ajson != NULL && strstr(ajson, "LOW_BATTERY") != NULL);
    free(json); free(ajson);
}

static void test_gw_11_route_motor_overtemp_alert_boundary(void) {
    AppConfig cfg;
    config_set_defaults(&cfg);
    ForkliftTelemetry t;
    forklift_init(&t);
    t.motor_temp = 105; /* Above 95C threshold */
    struct can_frame f = { .can_id = CAN_ID_MOTOR, .can_dlc = 8 };
    encode_motor_frame(&t, f.data);

    char topic[128] = {0}, atop[128] = {0};
    char *json = NULL, *ajson = NULL;
    gateway_route_can_frame(&cfg, &f, topic, sizeof(topic), &json, atop, sizeof(atop), &ajson);
    assert(json != NULL && ajson != NULL && strstr(ajson, "MOTOR_OVERTEMP") != NULL);
    free(json); free(ajson);
}

static void test_gw_12_route_ack_and_unknown_can_id(void) {
    AppConfig cfg;
    config_set_defaults(&cfg);
    struct can_frame f = { .can_id = CAN_ID_CMD_ACK, .can_dlc = 2, .data = {CMD_START, 1} };
    char topic[128] = {0}, atop[128] = {0};
    char *json = NULL, *ajson = NULL;
    gateway_route_can_frame(&cfg, &f, topic, sizeof(topic), &json, atop, sizeof(atop), &ajson);
    assert(strcmp(topic, "warehouse/forklift/FK001/ack") == 0 && json != NULL);
    free(json);

    f.can_id = 0x7FF;
    json = NULL;
    gateway_route_can_frame(&cfg, &f, topic, sizeof(topic), &json, atop, sizeof(atop), &ajson);
    assert(json == NULL);
}

static void test_gw_13_config_defaults_positive(void) {
    AppConfig cfg;
    config_set_defaults(&cfg);
    assert(strcmp(cfg.vehicle_id, "FK001") == 0);
    assert(strcmp(cfg.can_interface, "vcan0") == 0);
    assert(cfg.overtemp_threshold_c == 95.0);
}

static void test_gw_14_config_load_valid_file_positive(void) {
    AppConfig cfg;
    assert(config_load_file("config/config.json", &cfg) == true);
    assert(strcmp(cfg.vehicle_id, "FK001") == 0);
    assert(cfg.low_battery_threshold_pct == 20.0);
}

static void test_gw_15_config_missing_file_negative(void) {
    AppConfig cfg;
    assert(config_load_file("config/nonexistent.json", &cfg) == false);
    assert(strcmp(cfg.vehicle_id, "FK001") == 0); /* Fallback preserved */
}

static void test_gw_16_config_malformed_json_negative(void) {
    FILE *fp = fopen("/tmp/bad_forklift_cfg.json", "w");
    assert(fp != NULL);
    fputs("{invalid_json", fp);
    fclose(fp);

    AppConfig cfg;
    assert(config_load_file("/tmp/bad_forklift_cfg.json", &cfg) == false);
    remove("/tmp/bad_forklift_cfg.json");
}

static void test_gw_17_config_null_args_negative(void) {
    AppConfig cfg;
    config_set_defaults(NULL);
    assert(config_load_file(NULL, &cfg) == false);
    assert(config_load_file("config/config.json", NULL) == false);
}

static void test_gw_18_route_null_inputs_negative(void) {
    AppConfig cfg;
    struct can_frame f = {0};
    char t[16], at[16];
    char *j = NULL, *aj = NULL;
    gateway_route_can_frame(NULL, &f, t, sizeof(t), &j, at, sizeof(at), &aj);
    gateway_route_can_frame(&cfg, NULL, t, sizeof(t), &j, at, sizeof(at), &aj);
    assert(j == NULL && aj == NULL);
}

int main(void) {
    test_gw_01_motion_json_positive();
    test_gw_02_battery_json_positive();
    test_gw_03_motor_json_positive();
    test_gw_04_ack_and_alert_json_positive();
    test_gw_05_enum_fallbacks_boundary();
    test_gw_06_parse_cmd_positive();
    test_gw_07_parse_cmd_negative_boundary();
    test_gw_08_null_serializers_negative();
    test_gw_09_route_motion_frame_positive();
    test_gw_10_route_battery_low_alert_boundary();
    test_gw_11_route_motor_overtemp_alert_boundary();
    test_gw_12_route_ack_and_unknown_can_id();
    test_gw_13_config_defaults_positive();
    test_gw_14_config_load_valid_file_positive();
    test_gw_15_config_missing_file_negative();
    test_gw_16_config_malformed_json_negative();
    test_gw_17_config_null_args_negative();
    test_gw_18_route_null_inputs_negative();
    printf("SUCCESS: All 18 gateway & config unit tests passed (34 total)!\n");
    return 0;
}