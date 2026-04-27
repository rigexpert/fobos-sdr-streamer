#pragma once

#include <stdint.h>
#include <stdio.h>
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <WS2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#pragma warning(disable: 4996)
#include <Windows.h>
#define HAVE_STRUCT_TIMESPEC
#pragma comment(lib, "pthreadVC2.lib")
#pragma comment(lib, "fobos_sdr.lib")
#else
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <netinet/in.h>
#include <fcntl.h>
#define SOCKET int
#define closesocket close
#define SOCKADDR struct sockaddr
#define SOCKET_ERROR -1
#define INVALID_SOCKET -1
#endif

#define HDR_MAGIC           0x12B13CAA
#define CMD_OPEN            0xCE000000
#define CMD_CLOSE           0xCE000001
#define CMD_START           0xCE000010
#define CMD_STOP            0xCE000011
#define CMD_SET_FREQ        0xCE000201
#define CMD_SET_SAMPLERATE  0xCE000202
#define CMD_SET_LNA         0xCE000203
#define CMD_SET_VGA         0xCE000204
#define CMD_SET_DIRECT      0xCE000205
#define CMD_SET_CLK         0xCE000206
#define CMD_SET_AUTOBW      0xCE000207
#define CMD_SET_GPO         0xCE000208

#define CMD_ADD_FREQ        0xCE000301
#define CMD_START_SCAN      0xCE000302
#define CMD_STOP_SCAN       0xCE000303

#define DATA_INFO_TXT       0xA0000000
#define DATA_SAMPLES_I16    0xB0000016

#include <pthread.h>
#include <fobos_sdr.h>

typedef struct
{
    uint32_t buff_idx;
    int is_scanning;
    int scan_channel;
    void * data;
    uint32_t data_capacity;
    uint32_t data_size;
} queue_item_t;

#define QUEUE_LEN               64

typedef struct
{
    queue_item_t items[QUEUE_LEN];
    size_t pos_w;
    size_t pos_r;
    size_t len;
} queue_t;

typedef struct
{
    struct fobos_sdr_dev_t * dev;
    int is_started;
    uint32_t buff_count;
    SOCKET client_socket;
    int tcp_send_thread_enabled;
    int fobos_sdr_thread_enabled;
    queue_t queue;
    pthread_mutex_t queue_mutex;
    pthread_cond_t queue_cond;
    uint32_t recv_frame_counter;
    uint32_t send_frame_counter;
} fobos_sdr_streamer_server_t;


#define INFO_LEN                64


void fobos_sdr_streamer_server_run(fobos_sdr_streamer_server_t * streamer, const char * host, const char* port, int * do_exit);

