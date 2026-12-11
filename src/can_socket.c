#define _DEFAULT_SOURCE//enables certain additional definitions from the GNU C library and related system headers.

#include "can_socket.h"
#include <linux/can/raw.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

//can_codec.c prepares the data, while can_socket.c sends the data.
int can_socket_open(const char *ifname) 
{
    if (ifname == NULL) {
        return -1;
    }
    //PF->protocol family,it tells linux to create a socket for can communication
    //using SOCK_RAWprogram can specify CAN IDs and CAN data bytes
    //CAN_RAW allows the application to send and receive raw CAN frames.
    int sock = socket(PF_CAN, SOCK_RAW, CAN_RAW);//Linux socket() system call creates a communication endpoint.
    if (sock < 0) {
        perror("socket(PF_CAN)");//error msg- socket(PF_CAN): Protocol not supported
        return -1;
    }
    //struct ifreq -stores information about a network interface.
    struct ifreq ifr;//needs to identify the interface internally using an interface index.
    memset(&ifr, 0, sizeof(ifr));//&ifr-Address of the interface request structure.
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);//copied vcan0 to ifr_name
    if (ioctl(sock, SIOCGIFINDEX, &ifr) < 0) //ioctl collects index number from linux,SIOCGIFINDEX-req code
    {
        perror("ioctl(SIOCGIFINDEX)");
        close(sock);
        return -1;
    }

    struct sockaddr_can addr;//address information required for CAN communication
    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;//AF_CAN is the address family for CAN communication
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) //bind() associates the socket with a particular network interface.In your case, it associates the CAN socket with vcan0.
    {
        perror("bind(AF_CAN)");
        close(sock);
        return -1;
    }
    return sock;
}

bool can_socket_send(int sock, canid_t id, const uint8_t data[8]) 
{
    if (sock < 0 || data == NULL) {
        return false;
    }
    struct can_frame frame;//create CAN frame
    memset(&frame, 0, sizeof(frame));
    frame.can_id = id;
    frame.can_dlc = 8;
    memcpy(frame.data, data, 8);//8 data bytes->the data that we obtained from can_codec.c

    return write(sock, &frame, sizeof(frame)) == (ssize_t)sizeof(frame);
}