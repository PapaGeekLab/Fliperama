// SystemService.h de la toolchain PacBrew (Linux) a une accolade en trop hors de sa garde :
// il casse la compilation s'il est inclus deux fois. Ce fichier garantit une seule inclusion.
#pragma once
#include <orbis/SystemService.h>
