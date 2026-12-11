#define _DEFAULT_SOURCE//feature test macros-control which library and operating-system interfaces are exposed by system headers.
#define _POSIX_C_SOURCE 200809L//same as above
#include "forklift_fsm.h"
#include "can_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/can.h>
#include <linux/can/raw.h>

static volatile sig_atomic_t running = 1;
static void on_sigint(int sig) 
{ 
    (void)sig; 
    running = 0; 
}

static void log_event(const char *level, const char *msg) 
{
    time_t now = time(NULL);//gets the current system time, time_t is a C data type to represent calender time 
    struct tm tm_info;//predefined which contains the day,time,year etc
    char ts[24];//to store formatted timestamp
    localtime_r(&now, &tm_info);
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm_info);
    printf("[%s] [%s] [SIM] %s\n", ts, level, msg);
    fflush(stdout);
}

static int open_can_socket(const char *ifname) //static-only in this c file
{
     /*
        PF_CAN - Specifies that we want a CAN protocol socket.
        SOCK_RAW - Allows access to raw CAN frames.
        CAN_RAW	- Specifies the raw CAN protocol.
    */   
    int s = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (s < 0) 
    {
        return -1;
    }
    //prepare the interface information
    struct ifreq ifr;//linux structure used to store info about a network interface
    memset(&ifr, 0, sizeof(ifr));//intialised the ifr sturcture with 0
    strncpy(ifr.ifr_name, ifname, IF_NAMESIZE- 1);//ifr.ifr_name-interface name field
    //get the interface index
    if (ioctl(s, SIOCGIFINDEX, &ifr) < 0) //linux system call used to get or change certain properties of a device or interface.
    { 
        close(s);//Closing it prevents a resource leak. 
        return -1; //SIOCGIFINDEX-Request to get the network interface index.
    }
    //Bind the socket to the CAN interface
    //struct sockaddr_can stores the address information required for CAN socket communication
    struct sockaddr_can addr = { .can_family = AF_CAN, .can_ifindex = ifr.ifr_ifindex };//can_ifindex-Specifies which CAN interface to use.
    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) //bind() connects the socket to a particular network interface or address.
    {
         close(s); 
         return -1; 
        }
    fcntl(s, F_SETFL, O_NONBLOCK);//non blocking mode is used here-the prgem does not wait if messages are not available
   // F_SETFL	Set file status flags. 
    return s;
}
//creates can frame
static void send_can(int sock, canid_t id, const uint8_t data[8]) 
{
    struct can_frame frame = { .can_id = id, .can_dlc = 8 };
    memcpy(frame.data, data, 8);//coping the data(source) to data in frame(destination)
    (void)write(sock, &frame, sizeof(frame));//sending
}

int main(int argc, char **argv) 
{
    const char *ifname = (argc > 1) ? argv[1] : "vcan0";//default ifname=vcan0
    signal(SIGINT, on_sigint);//ctrl+c 
    signal(SIGTERM, on_sigint);//stop the prgrm

    int sock = open_can_socket(ifname);//open linux socketcan raw socket which binds it to vcan0
    if (sock < 0) {
        log_event("ERROR", "Failed to open CAN interface");
        return 1;
    }

    ForkliftTelemetry telem;
    forklift_init(&telem);
    log_event("INFO", "Electric Forklift Simulator started on vcan0");

    uint32_t tick = 0;//counts how many loop iteration have run

    //Read incoming can commands from can network,checking those commands,processing then and sending an ack back
    while (running) 
    {
        struct can_frame rx;//store received can frame
        while (read(sock, &rx, sizeof(rx)) > 0) //retunn no of bytes required
        {
            if (rx.can_id == CAN_ID_CMD && rx.can_dlc == 8) //check 0x200 matches with recieved can_id
            {
                uint8_t cmd = rx.data[0];
                bool ok = forklift_handle_command(&telem, cmd);
                uint8_t ack[8];
                encode_ack_frame(cmd, ok, ack);
                send_can(sock, CAN_ID_CMD_ACK, ack);//packages the data into a can frame and transmits
                log_event(ok ? "INFO" : "WARN", ok ? "Command accepted" : "Command rejected");
            }
        }
 
        //step simulation and send motion
        forklift_step_100ms(&telem);//it updates speed, temperature, battery current, motor RPM and other values
        uint8_t tx[8];
        encode_motion_frame(&telem, tx);//convert forklift motion info into 8 bytes
        send_can(sock, CAN_ID_MOTION, tx); 

        //send battery every 500ms
        if (tick % 5 == 0) 
        {
            telem.battery_counter++;
            encode_battery_frame(&telem, tx);
            send_can(sock, CAN_ID_BATTERY, tx); /* 500 ms */
        }

        //send motor every 1000ms
        if (tick % 10 == 0) 
        {
            encode_motor_frame(&telem, tx);
            send_can(sock, CAN_ID_MOTOR, tx); /* 1000 ms[cite: 1] */
        }
        tick++;
        struct timespec ts = {0, 100000000L}; /* 100 ms */
        nanosleep(&ts, NULL);//100ms
    }

    close(sock);
    log_event("INFO", "Graceful shutdown complete");
    return 0;
}
