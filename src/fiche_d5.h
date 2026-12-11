// D5 — Fiche du jeu (Carré dans l'écran des jeux) : grande jaquette, année, joueurs, genre, développeur, éditeur
// (base libretro « metadat », CC-BY-SA, fabriquée par atelier/make-infos.sh), et pour le profil actuel :
// temps de jeu, nombre de parties, dernière partie (<dossier de données>/temps.txt, compté au retour d'un jeu).
// À inclure dans navigateur_d4.h (utilise nomDuJeu, dessinerJaquetteCadre, couleurConsole).
#pragma once
#include <time.h>

// ---------- Infos des jeux ----------
struct InfosJeu { const char *nom, *annee, *joueurs, *genre, *dev, *editeur; };
static InfosJeu *g_infos = NULL;
static int g_nbInfos = 0;
static char g_infosConsole[16] = "";
static int compInfos(const void *a, const void *b) { return strcmp(((const InfosJeu *)a)->nom, ((const InfosJeu *)b)->nom); }

static void chargerInfos(const char *console)
{
    if (strcmp(g_infosConsole, console) == 0) return;
    snprintf(g_infosConsole, sizeof g_infosConsole, "%s", console);
    g_nbInfos = 0; free(g_infos); g_infos = NULL;     // (le texte de la console précédente reste en mémoire : 1 à 2 Mo)
    char fichier[96]; snprintf(fichier, sizeof fichier, "/app0/db/%s-infos.txt", console);
    FILE *f = fopen(fichier, "rb");
    if (!f) { LOG("D5 pas d'infos : %s", fichier); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *texte = (char *)malloc(n + 1);
    n = (long)fread(texte, 1, n, f); texte[n] = 0; fclose(f);
    int lignes = 1; for (long i = 0; i < n; i++) if (texte[i] == '\n') lignes++;
    g_infos = (InfosJeu *)calloc(lignes, sizeof(InfosJeu));
    for (char *p = texte; *p;) {
        char *fin = strchr(p, '\n'); if (fin) *fin = 0;
        const char *champs[6] = { "", "", "", "", "", "" };
        char *q = p;
        for (int k = 0; k < 6 && q; k++) { champs[k] = q; char *t = strchr(q, '\t'); if (t) { *t = 0; q = t + 1; } else q = NULL; }
        if (*champs[0]) g_infos[g_nbInfos++] = { champs[0], champs[1], champs[2], champs[3], champs[4], champs[5] };
        if (!fin) break; p = fin + 1;
    }
    qsort(g_infos, g_nbInfos, sizeof(InfosJeu), compInfos);
    LOG("D5 infos %s : %d fiches", console, g_nbInfos);
}

static const InfosJeu *infosDe(const char *nomNoIntro)
{
    if (!g_nbInfos || !nomNoIntro[0]) return NULL;
    InfosJeu cle = { nomNoIntro };
    return (const InfosJeu *)bsearch(&cle, g_infos, g_nbInfos, sizeof(InfosJeu), compInfos);
}

// Genres de la base (anglais) → français
static const char *genreFr(const char *g)
{
    static const char *T[][2] = {
        { "Lightgun", "Tir au pistolet" }, { "Platform", "Plateformes" }, { "Role-playing", "Jeu de rôle" },
        { "Shoot'em", "Shoot'em up" }, { "Shooter", "Tir" }, { "Beat'em", "Beat'em up" }, { "Fighting", "Combat" },
        { "Racing", "Course" }, { "Driving", "Course" }, { "Sports", "Sport" }, { "Puzzle", "Réflexion" },
        { "Adventure", "Aventure" }, { "Strategy", "Stratégie" }, { "Simulation", "Simulation" },
        { "Board", "Jeu de société" }, { "Card", "Jeu de cartes" }, { "Casino", "Casino" }, { "Pinball", "Flipper" },
        { "Educational", "Éducatif" }, { "Music", "Musique" }, { "Quiz", "Quiz" }, { "Compilation", "Compilation" },
        { "Action", "Action" },
    };
    for (auto &t : T) if (strstr(g, t[0])) return t[1];
    return g;
}

// ---------- Temps de jeu par profil ----------
struct Partie { int profil, console; char fichier[160]; long secondes, derniere; int parties; };
static Partie g_parties[512];
static int g_nbParties = -1;
static const char *FICHIER_TEMPS = DOSSIER_DATA "/temps.txt";

static void chargerTemps()
{
    if (g_nbParties >= 0) return;
    g_nbParties = 0;
    FILE *f = fopen(FICHIER_TEMPS, "r");
    char l[300];
    while (f && fgets(l, sizeof l, f) && g_nbParties < 512) {
        Partie &p = g_parties[g_nbParties];
        char *champ[6]; int k = 0;
        for (char *q = l; k < 6 && q; k++) { champ[k] = q; char *t = strchr(q, '|'); if (t) { *t = 0; q = t + 1; } else q = NULL; }
        if (k < 6) continue;
        p.profil = atoi(champ[0]); p.console = atoi(champ[1]);
        snprintf(p.fichier, sizeof p.fichier, "%s", champ[2]);
        p.secondes = atol(champ[3]); p.parties = atoi(champ[4]); p.derniere = atol(champ[5]);
        g_nbParties++;
    }
    if (f) fclose(f);
}

static Partie *partieDe(int profil, int console, const char *fichier)
{
    chargerTemps();
    for (int i = 0; i < g_nbParties; i++)
        if (g_parties[i].profil == profil && g_parties[i].console == console && strcmp(g_parties[i].fichier, fichier) == 0) return &g_parties[i];
    return NULL;
}

// Appelé au retour d'un jeu
static void ajouterPartie(int profil, int console, const char *fichier, long debut)
{
    long maintenant = (long)time(NULL), duree = maintenant - debut;
    if (debut <= 0 || duree < 0 || duree > 24 * 3600 || !fichier[0]) { LOG("D5 duree de partie ignoree (%ld s)", duree); return; }
    Partie *p = partieDe(profil, console, fichier);
    if (!p && g_nbParties < 512) {
        p = &g_parties[g_nbParties++];
        memset(p, 0, sizeof *p);
        p->profil = profil; p->console = console; snprintf(p->fichier, sizeof p->fichier, "%s", fichier);
    }
    if (!p) return;
    p->secondes += duree; p->parties++; p->derniere = maintenant;
    if (FILE *f = fopen(FICHIER_TEMPS, "w")) {
        for (int i = 0; i < g_nbParties; i++) {
            const Partie &q = g_parties[i];
            fprintf(f, "%d|%d|%s|%ld|%d|%ld\n", q.profil, q.console, q.fichier, q.secondes, q.parties, q.derniere);
        }
        fclose(f);
    }
    LOG("D5 partie : profil %d, %s, %ld s (total %ld s, %d parties)", profil, fichier, duree, p->secondes, p->parties);
}

static void dureeEnTexte(long s, char *out, size_t n)
{
    if (s < 60) snprintf(out, n, "moins d'une minute");
    else if (s < 3600) snprintf(out, n, "%ld min", s / 60);
    else snprintf(out, n, "%ld h %02ld min", s / 3600, (s % 3600) / 60);
}

// ---------- D6 : favoris par profil (<dossier de données>/favoris.txt : profil|console|fichier) ----------
struct Favori { int profil, console; char fichier[160]; };
static Favori g_favoris[512];
static int g_nbFavoris = -1;
static const char *FICHIER_FAVORIS = DOSSIER_DATA "/favoris.txt";
static int profilActuel() { return g_nbProfils ? g_profil : 0; }

static void chargerFavoris()
{
    if (g_nbFavoris >= 0) return;
    g_nbFavoris = 0;
    FILE *f = fopen(FICHIER_FAVORIS, "r");
    char l[300];
    while (f && fgets(l, sizeof l, f) && g_nbFavoris < 512) {
        size_t n = strlen(l); while (n && (l[n - 1] == '\n' || l[n - 1] == '\r')) l[--n] = 0;
        char *a = strchr(l, '|'); if (!a) continue;
        char *b = strchr(a + 1, '|'); if (!b || !b[1]) continue;
        Favori &v = g_favoris[g_nbFavoris++];
        v.profil = atoi(l); v.console = atoi(a + 1);
        snprintf(v.fichier, sizeof v.fichier, "%s", b + 1);
    }
    if (f) fclose(f);
    LOG("D6 %d favori(s)", g_nbFavoris);
}

static int chercherFavori(const char *fichier)
{
    chargerFavoris();
    for (int k = 0; k < g_nbFavoris; k++)
        if (g_favoris[k].profil == profilActuel() && g_favoris[k].console == g_console && strcmp(g_favoris[k].fichier, fichier) == 0) return k;
    return -1;
}
static bool estFavori(const char *fichier) { return chercherFavori(fichier) >= 0; }

static void basculerFavori(const char *fichier)
{
    int k = chercherFavori(fichier);
    if (k >= 0) g_favoris[k] = g_favoris[--g_nbFavoris];
    else if (g_nbFavoris < 512) {
        Favori &v = g_favoris[g_nbFavoris++];
        v.profil = profilActuel(); v.console = g_console; snprintf(v.fichier, sizeof v.fichier, "%s", fichier);
    } else return;
    if (FILE *f = fopen(FICHIER_FAVORIS, "w")) {
        for (int i = 0; i < g_nbFavoris; i++) fprintf(f, "%d|%d|%s\n", g_favoris[i].profil, g_favoris[i].console, g_favoris[i].fichier);
        fclose(f);
    }
    LOG("D6 favori %s : %s", k >= 0 ? "retire" : "ajoute", fichier);
}

// ---------- D8 : jeux autorisés aux enfants (<dossier de données>/autorises.txt : console|fichier) ----------
// Un adulte autorise un jeu depuis sa fiche (R1) ; un profil enfant ne voit que ces jeux.
struct Autorise { int console; char fichier[160]; };
static Autorise g_autorises[1024];
static int g_nbAutorises = -1;
static const char *FICHIER_AUTORISES = DOSSIER_DATA "/autorises.txt";
static bool profilEnfant() { return g_nbProfils && g_profils[g_profil].enfant; }

static void chargerAutorises()
{
    if (g_nbAutorises >= 0) return;
    g_nbAutorises = 0;
    FILE *f = fopen(FICHIER_AUTORISES, "r");
    char l[300];
    while (f && fgets(l, sizeof l, f) && g_nbAutorises < 1024) {
        size_t n = strlen(l); while (n && (l[n - 1] == '\n' || l[n - 1] == '\r')) l[--n] = 0;
        char *a = strchr(l, '|'); if (!a || !a[1]) continue;
        Autorise &v = g_autorises[g_nbAutorises++];
        v.console = atoi(l); snprintf(v.fichier, sizeof v.fichier, "%s", a + 1);
    }
    if (f) fclose(f);
    LOG("D8 %d jeu(x) autorise(s) aux enfants", g_nbAutorises);
}
static int chercherAutorise(const char *fichier)
{
    chargerAutorises();
    for (int k = 0; k < g_nbAutorises; k++)
        if (g_autorises[k].console == g_console && strcmp(g_autorises[k].fichier, fichier) == 0) return k;
    return -1;
}
static bool estAutorise(const char *fichier) { return chercherAutorise(fichier) >= 0; }
static void basculerAutorise(const char *fichier)
{
    int k = chercherAutorise(fichier);
    if (k >= 0) g_autorises[k] = g_autorises[--g_nbAutorises];
    else if (g_nbAutorises < 1024) {
        Autorise &v = g_autorises[g_nbAutorises++];
        v.console = g_console; snprintf(v.fichier, sizeof v.fichier, "%s", fichier);
    } else return;
    if (FILE *f = fopen(FICHIER_AUTORISES, "w")) {
        for (int i = 0; i < g_nbAutorises; i++) fprintf(f, "%d|%s\n", g_autorises[i].console, g_autorises[i].fichier);
        fclose(f);
    }
    LOG("D8 jeu %s aux enfants : %s", k >= 0 ? "retire" : "autorise", fichier);
}

// Étoile pixel (favori)
static const char *SPRITE_ETOILE[] = {
    ".....k.....",
    "....kyk....",
    "....kyk....",
    "kkkkyyykkkk",
    "kyyyyyyyyyk",
    ".kyyyyyyyk.",
    "..kyyyyyk..",
    "..kyyyyyk..",
    ".kyyykyyyk.",
    ".kyk...kyk.",
    ".kk.....kk.",
};
static Image g_etoile;
static void preparerEtoile() { if (!g_etoile.px) spritePixel(g_etoile, SPRITE_ETOILE, sizeof SPRITE_ETOILE / sizeof *SPRITE_ETOILE, 0); }

// ---------- L'écran ----------
// Renvoie true si on a appuyé sur X (jouer), false pour Rond (retour). Triangle : favori oui / non.
static bool ficheJeu(int &frame, int sel)
{
    static const char *NOMS_DB[] = { "", "nes" };
    if (g_console == 1) chargerInfos(NOMS_DB[1]);
    const InfosJeu *inf = g_console == 1 && g_info[sel].etat == 1 ? infosDe(g_info[sel].nom) : NULL;
    const Partie *p = g_nbProfils ? partieDe(g_profil, g_console, g_jeux[sel]) : NULL;
    char nom[200]; nomDuJeu(sel, nom, sizeof nom);
    uint32_t col = couleurConsole(g_console);

    // lignes d'informations
    char lignes[8][200]; int nb = 0;
    if (inf && inf->annee[0]) snprintf(lignes[nb++], 200, "Année : %s", inf->annee);
    if (inf && inf->joueurs[0]) {
        int j = atoi(inf->joueurs);
        snprintf(lignes[nb++], 200, j <= 1 ? "Joueurs : 1" : "Joueurs : 1 à %d", j);
    }
    if (inf && inf->genre[0]) snprintf(lignes[nb++], 200, "Genre : %s", genreFr(inf->genre));
    if (inf && inf->dev[0]) snprintf(lignes[nb++], 200, "Développeur : %s", inf->dev);
    if (inf && inf->editeur[0]) snprintf(lignes[nb++], 200, "Éditeur : %s", inf->editeur);
    if (!nb) snprintf(lignes[nb++], 200, g_console == 1 ? "Pas encore d'informations sur ce jeu" : "Informations GameCube : à venir");

    char temps[3][200]; int nt = 0;
    const char *qui = g_nbProfils ? g_profils[g_profil].nom : "";
    if (p && p->parties) {
        char d[64]; dureeEnTexte(p->secondes, d, sizeof d);
        snprintf(temps[nt++], 200, "Temps de jeu : %s", d);
        snprintf(temps[nt++], 200, "%d partie%s", p->parties, p->parties > 1 ? "s" : "");
        time_t t = (time_t)p->derniere; struct tm *tm = localtime(&t);
        if (tm) snprintf(temps[nt++], 200, "Dernière partie : %02d/%02d/%04d", tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900);
    } else snprintf(temps[nt++], 200, "Pas encore joué");

    jouer(g_sonPage);
    uint32_t prev = 0xFFFFFFFF;
    for (int f = 0;; f++) {
        OrbisPadData pd; scePadReadState(g_pad, &pd);
        uint32_t appui = pd.buttons & ~prev; prev = pd.buttons;
        if (appui & ORBIS_PAD_BUTTON_CROSS) return true;
        if (appui & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_SQUARE)) { jouer(g_sonRetour); return false; }
        if (appui & ORBIS_PAD_BUTTON_TRIANGLE) { basculerFavori(g_jeux[sel]); jouer(estFavori(g_jeux[sel]) ? g_sonValider : g_sonRetour); }
        if ((appui & ORBIS_PAD_BUTTON_R1) && !profilEnfant()) { basculerAutorise(g_jeux[sel]); jouer(estAutorise(g_jeux[sel]) ? g_sonValider : g_sonRetour); }
        demanderJaquettes(g_posVue[sel] >= 0 ? g_posVue[sel] : 0, 0, 0);
        int op = (int)(256 * lisse(f / 12.0f));

        fondChateau(205);
        dessinerJaquetteCadre(sel, 110, 140, 620, 820, op);
        int x = 820, y = 200;
        Police &pt = largeurTexte(g_pTitre, nom) <= W - x - 80 ? g_pTitre : g_pMoyen;
        texte(pt, nom, x, y + 40, 0xFFFFFF, op);
        rect(x, y + 80, 160, 6, col, op);
        if (estFavori(g_jeux[sel])) {
            image(g_etoile, x + 190, y + 66, 33, 33, op);
            texte(g_pPetit, "Favori", x + 234, y + 94, 0xFFD23C, op);
        }
        if (estAutorise(g_jeux[sel])) {                                     // D8
            cercle(x + 400, y + 83, 14, 0x3FD080, op);
            texte(g_pPetit, "Autorisé aux enfants", x + 424, y + 94, 0x7FE8A8, op);
        }
        y += 170;
        for (int i = 0; i < nb; i++, y += 58) texte(g_pMoyen, lignes[i], x, y, 0xE0E4F4, op);
        y += 30;
        if (g_nbProfils) {
            const Profil &pr = g_profils[g_profil];
            cercle(x + 16, y - 16, 16, pr.couleur, op);
            texte(g_pMoyen, qui, x + 48, y, 0xFFFFFF, op);
            y += 58;
            for (int i = 0; i < nt; i++, y += 50) texte(g_pPetit, temps[i], x + 48, y, 0xC8CCE0, op);
        }
        char fic[220]; snprintf(fic, sizeof fic, "Fichier : %s", g_jeux[sel]);
        texte(g_pPetit, fic, x, H - 115, 0x8890B0, op);
        char aide[200];
        snprintf(aide, sizeof aide, "X : jouer   —   Triangle : %s   —   %sRond : retour",
                 estFavori(g_jeux[sel]) ? "retirer des favoris" : "ajouter aux favoris",
                 profilEnfant() ? "" : estAutorise(g_jeux[sel]) ? "R1 : retirer aux enfants   —   " : "R1 : autoriser aux enfants   —   ");
        texteCentre(g_pPetit, aide, H - 45, 0xB8C0E0, op);
        presenter(++frame);
    }
}
