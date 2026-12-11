// Téléchargement HTTP/HTTPS avec les bibliothèques réseau de la PS4 (sceHttp + sceSsl).
// D'après l'exemple « net_http » d'OpenOrbis. Le certificat du serveur EST vérifié (pas de rappel qui l'ignore).
#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include "config.h"
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>
#include "netlog.h"

static int g_httpCtx = -1;

static bool httpInit()
{
    if (g_httpCtx >= 0) return true;
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) { LOG("HTTP modules reseau introuvables"); return false; }
    sceNetInit();
    int net = sceNetPoolCreate("flNet", 64 * 1024, 0);
    int ssl = sceSslInit(512 * 1024);
    int http = sceHttpInit(net, ssl, 512 * 1024);
    LOG("HTTP init : net %x, ssl %x, http %x", net, ssl, http);
    if (net < 0 || ssl < 0 || http < 0) return false;
    g_httpCtx = http;
    return true;
}

// Renvoie le code HTTP (200 = OK) ou un code d'erreur négatif. Écrit dans un .part puis renomme (jamais de fichier à moitié).
static int httpTelecharger(const char *url, const char *dest)
{
    if (!httpInit()) return -1;
    int code = -2, tpl = -1, conn = -1, req = -1;
    int32_t statut = 0;
    char part[400]; snprintf(part, sizeof part, "%s.part", dest);
    tpl = sceHttpCreateTemplate(g_httpCtx, AGENT_HTTP, ORBIS_HTTP_VERSION_1_1, 1);
    if (tpl < 0) { code = tpl; goto fin; }
    conn = sceHttpCreateConnectionWithURL(tpl, url, 1);
    if (conn < 0) { code = conn; goto fin; }
    req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
    if (req < 0) { code = req; goto fin; }
    if ((code = sceHttpSendRequest(req, NULL, 0)) < 0) goto fin;
    if ((code = sceHttpGetStatusCode(req, &statut)) < 0) goto fin;
    code = statut;
    if (statut == 200) {
        FILE *f = fopen(part, "wb");
        if (!f) { code = -3; goto fin; }
        static uint8_t buf[64 * 1024];
        int n;
        while ((n = sceHttpReadData(req, buf, sizeof buf)) > 0) fwrite(buf, 1, n, f);
        fclose(f);
        if (n < 0) { unlink(part); code = n; goto fin; }
        rename(part, dest);
    }
fin:
    if (req >= 0) sceHttpDeleteRequest(req);
    if (conn >= 0) sceHttpDeleteConnection(conn);
    if (tpl >= 0) sceHttpDeleteTemplate(tpl);
    return code;
}
