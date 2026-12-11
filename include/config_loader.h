#ifndef CONFIG_LOADER_H
#define CONFIG_LOADER_H

#include <stdbool.h>

#define MAX_STR_LEN 64

typedef struct {
    char vehicle_id[MAX_STR_LEN];
    char can_interface[MAX_STR_LEN];
    char mqtt_broker[MAX_STR_LEN];
    char topic_prefix[MAX_STR_LEN];
    double overtemp_threshold_c;
    double low_battery_threshold_pct;
} AppConfig;

void config_set_defaults(AppConfig *cfg);//Initializes configuration with default values
bool config_load_file(const char *filepath, AppConfig *cfg);//Reads configuration from a JSON file

#endif /* CONFIG_LOADER_H *///Without a header guard, the compiler might encounter the same structure definition multiple times.