#include "config_loader.h"
#include <cjson/cJSON.h>
#include <stdio.h>
#include <stdlib.h>

//To load the forklift application's configuration settings from a JSON file instead of hardcoding every setting inside the C program.
//config.json->config_loader.c->appconfig structure(stores the extracted values in c variables->mqtt gateway

static void copy_str_field(const cJSON *root, const char *key, char *dst, size_t max_len) //root->pointer to parsed json object,key->name of the json field,dst->destination array,max_len->max destination size
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (cJSON_IsString(item) && (item->valuestring != NULL)) //Is the JSON value a string   and Is the string pointer not NULL?
    {
        snprintf(dst, max_len, "%s", item->valuestring);
    }
}

void config_set_defaults(AppConfig *cfg) {
    if (cfg == NULL) {
        return;
    }
    snprintf(cfg->vehicle_id, sizeof(cfg->vehicle_id), "FK001");
    snprintf(cfg->can_interface, sizeof(cfg->can_interface), "vcan0");
    snprintf(cfg->mqtt_broker, sizeof(cfg->mqtt_broker), "tcp://192.168.50.2:1883");
    snprintf(cfg->topic_prefix, sizeof(cfg->topic_prefix), "warehouse/forklift");
    cfg->overtemp_threshold_c = 95.0;
    cfg->low_battery_threshold_pct = 20.0;
}

bool config_load_file(const char *filepath, AppConfig *cfg) {
    if ((filepath == NULL) || (cfg == NULL)) {
        return false;
    }
    config_set_defaults(cfg);

    FILE *fp = fopen(filepath, "rb");
    if (fp == NULL) {
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long file_size = ftell(fp);
    if ((file_size <= 0) || (file_size > 65536)) {
        fclose(fp);
        return false;
    }
    rewind(fp);

    char *buffer = (char *)calloc((size_t)file_size + 1U, 1U);
    if (buffer == NULL) {
        fclose(fp);
        return false;
    }

    size_t read_len = fread(buffer, 1U, (size_t)file_size, fp);
    fclose(fp);
    if (read_len != (size_t)file_size) {
        free(buffer);
        return false;
    }

    cJSON *root = cJSON_Parse(buffer);
    free(buffer);
    if (root == NULL) {
        return false;
    }

    copy_str_field(root, "vehicle_id", cfg->vehicle_id, sizeof(cfg->vehicle_id));
    copy_str_field(root, "can_interface", cfg->can_interface, sizeof(cfg->can_interface));
    copy_str_field(root, "mqtt_broker", cfg->mqtt_broker, sizeof(cfg->mqtt_broker));
    copy_str_field(root, "topic_prefix", cfg->topic_prefix, sizeof(cfg->topic_prefix));

    const cJSON *temp = cJSON_GetObjectItemCaseSensitive(root, "overtemp_threshold_c");
    if (cJSON_IsNumber(temp)) {
        cfg->overtemp_threshold_c = temp->valuedouble;
    }
    const cJSON *batt = cJSON_GetObjectItemCaseSensitive(root, "low_battery_threshold_pct");
    if (cJSON_IsNumber(batt)) {
        cfg->low_battery_threshold_pct = batt->valuedouble;
    }

    cJSON_Delete(root);
    return true;
}