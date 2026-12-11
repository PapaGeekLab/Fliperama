// Bibliothèques externes compilées dans l'interface :
//  - miniz (MIT) : ouvrir les .zip et calculer les empreintes CRC32 ;
//  - stb_image (domaine public, fourni avec OpenOrbis) : lire les jaquettes PNG/JPG.
#include "miniz.c"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO_WARNINGS
#include <stb/stb_image.h>
