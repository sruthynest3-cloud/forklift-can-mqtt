#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#include <MQTTClient.h>
#include "can_codec.h"
#include "can_socket.h"
#include "config_loader.h"
#include "mqtt_gateway.h"

static volatile sig_atomic_t g_running = 1;
static volatile sig_atomic_t g_mqtt_connected = 0;
static int g_can_sock = -1;

static void handle_signal(int sig) {
    (void)sig;
    g_running = 0;
}

static void publish_json(MQTTClient client, const char *topic, char *payload, int retained) {
    if (payload == NULL || !g_mqtt_connected) {
        free(payload);
        return;
    }
    MQTTClient_message msg = MQTTClient_message_initializer;
    msg.payload = payload;
    msg.payloadlen = (int)strlen(payload);
    msg.qos = 0;
    msg.retained = retained;

    MQTTClient_deliveryToken token;
    if (MQTTClient_publishMessage(client, topic, &msg, &token) != MQTTCLIENT_SUCCESS) {
        fprintf(stderr, "[WARN] [GW] MQTT publish failed on %s\n", topic);
    }
    free(payload);
}

static int on_mqtt_message(void *context, char *topicName, int topicLen, MQTTClient_message *message) {
    (void)context;
    (void)topicLen;

    char buf[256];
    int len = message->payloadlen < (int)(sizeof(buf) - 1) ? message->payloadlen : (int)(sizeof(buf) - 1);
    if (len > 0 && message->payload != NULL) {
        memcpy(buf, message->payload, (size_t)len);
    }
    buf[len] = '\0';

    uint8_t cmd = 0;
    if (gateway_parse_cmd_json(buf, &cmd)) {
        uint8_t raw[8];
        encode_cmd_frame(cmd, raw);
        if (can_socket_send(g_can_sock, CAN_ID_CMD, raw)) {
            printf("[INFO] [GW] MQTT cmd '%s' -> CAN 0x%03X (cmd=%u)\n", buf, CAN_ID_CMD, (unsigned)cmd);
        }
    } else {
        fprintf(stderr, "[WARN] [GW] Ignored invalid JSON on %s: %s\n", topicName, buf);
    }
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;
}

static void on_connection_lost(void *context, char *cause) {
    (void)context;
    g_mqtt_connected = 0;
    fprintf(stderr, "[WARN] [GW] MQTT disconnected (%s); auto-reconnect armed\n", cause ? cause : "unknown");
}

static bool connect_broker(MQTTClient client, const char *topic_status, const char *topic_cmd) {
    MQTTClient_willOptions will_opts = MQTTClient_willOptions_initializer;
    will_opts.topicName = topic_status;
    will_opts.message = "{\"online\":false}";
    will_opts.retained = 1;
    will_opts.qos = 1;

    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    conn_opts.keepAliveInterval = 20;
    conn_opts.cleansession = 1;
    conn_opts.will = &will_opts;

    if (MQTTClient_connect(client, &conn_opts) != MQTTCLIENT_SUCCESS) {
        return false;
    }
    g_mqtt_connected = 1;
    MQTTClient_subscribe(client, topic_cmd, 1);
    publish_json(client, topic_status, strdup("{\"online\":true}"), 1);
    return true;
}

int main(int argc, char *argv[]) {
    const char *cfg_path = (argc > 1) ? argv[1] : "config/config.json";
    AppConfig cfg;
    if (!config_load_file(cfg_path, &cfg)) {
        fprintf(stderr, "[WARN] [GW] Config '%s' not loaded; using defaults\n", cfg_path);
    }
    if (argc > 2) {
        snprintf(cfg.vehicle_id, sizeof(cfg.vehicle_id), "%s", argv[2]);
    }

    struct sigaction sa = { .sa_handler = handle_signal };
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    g_can_sock = can_socket_open(cfg.can_interface);
    if (g_can_sock < 0) {
        return EXIT_FAILURE;
    }

    char client_id[96], topic_cmd[160], topic_status[160];
    snprintf(client_id, sizeof(client_id), "forklift_gw_%s", cfg.vehicle_id);
    snprintf(topic_cmd, sizeof(topic_cmd), "%s/%s/cmd", cfg.topic_prefix, cfg.vehicle_id);
    snprintf(topic_status, sizeof(topic_status), "%s/%s/status", cfg.topic_prefix, cfg.vehicle_id);

    MQTTClient client;
    if (MQTTClient_create(&client, cfg.mqtt_broker, client_id,
                          MQTTCLIENT_PERSISTENCE_NONE, NULL) != MQTTCLIENT_SUCCESS) {
        close(g_can_sock);
        return EXIT_FAILURE;
    }
    MQTTClient_setCallbacks(client, NULL, on_connection_lost, on_mqtt_message, NULL);

    if (!connect_broker(client, topic_status, topic_cmd)) {
        fprintf(stderr, "[ERROR] [GW] Initial broker connect failed: %s\n", cfg.mqtt_broker);
        MQTTClient_destroy(&client);
        close(g_can_sock);
        return EXIT_FAILURE;
    }
    printf("[INFO] [GW] Active (%s <-> %s, ID=%s)\n", cfg.can_interface, cfg.mqtt_broker, cfg.vehicle_id);

    while (g_running) {
        if (!g_mqtt_connected) {
            sleep(2);
            if (connect_broker(client, topic_status, topic_cmd)) {
                printf("[INFO] [GW] Reconnected to broker %s\n", cfg.mqtt_broker);
            }
            continue;
        }
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(g_can_sock, &read_fds);
        struct timeval tv = {0, 200000};
        if (select(g_can_sock + 1, &read_fds, NULL, NULL, &tv) > 0) {
            struct can_frame frame;
            if (read(g_can_sock, &frame, sizeof(frame)) == (ssize_t)sizeof(frame)) {
                char topic[160] = {0}, alert_topic[160] = {0};
                char *json = NULL, *alert_json = NULL;
                gateway_route_can_frame(&cfg, &frame, topic, sizeof(topic), &json,
                                        alert_topic, sizeof(alert_topic), &alert_json);
                publish_json(client, topic, json, 0);
                publish_json(client, alert_topic, alert_json, 0);
            }
        }
    }

    publish_json(client, topic_status, strdup("{\"online\":false}"), 1);
    MQTTClient_disconnect(client, 1000);
    MQTTClient_destroy(&client);
    close(g_can_sock);
    return EXIT_SUCCESS;
}