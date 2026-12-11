// Journal : chaque ligne est écrite dans DOSSIER_DATA/log.txt (récupérable par FTP) et, si JOURNAL_RESEAU vaut 1,
// envoyée aussi en UDP (diffusion sur le réseau local, port 18194).
#pragma once
#include "config.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define NETLOG_PORT 18194

static int   g_logSock = -1;
static FILE *g_logFile = NULL;
static struct sockaddr_in g_logAddr;

// mode "w" : nouveau journal ; "a" : on continue (retour du programme relais)
static void netlogInit(const char *mode = "w")
{
    mkdir(DOSSIER_DATA "", 0777);
    g_logFile = fopen(DOSSIER_DATA "/log.txt", mode);

#if JOURNAL_RESEAU
    g_logSock = socket(AF_INET, SOCK_DGRAM, 0);
#endif
    if (g_logSock >= 0) {
        int yes = 1;
        setsockopt(g_logSock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
        memset(&g_logAddr, 0, sizeof g_logAddr);
        g_logAddr.sin_family = AF_INET;
        g_logAddr.sin_port = htons(NETLOG_PORT);
        g_logAddr.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    }
}

static void LOG(const char *fmt, ...)
{
    char buf[512];
    int n = snprintf(buf, sizeof buf, "> ");
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + n, sizeof buf - n - 2, fmt, ap);
    va_end(ap);
    strcat(buf, "\n");

    printf("%s", buf);                                  // console de debug (klog)
    if (g_logFile) { fputs(buf, g_logFile); fflush(g_logFile); }
    if (g_logSock >= 0)
        sendto(g_logSock, buf, strlen(buf), 0, (struct sockaddr *)&g_logAddr, sizeof g_logAddr);
}
