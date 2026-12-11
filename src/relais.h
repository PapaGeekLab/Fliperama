// Passage de relais entre programmes du même PKG (interface -> émulateur -> interface).
// sceSystemServiceLoadExec remplace tout le processus par un autre exécutable de /app0.
// Un appel réussi ne revient jamais.
#pragma once
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include "sysservice.h"
#include "netlog.h"

static void passerLaMain(const char *programme, const char *argument)
{
    int m = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    LOG("RELAIS module SystemService : code %x", m);
    const char *args[] = { argument, NULL };
    LOG("RELAIS LoadExec(%s, \"%s\") ...", programme, argument);
    int rc = sceSystemServiceLoadExec(programme, args);
    LOG("RELAIS ECHEC : LoadExec a rendu la main (code %x)", rc);   // ne devrait jamais s'afficher
}

// Cherche un argument qui commence par « prefixe » ; renvoie la suite ou NULL
static const char *chercherArg(int argc, char **argv, const char *prefixe)
{
    size_t n = strlen(prefixe);
    for (int i = 0; i < argc; i++)
        if (argv[i] && strncmp(argv[i], prefixe, n) == 0) return argv[i] + n;
    return NULL;
}

static void journaliserArgs(const char *qui, int argc, char **argv)
{
    LOG("RELAIS %s : argc=%d", qui, argc);
    for (int i = 0; i < argc && i < 8; i++) LOG("RELAIS %s : argv[%d] = \"%s\"", qui, i, argv[i] ? argv[i] : "(null)");
}
