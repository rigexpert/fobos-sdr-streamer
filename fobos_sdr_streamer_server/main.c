#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <signal.h>

#include "fobos_sdr_streamer_server.h"

static fobos_sdr_streamer_server_t streamer;

//==============================================================================
static int do_exit = 0;
//==============================================================================
#ifdef _WIN32
#include <Windows.h>
BOOL WINAPI sighandler(int signum)
{
    if (CTRL_C_EVENT == signum)
    {
        printf("exiting...\n");
        do_exit = 1;
        return TRUE;
    }
    return FALSE;
}
#else
static void sighandler(int signum)
{
    printf("exiting...\n");
    do_exit = 1;
}
#endif
//==============================================================================

int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleCtrlHandler((PHANDLER_ROUTINE)sighandler, TRUE);
#else
    struct sigaction sigact, sigign;
    sigact.sa_handler = sighandler;
    sigemptyset(&sigact.sa_mask);
    sigact.sa_flags = 0;
    sigign.sa_handler = SIG_IGN;
    sigaction(SIGINT, &sigact, NULL);
    sigaction(SIGTERM, &sigact, NULL);
    sigaction(SIGQUIT, &sigact, NULL);
    sigaction(SIGPIPE, &sigign, NULL);
#endif

    printf("fobos sdr streamer app\n");
    printf("machine: x%d\n", (int)sizeof(void*)*8);
    for(int i = 0; i < argc; i++)
    {
        printf("arg[%d]=%s\n", i, argv[i]);    
    }

    char * host = 0;
    char * port = 0;
    if (argc == 2)
    {
        char * p = strchr(argv[1], ':');
        *p = 0;
        host = argv[1];
        port = p + 1;
    }
    else if (argc == 3)
    {
        host = argv[1];
        port = argv[2];
    }
    else
    {
        printf("usage: %s [host] [port]\n or [host:port]\n", argv[0]);
        return 1;
    }

    fobos_sdr_streamer_server_run(&streamer, host, port, &do_exit);


#ifdef _WIN32
    system("pause");
#endif

    return 0;
}
//==============================================================================
