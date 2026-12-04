#ifndef MQTT_GATEWAY_H
#define MQTT_GATEWAY_H

#include <linux/can.h>
#include <stdbool.h>
#include <stdint.h>
#include "config_loader.h"
#include <stddef.h>
#include "forklift_types.h"

char *gateway_motion_to_json(const ForkliftTelemetry *t);
char *gateway_battery_to_json(const ForkliftTelemetry *t);
char *gateway_motor_to_json(const ForkliftTelemetry *t);
char *gateway_ack_to_json(uint8_t cmd, bool accepted);
char *gateway_alert_to_json(const char *type, double value, double threshold);

bool gateway_parse_cmd_json(const char *json_str, uint8_t *out_cmd);
void gateway_route_can_frame(const AppConfig *cfg, const struct can_frame *frame,
                             char *out_topic, size_t topic_len, char **out_json,
                             char *out_alert_topic, size_t alert_topic_len, char **out_alert_json);

#endif