#include "fobos_sdr_streamer_server.h"

//==============================================================================
static void read_samples_callback(float *buf, uint32_t buf_length, struct fobos_sdr_dev_t * dev, void *ctx)
{
    fobos_sdr_streamer_server_t * streamer = (fobos_sdr_streamer_server_t *)ctx;
    int is_scanning = fobos_sdr_is_scanning(dev);
    int channel = fobos_sdr_get_scan_index(dev);
    if ((is_scanning == 1) && (channel == -1))
    {
        return;
    }
    uint32_t chopped_len = 8192;
    if (is_scanning)
    {
        if (buf_length > chopped_len)
        {
            buf_length = chopped_len;
        }
    }
    pthread_mutex_lock(&streamer->queue_mutex);
    if (streamer->queue.len < QUEUE_LEN)
    {
        queue_item_t * item = &streamer->queue.items[streamer->queue.pos_w];
        item->buff_idx = streamer->buff_count;
        size_t data_size = buf_length * 2 * sizeof(float); // complex float
        if (item->data_capacity < data_size)
        {
            item->data = realloc(item->data, data_size);
            if (item->data)
            {
                item->data_capacity = (uint32_t)data_size;
            }
        }
        item->data_size = (uint32_t)data_size;
        memcpy(item->data, buf, data_size);
        item->is_scanning = fobos_sdr_is_scanning(dev);
        item->scan_channel = fobos_sdr_get_scan_index(dev);
        streamer->queue.len++;
        streamer->queue.pos_w = (streamer->queue.pos_w + 1) % QUEUE_LEN;
        pthread_cond_signal(&streamer->queue_cond);
    }
    else
    {
        printf("^"); // overrun !!!
        fflush(stdout);
    }
    pthread_mutex_unlock(&streamer->queue_mutex);
    streamer->buff_count++;
}
//==============================================================================
static int socket_send(SOCKET sock, const char* data, int size, int attempts_count)
{
    int result = 0;
    struct timeval tv;
    fd_set writefds;
    while ((attempts_count > 0) && (size > 0))
    {
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        FD_ZERO(&writefds);
        FD_SET(sock, &writefds);
        //======================================================================
        result = select((int)sock + 1, NULL, &writefds, NULL, &tv);
        //======================================================================
        if (result == 0)
        {
            attempts_count--;
            continue;
        }
        if (result < 0)
        {
            break;
        }
        //======================================================================
        result = send(sock, data, size, 0);
        //======================================================================
        if (result <= 0)
        {
            result = -1;
            break;
        }
        size -= result;
        data += result;
        result = 0;
    }
    return result;
}
//==============================================================================
static int socket_receive(SOCKET sock, char* data, int size, int attempts_count)
{
    int result = -1;
    fd_set readfds;
    struct timeval tv;
    while ((attempts_count > 0) && (size > 0))
    {
        FD_ZERO(&readfds);
        FD_SET(sock, &readfds);
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        //======================================================================
        result = select((int)sock + 1, &readfds, NULL, NULL, &tv);
        //======================================================================
        if (result == 0)
        {
            attempts_count--;
            continue;
        }
        if (result < 0)
        {
            break;
        }
        //======================================================================
        result = recv(sock, data, size, 0);
        //======================================================================
        if (result <= 0)
        {
            result = -1;
            break;
        }
        size -= result;
        data += result;
        result = 0;
    }
    return result;
}
//==============================================================================
static void convert_f32_to_i16(float * src, size_t len, short * dst)
{
    float scales[4] = { 32768.0f, 32768.0f, 32768.0f, 32768.0f };
    for (size_t i = 0; i < len; i += 4)
    {
        dst[0] = (short)(src[0] * scales[0]);
        dst[1] = (short)(src[1] * scales[1]);
        dst[2] = (short)(src[2] * scales[2]);
        dst[3] = (short)(src[3] * scales[3]);
        dst += 4;
        src += 4;
    }
}
//==============================================================================
static void * tcp_send_thread_proc(void * arg)
{
    fobos_sdr_streamer_server_t * streamer = (fobos_sdr_streamer_server_t *)arg;
    uint8_t * send_buff = 0;
    size_t send_buff_cap = 0;
    int r = 0;
    while (streamer->tcp_send_thread_enabled)
    {
        pthread_mutex_lock(&streamer->queue_mutex);
        while (streamer->queue.len == 0 && streamer->tcp_send_thread_enabled)
        {
            r = pthread_cond_wait(&streamer->queue_cond, &streamer->queue_mutex);
        }
        if (!streamer->tcp_send_thread_enabled)
        {
            pthread_mutex_unlock(&streamer->queue_mutex);
            pthread_exit(0);
        }

        queue_item_t * item = &streamer->queue.items[streamer->queue.pos_r];
        size_t header_size = 16;
        size_t len = item->data_size / sizeof(float);

        size_t send_buff_size = len * sizeof(short) + header_size;
        if (send_buff_cap < send_buff_size)
        {
            send_buff = realloc(send_buff, send_buff_size);
            if (send_buff)
            {
                send_buff_cap = send_buff_size;
            }
            else
            {
                send_buff_cap = 0;
                send_buff_size = 0;
            }
        }

        convert_f32_to_i16((float*)item->data, len, (short*)(send_buff + header_size));

        streamer->queue.len--;
        streamer->queue.pos_r = (streamer->queue.pos_r + 1) % QUEUE_LEN;

        pthread_mutex_unlock(&streamer->queue_mutex);

        uint32_t * hdr = (uint32_t *)send_buff;
        hdr[0] = HDR_MAGIC;
        hdr[1] = streamer->send_frame_counter;
        hdr[2] = DATA_SAMPLES_I16;
        hdr[3] = (uint32_t)(send_buff_size - header_size);

        r = socket_send(streamer->client_socket, send_buff, (int)send_buff_size, 10);

        streamer->send_frame_counter++;

        if (r != 0)
        {
            printf("e");
            fflush(stdout);
        }
    }
    free(send_buff);
    pthread_exit(0);
    return NULL;
}
//==============================================================================
static void * fobos_sdr_thread_proc(void * arg)
{
    fobos_sdr_streamer_server_t * streamer = (fobos_sdr_streamer_server_t *)arg;
    int result = fobos_sdr_read_async(streamer->dev, read_samples_callback, streamer, 16, 65536);
    if (result == 0)
    {
        printf("fobos_sdr_read_async - ok!\n");
    }
    else
    {
        printf("fobos_sdr_read_async - error!\n");
    }
    streamer->is_started = 0;
    return NULL;
}
//==============================================================================
void fobos_sdr_streamer_server_run(fobos_sdr_streamer_server_t * streamer, const char * host, const char* port, int * do_exit)
{
    struct fobos_sdr_dev_t* dev = NULL;
    int result = 0;
    char lib_version[INFO_LEN];
    char drv_version[INFO_LEN];
    char serials[256] = { 0 };

    int index = 0; // the device index to open

    char hw_revision[INFO_LEN];
    char fw_version[INFO_LEN];
    char manufacturer[INFO_LEN];
    char product[INFO_LEN];
    char serial[INFO_LEN];

    double freq_list[FOBOS_MAX_FREQS_CNT];
    uint32_t freq_count = 0;

    memset(streamer, 0, sizeof(fobos_sdr_streamer_server_t));

    //==========================================================================
    fobos_sdr_get_api_info(lib_version, drv_version);
    printf("API Info lib: %s drv: %s\n", lib_version, drv_version);

    int count = fobos_sdr_list_devices(serials);  // enumerates all connected devices with serial numbers
    if (count == 0)
    {
        printf("no Fobos SDR (agile) compatible devices found!\n");
        return;
    }

    printf("found devices: %d\n", count);
    char* pserial = strtok(serials, " ");
    for (int i = 0; i < count; i++)
    {
        printf("   sn: %s\n", pserial);
        pserial = strtok(0, " ");
    }

    result = fobos_sdr_open(&dev, index);
    if (result != FOBOS_ERR_OK)
    {
        printf("could not open device! err (%i)\n", result);
        return;
    }

    result = fobos_sdr_get_board_info(dev, hw_revision, fw_version, manufacturer, product, serial);
    if (result != 0)
    {
        printf("fobos_sdr_get_board_info - error!\n");
    }
    else
    {
        printf("board info\n");
        printf("    hw_revision:  %s\n", hw_revision);
        printf("    fw_version:   %s\n", fw_version);
        printf("    manufacturer: %s\n", manufacturer);
        printf("    product:      %s\n", product);
        printf("    serial:       %s\n", serial);
    }
    //==========================================================================
    
    pthread_mutex_init(&streamer->queue_mutex, NULL);
    pthread_cond_init(&streamer->queue_cond, NULL);


    //==========================================================================
#ifdef _WIN32
    WSADATA wsd;
    result = WSAStartup(MAKEWORD(2, 2), &wsd);
    if (result != 0)
    {
        printf("WSAStartup failed with error: %d\n", result);
        return;
    }
#else
    // do nothing
#endif  
    //==========================================================================
    struct sockaddr sockaddr_local;
    SOCKET listen_socket = 0;
    struct addrinfo* addr = NULL;
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;
    //==========================================================================
    if ((strlen(host) == 0) || (strcmp(host, "any") == 0))
    {
        result = getaddrinfo(NULL, port, &hints, &addr);
    }
    else
    {
        result = getaddrinfo(host, port, &hints, &addr);
    }
    //==========================================================================
    if (result != 0)
    {
        printf("getaddrinfo() failed with error: %d\n", result);
//        WSACleanup();
        return;
    }

    memcpy(&sockaddr_local, addr->ai_addr, addr->ai_addrlen);

    struct addrinfo * ai = NULL;
    for (ai = addr; ai != NULL; ai = ai->ai_next)
    {
        //======================================================================
        listen_socket = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        //======================================================================
        if (listen_socket < 0)
        {
            continue;
        }
        //======================================================================
        result = bind(listen_socket, (struct sockaddr *)&sockaddr_local, sizeof(sockaddr_local));
        //======================================================================
        if (result)
        {
            printf("\n");
        }
        else
        {
            break;
        }
    }
    //==========================================================================
    result = listen(listen_socket, SOMAXCONN);
    //==========================================================================
    if (result == SOCKET_ERROR)
    {
        printf("listen failed\n");
        closesocket(listen_socket);
//        WSACleanup();
        return;
    }
    printf("listen...Ok\n");
    //==========================================================================
    while (1)
    {
        if (do_exit && (*do_exit))
        {
            break;
        }
        //======================================================================
        printf("accepting a client socket");
        //======================================================================
        while (1)
        {
            printf(".");
            fflush(stdout);
            //==================================================================
            fd_set readfds;
            FD_ZERO(&readfds);
            FD_SET(listen_socket, &readfds);
            struct timeval tv;
            tv.tv_sec = 1;
            tv.tv_usec = 0;
            //==================================================================
            result = select((int)(listen_socket + 1), &readfds, NULL, NULL, &tv);
            //==================================================================
            if (result)
            {
                printf(".ok\n");
                break;
            }
            if (do_exit && (*do_exit))
            {
                break;
            }
            //==================================================================
        }
        //======================================================================
        if (do_exit && (*do_exit))
        {
            break;
        }
        struct sockaddr_in remote;
        int remote_size = sizeof(remote);
        streamer->client_socket = INVALID_SOCKET;
        //======================================================================
        streamer->client_socket = accept(listen_socket, (struct sockaddr*)&remote, &remote_size);
        //======================================================================
        if (streamer->client_socket == INVALID_SOCKET)
        {
            printf("accept failed\n");
            continue;
        }
        char* addr = inet_ntoa(remote.sin_addr);
        printf("accepting a client socket...Ok from %s\n", addr);
        //======================================================================
        char remhostinfo[NI_MAXHOST];
        char remportinfo[NI_MAXSERV];
        getnameinfo(
            (struct sockaddr*)&remote,
            remote_size,
            remhostinfo,
            NI_MAXHOST,
            remportinfo,
            NI_MAXSERV,
            NI_NUMERICSERV | NI_NUMERICHOST);
        printf("client accepted! %s:%s\n", remhostinfo, remportinfo);
        //======================================================================

        streamer->recv_frame_counter = 0;
        streamer->send_frame_counter = 0;

        pthread_t tcp_send_thread;
        pthread_t fobos_sdr_thread;

        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
        streamer->tcp_send_thread_enabled = 1;
        result = pthread_create(&tcp_send_thread, &attr, tcp_send_thread_proc, streamer);
        pthread_attr_destroy(&attr);
        result = 0;
        //======================================================================
        while (result != -1)
        {
            if (do_exit && (*do_exit))
            {
                break;
            }
            // receiving the header
            unsigned char h = 0;
            result = socket_receive(streamer->client_socket, &h, 1, 10);
            if (result == -1)
            {
                break;
            }
            if (h != (unsigned char)HDR_MAGIC)
            {
                continue;
            }
            result = socket_receive(streamer->client_socket, &h, 1, 10);
            if (h != (unsigned char)(HDR_MAGIC >> 8))
            {
                continue;
            }
            result = socket_receive(streamer->client_socket, &h, 1, 10);
            if (h != (unsigned char)(HDR_MAGIC >> 16))
            {
                continue;
            }
            result = socket_receive(streamer->client_socket, &h, 1, 10);
            if (h != (unsigned char)(HDR_MAGIC >> 24))
            {
                continue;
            }
            // receiving the param idx
            uint32_t cmd_type = 0;
            result = socket_receive(streamer->client_socket, (char*)&cmd_type, 4, 10);
            if (result == -1)
            {
                break;
            }
            double param_val = 0.0;
            result = socket_receive(streamer->client_socket, (char*)&param_val, 8, 10);
            if (result == -1)
            {
                break;
            }
            switch (cmd_type)
            {
                case CMD_OPEN:
                {

                }
                break;
                case CMD_CLOSE:
                {

                }
                break;
                case CMD_START:
                {
                    streamer->dev = dev;
                    if (streamer->is_started == 0)
                    {
                        pthread_attr_t attr;
                        pthread_attr_init(&attr);
                        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
                        streamer->fobos_sdr_thread_enabled = 1;
                        result = pthread_create(&fobos_sdr_thread, &attr, fobos_sdr_thread_proc, streamer);
                        pthread_attr_destroy(&attr);
                    }
                    streamer->is_started = 1;
                }
                break;
                case CMD_STOP:
                {
                    if (streamer->is_started == 1)
                    {
                        result = fobos_sdr_cancel_async(dev);
                        if (result != 0)
                        {
                            printf("fobos_sdr_cancel_async - error!\n");
                        }
                        void *status;
                        pthread_join(fobos_sdr_thread, &status);
                    }
                }
                break;
                case CMD_SET_FREQ:
                {
                    result = fobos_sdr_set_frequency(dev, param_val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_frequency - error!\n");
                    }
                }
                break;
                case CMD_SET_SAMPLERATE:
                {
                    result = fobos_sdr_set_samplerate(dev, param_val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_samplerate - error!\n");
                    }
                }
                break;
                case CMD_SET_LNA:
                {
                    unsigned int val = (unsigned int)param_val;
                    result = fobos_sdr_set_lna_gain(dev, val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_lna_gain - error!\n");
                    }
                }
                break;
                case CMD_SET_VGA:
                {
                    unsigned int val = (unsigned int)param_val;
                    result = fobos_sdr_set_vga_gain(dev, val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_vga_gain - error!\n");
                    }
                }
                break;
                case CMD_SET_DIRECT:
                {
                    unsigned int val = (unsigned int)param_val;
                    result = fobos_sdr_set_direct_sampling(dev, val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_direct_sampling - error!\n");
                    }
                }
                break;
                case CMD_SET_CLK:
                {
                    unsigned int val = (unsigned int)param_val;
                    result = fobos_sdr_set_clk_source(dev, val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_clk_source - error!\n");
                    }
                }
                break;
                case CMD_SET_AUTOBW:
                {
                    result = fobos_sdr_set_auto_bandwidth(dev, param_val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_auto_bandwidth - error!\n");
                    }
                }
                break;
                case CMD_SET_GPO:
                {
                    unsigned int val = (unsigned int)param_val;
                    result = fobos_sdr_set_user_gpo(dev, val);
                    if (result != 0)
                    {
                        printf("fobos_sdr_set_user_gpo - error!\n");
                    }
                }
                break;
                case CMD_ADD_FREQ:
                {
                    if (freq_count < FOBOS_MAX_FREQS_CNT)
                    {
                        freq_list[freq_count] = param_val;
                        freq_count++;
                    }
                }
                break;
                case CMD_START_SCAN:
                {
                    result = fobos_sdr_start_scan(dev, freq_list, freq_count);
                    if (result != 0)
                    {
                        printf("fobos_sdr_start_scan - error!\n");
                    }
                }
                break;
                case CMD_STOP_SCAN:
                {
                    result = fobos_sdr_stop_scan(dev);
                    if (result != 0)
                    {
                        printf("fobos_sdr_start_scan - error!\n");
                    }
                    freq_count = 0;
                }
                break;
            }
        }
        //======================================================================
        printf("client disconnected\n");
        void *status;
        if (streamer->is_started == 1)
        {
            fobos_sdr_cancel_async(dev);
            pthread_join(fobos_sdr_thread, &status);
        }
        freq_count = 0;
        closesocket(streamer->client_socket);
        streamer->tcp_send_thread_enabled = 0;
        pthread_cond_signal(&streamer->queue_cond);
        pthread_join(tcp_send_thread, &status);
    }
    //==========================================================================

    pthread_mutex_destroy(&streamer->queue_mutex);
    pthread_cond_destroy(&streamer->queue_cond);

    fobos_sdr_close(dev);
}
//==============================================================================
