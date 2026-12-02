/* ============================================================
 * primitives.c —— 内建函数（全部以法语命名）
 *
 * 覆盖：输出输入、类型转换、文本、列表、字典、数学、
 *       时间、文件、JSON、编码。
 * ============================================================ */

/* Déclarations POSIX (getcwd, nanosleep, strptime, mkdir, opendir…),
 * nécessaires pour les primitives de fichiers et de modules. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "primitives.h"

#include "empreinte.h"
#include "interpreteur.h"
#include "json.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <dirent.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
#else
#include <direct.h>
#include <windows.h>
#endif
#include <sys/stat.h>

/* ------------------------------------------------------------------
 * 辅助
 * ------------------------------------------------------------------ */
static bool exiger_texte(Valeur *v, Position pos, const char *nom)
{
    if (v->type != V_TEXTE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« %s » attend une chaîne, mais reçoit %s.",
                        nom, nom_type_valeur(v));
        return false;
    }
    return true;
}

static bool exiger_nombre(Valeur *v, Position pos, const char *nom)
{
    if (v->type != V_NOMBRE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« %s » attend un nombre, mais reçoit %s.",
                        nom, nom_type_valeur(v));
        return false;
    }
    return true;
}

static bool exiger_entier(Valeur *v, Position pos, const char *nom)
{
    if (v->type != V_NOMBRE || !v->comme.texte.entier) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« %s » attend un entier, mais reçoit %s.",
                        nom, nom_type_valeur(v));
        return false;
    }
    return true;
}

static bool exiger_liste(Valeur *v, Position pos, const char *nom)
{
    if (v->type != V_LISTE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« %s » attend une liste, mais reçoit %s.",
                        nom, nom_type_valeur(v));
        return false;
    }
    return true;
}

static bool exiger_dictionnaire(Valeur *v, Position pos, const char *nom)
{
    if (v->type != V_DICTIONNAIRE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "« %s » attend un dictionnaire, mais reçoit %s.",
                        nom, nom_type_valeur(v));
        return false;
    }
    return true;
}

static char *texte_de(Valeur *v)
{
    return valeur_vers_texte(v);
}

/* ------------------------------------------------------------------
 * 输出 / 输入 / 类型
 * ------------------------------------------------------------------ */
static Valeur nat_afficher(Valeur *args, int n, Position pos)
{
    (void)n;
    (void)pos;
    valeur_afficher(stdout, &args[0]);
    fputc('\n', stdout);
    fflush(stdout);
    return valeur_rien();
}

static Valeur nat_saisir(Valeur *args, int n, Position pos)
{
    char tampon[4096];

    (void)n;
    if (!exiger_texte(&args[0], pos, "saisir")) {
        return valeur_rien();
    }
    fputs(args[0].comme.texte.donnees, stdout);
    fflush(stdout);
    if (fgets(tampon, sizeof tampon, stdin) == NULL) {
        return valeur_texte("", 0);
    }
    {
        size_t l = strlen(tampon);
        while (l > 0 && (tampon[l - 1] == '\n' || tampon[l - 1] == '\r')) {
            tampon[--l] = '\0';
        }
        return valeur_texte(tampon, l);
    }
}

static Valeur nat_longueur(Valeur *args, int n, Position pos)
{
    (void)n;
    switch (args[0].type) {
    case V_TEXTE:
        return valeur_nombre((double)utf8_longueur(args[0].comme.texte.donnees), true);
    case V_LISTE:
        return valeur_nombre((double)liste_taille(args[0].comme.objet), true);
    case V_DICTIONNAIRE:
        return valeur_nombre((double)dictionnaire_taille(args[0].comme.objet), true);
    default:
        erreur_signaler(ERREUR_TYPE, pos,
                        "« longueur » attend une chaîne, une liste ou un "
                        "dictionnaire, mais reçoit %s.", nom_type_valeur(&args[0]));
        return valeur_rien();
    }
}

static Valeur nat_type_de(Valeur *args, int n, Position pos)
{
    (void)n;
    (void)pos;
    return valeur_texte_copie(nom_type_valeur(&args[0]));
}

static Valeur nat_en_entier(Valeur *args, int n, Position pos)
{
    (void)n;
    if (args[0].type == V_NOMBRE) {
        return valeur_nombre(trunc(args[0].comme.nombre), true);
    }
    if (args[0].type == V_TEXTE) {
        char *fin = NULL;
        double v = strtod(args[0].comme.texte.donnees, &fin);
        if (fin != NULL && *fin == '\0') {
            return valeur_nombre(trunc(v), true);
        }
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« en_entier » ne peut pas convertir « %s » en entier.",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    erreur_signaler(ERREUR_TYPE, pos,
                    "« en_entier » attend un nombre ou une chaîne, mais reçoit %s.",
                    nom_type_valeur(&args[0]));
    return valeur_rien();
}

static Valeur nat_en_decimal(Valeur *args, int n, Position pos)
{
    (void)n;
    if (args[0].type == V_NOMBRE) {
        return valeur_nombre(args[0].comme.nombre, false);
    }
    if (args[0].type == V_TEXTE) {
        char *copie = strdup(args[0].comme.texte.donnees);
        char *fin = NULL;
        double v;

        for (char *p = copie; *p; p++) {
            if (*p == ',') {
                *p = '.';
            }
        }
        v = strtod(copie, &fin);
        if (fin != NULL && *fin == '\0') {
            free(copie);
            return valeur_nombre(v, false);
        }
        free(copie);
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« en_décimal » ne peut pas convertir « %s » en décimal.",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    erreur_signaler(ERREUR_TYPE, pos,
                    "« en_décimal » attend un nombre ou une chaîne, mais reçoit %s.",
                    nom_type_valeur(&args[0]));
    return valeur_rien();
}

static Valeur nat_en_texte(Valeur *args, int n, Position pos)
{
    char *texte;

    (void)n;
    (void)pos;
    texte = texte_de(&args[0]);
    {
        Valeur v = valeur_texte_copie(texte ? texte : "");
        free(texte);
        return v;
    }
}

/* ------------------------------------------------------------------
 * 文本
 * ------------------------------------------------------------------ */
static Valeur nat_majuscules(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_texte(&args[0], pos, "majuscules")) {
        return valeur_rien();
    }
    {
        char *copie = strdup(args[0].comme.texte.donnees);
        for (char *p = copie; *p; p++) {
            *p = (char)toupper((unsigned char)*p);
        }
        {
            Valeur v = valeur_texte_copie(copie);
            free(copie);
            return v;
        }
    }
}

static Valeur nat_minuscules(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_texte(&args[0], pos, "minuscules")) {
        return valeur_rien();
    }
    {
        char *copie = strdup(args[0].comme.texte.donnees);
        for (char *p = copie; *p; p++) {
            *p = (char)tolower((unsigned char)*p);
        }
        {
            Valeur v = valeur_texte_copie(copie);
            free(copie);
            return v;
        }
    }
}

static Valeur nat_eplucher(Valeur *args, int n, Position pos)
{
    const char *debut;
    const char *fin;

    (void)n;
    if (!exiger_texte(&args[0], pos, "éplucher")) {
        return valeur_rien();
    }
    debut = args[0].comme.texte.donnees;
    while (*debut && isspace((unsigned char)*debut)) {
        debut++;
    }
    fin = debut + strlen(debut);
    while (fin > debut && isspace((unsigned char)fin[-1])) {
        fin--;
    }
    return valeur_texte(debut, (size_t)(fin - debut));
}

static Valeur nat_decouper(Valeur *args, int n, Position pos)
{
    Valeur liste;

    (void)n;
    if (!exiger_texte(&args[0], pos, "découper") ||
        !exiger_texte(&args[1], pos, "découper")) {
        return valeur_rien();
    }
    liste = valeur_liste();
    if (args[1].comme.texte.longueur == 0) {
        const char *s = args[0].comme.texte.donnees;
        size_t longueur = utf8_longueur(s);
        for (size_t i = 0; i < longueur; i++) {
            size_t a = utf8_octets(s, i);
            size_t b = utf8_octets(s, i + 1);
            liste_ajouter(liste.comme.objet, valeur_texte(s + a, b - a));
        }
        return liste;
    }
    {
        const char *s = args[0].comme.texte.donnees;
        const char *sep = args[1].comme.texte.donnees;
        size_t lsep = args[1].comme.texte.longueur;
        const char *courant = s;

        for (;;) {
            const char *trouve = strstr(courant, sep);
            if (trouve == NULL) {
                liste_ajouter(liste.comme.objet,
                              valeur_texte(courant, strlen(courant)));
                break;
            }
            liste_ajouter(liste.comme.objet,
                          valeur_texte(courant, (size_t)(trouve - courant)));
            courant = trouve + lsep;
        }
    }
    return liste;
}

static Valeur nat_decouper_lignes(Valeur *args, int n, Position pos)
{
    Valeur liste = valeur_liste();
    const char *s;
    const char *courant;

    (void)n;
    if (!exiger_texte(&args[0], pos, "découper_lignes")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    courant = s;
    for (;;) {
        const char *nl = strchr(courant, '\n');
        if (nl == NULL) {
            liste_ajouter(liste.comme.objet,
                          valeur_texte(courant, strlen(courant)));
            break;
        }
        {
            size_t l = (size_t)(nl - courant);
            if (l > 0 && courant[l - 1] == '\r') {
                l--;
            }
            liste_ajouter(liste.comme.objet, valeur_texte(courant, l));
        }
        courant = nl + 1;
    }
    return liste;
}

static Valeur nat_remplacer(Valeur *args, int n, Position pos)
{
    const char *s;
    const char *ancien;
    const char *nouveau;
    size_t l_ancien;
    size_t l_nouveau;
    size_t capacite;
    char *resultat;
    size_t longueur = 0;
    const char *courant;

    (void)n;
    if (!exiger_texte(&args[0], pos, "remplacer") ||
        !exiger_texte(&args[1], pos, "remplacer") ||
        !exiger_texte(&args[2], pos, "remplacer")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    ancien = args[1].comme.texte.donnees;
    nouveau = args[2].comme.texte.donnees;
    l_ancien = args[1].comme.texte.longueur;
    l_nouveau = args[2].comme.texte.longueur;

    if (l_ancien == 0) {
        return valeur_texte_copie(s);
    }

    capacite = strlen(s) + 1;
    resultat = malloc(capacite);
    if (resultat == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }

    courant = s;
    for (;;) {
        const char *trouve = strstr(courant, ancien);
        size_t morceau;
        if (trouve == NULL) {
            morceau = strlen(courant);
        } else {
            morceau = (size_t)(trouve - courant);
        }
        if (longueur + morceau + l_nouveau + 1 > capacite) {
            capacite = (longueur + morceau + l_nouveau + 1) * 2;
            resultat = realloc(resultat, capacite);
            if (resultat == NULL) {
                erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
                return valeur_rien();
            }
        }
        memcpy(resultat + longueur, courant, morceau);
        longueur += morceau;
        if (trouve == NULL) {
            break;
        }
        memcpy(resultat + longueur, nouveau, l_nouveau);
        longueur += l_nouveau;
        courant = trouve + l_ancien;
    }
    resultat[longueur] = '\0';
    {
        Valeur v = valeur_texte(resultat, longueur);
        free(resultat);
        return v;
    }
}

static Valeur nat_contient(Valeur *args, int n, Position pos)
{
    (void)n;
    if (args[0].type == V_TEXTE && args[1].type == V_TEXTE) {
        return valeur_booleen(strstr(args[0].comme.texte.donnees,
                                     args[1].comme.texte.donnees) != NULL);
    }
    if (args[0].type == V_LISTE) {
        for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
            Valeur e = liste_obtenir(args[0].comme.objet, i);
            bool egal = valeur_egale(&e, &args[1]);
            valeur_liberer(&e);
            if (egal) {
                return valeur_booleen(true);
            }
        }
        return valeur_booleen(false);
    }
    if (args[0].type == V_DICTIONNAIRE && args[1].type == V_TEXTE) {
        return valeur_booleen(
            dictionnaire_chercher(args[0].comme.objet,
                                  args[1].comme.texte.donnees) != NULL);
    }
    erreur_signaler(ERREUR_TYPE, pos,
                    "« contient » attend une chaîne, une liste ou un dictionnaire.");
    return valeur_rien();
}

static Valeur nat_commence_par(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_texte(&args[0], pos, "commence_par") ||
        !exiger_texte(&args[1], pos, "commence_par")) {
        return valeur_rien();
    }
    return valeur_booleen(
        strncmp(args[0].comme.texte.donnees, args[1].comme.texte.donnees,
                args[1].comme.texte.longueur) == 0);
}

static Valeur nat_finit_par(Valeur *args, int n, Position pos)
{
    size_t la;
    size_t lb;

    (void)n;
    if (!exiger_texte(&args[0], pos, "finit_par") ||
        !exiger_texte(&args[1], pos, "finit_par")) {
        return valeur_rien();
    }
    la = args[0].comme.texte.longueur;
    lb = args[1].comme.texte.longueur;
    if (lb > la) {
        return valeur_booleen(false);
    }
    return valeur_booleen(
        memcmp(args[0].comme.texte.donnees + (la - lb),
               args[1].comme.texte.donnees, lb) == 0);
}

static Valeur nat_sous_chaine(Valeur *args, int n, Position pos)
{
    const char *s;
    long debut;
    long longueur;
    size_t total;
    size_t octets_debut;
    size_t octets_fin;

    (void)n;
    if (!exiger_texte(&args[0], pos, "sous_chaine") ||
        !exiger_entier(&args[1], pos, "sous_chaine") ||
        !exiger_entier(&args[2], pos, "sous_chaine")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    total = utf8_longueur(s);
    debut = (long)args[1].comme.nombre;
    longueur = (long)args[2].comme.nombre;

    if (debut < 0) {
        debut = (long)total + debut;
        if (debut < 0) {
            debut = 0;
        }
    }
    if ((size_t)debut > total) {
        return valeur_texte("", 0);
    }
    if (longueur < 0) {
        longueur = 0;
    }
    if ((size_t)(debut + longueur) > total) {
        longueur = (long)total - debut;
    }
    octets_debut = utf8_octets(s, (size_t)debut);
    octets_fin = utf8_octets(s, (size_t)(debut + longueur));
    return valeur_texte(s + octets_debut, octets_fin - octets_debut);
}

static Valeur nat_position_de(Valeur *args, int n, Position pos)
{
    const char *trouve;

    (void)n;
    if (!exiger_texte(&args[0], pos, "position_de") ||
        !exiger_texte(&args[1], pos, "position_de")) {
        return valeur_rien();
    }
    trouve = strstr(args[0].comme.texte.donnees, args[1].comme.texte.donnees);
    if (trouve == NULL) {
        return valeur_nombre(-1, true);
    }
    return valeur_nombre(
        (double)utf8_longueur_n(args[0].comme.texte.donnees,
                                (size_t)(trouve - args[0].comme.texte.donnees)),
        true);
}

static Valeur nat_joindre(Valeur *args, int n, Position pos)
{
    char *resultat;
    size_t capacite = 64;
    size_t longueur = 0;
    size_t lsep;

    (void)n;
    if (!exiger_liste(&args[0], pos, "joindre") ||
        !exiger_texte(&args[1], pos, "joindre")) {
        return valeur_rien();
    }
    lsep = args[1].comme.texte.longueur;
    resultat = malloc(capacite);
    if (resultat == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    resultat[0] = '\0';

    for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
        Valeur e = liste_obtenir(args[0].comme.objet, i);
        char *texte = valeur_vers_texte(&e);
        size_t lt = texte ? strlen(texte) : 0;

        if (longueur + lt + lsep + 2 > capacite) {
            capacite = (longueur + lt + lsep + 2) * 2;
            resultat = realloc(resultat, capacite);
            if (resultat == NULL) {
                free(texte);
                valeur_liberer(&e);
                erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
                return valeur_rien();
            }
        }
        if (i > 0) {
            memcpy(resultat + longueur, args[1].comme.texte.donnees, lsep);
            longueur += lsep;
        }
        if (texte != NULL) {
            memcpy(resultat + longueur, texte, lt);
            longueur += lt;
        }
        resultat[longueur] = '\0';
        free(texte);
        valeur_liberer(&e);
    }
    {
        Valeur v = valeur_texte(resultat, longueur);
        free(resultat);
        return v;
    }
}

static Valeur nat_repeter(Valeur *args, int n, Position pos)
{
    long fois;
    size_t l;
    char *tampon;

    (void)n;
    if (!exiger_texte(&args[0], pos, "répéter") ||
        !exiger_entier(&args[1], pos, "répéter")) {
        return valeur_rien();
    }
    fois = (long)args[1].comme.nombre;
    if (fois <= 0) {
        return valeur_texte("", 0);
    }
    l = args[0].comme.texte.longueur;
    tampon = malloc(l * (size_t)fois + 1);
    if (tampon == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    for (long i = 0; i < fois; i++) {
        memcpy(tampon + (size_t)i * l, args[0].comme.texte.donnees, l);
    }
    tampon[l * (size_t)fois] = '\0';
    {
        Valeur v = valeur_texte(tampon, l * (size_t)fois);
        free(tampon);
        return v;
    }
}

static Valeur nat_est_vide(Valeur *args, int n, Position pos)
{
    (void)n;
    (void)pos;
    switch (args[0].type) {
    case V_RIEN: return valeur_booleen(true);
    case V_TEXTE: return valeur_booleen(args[0].comme.texte.longueur == 0);
    case V_LISTE: return valeur_booleen(liste_taille(args[0].comme.objet) == 0);
    case V_DICTIONNAIRE:
        return valeur_booleen(dictionnaire_taille(args[0].comme.objet) == 0);
    default: return valeur_booleen(false);
    }
}

static Valeur nat_echapper_html(Valeur *args, int n, Position pos)
{
    char *texte = texte_de(&args[0]);
    size_t capacite;
    char *resultat;
    size_t longueur = 0;

    (void)n;
    if (texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    capacite = strlen(texte) * 6 + 1;
    resultat = malloc(capacite);
    if (resultat == NULL) {
        free(texte);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    for (const char *p = texte; *p; p++) {
        const char *remplacement = NULL;
        switch (*p) {
        case '&': remplacement = "&amp;"; break;
        case '<': remplacement = "&lt;"; break;
        case '>': remplacement = "&gt;"; break;
        case '"': remplacement = "&quot;"; break;
        case '\'': remplacement = "&#39;"; break;
        default: break;
        }
        if (remplacement != NULL) {
            size_t l = strlen(remplacement);
            memcpy(resultat + longueur, remplacement, l);
            longueur += l;
        } else {
            resultat[longueur++] = *p;
        }
    }
    resultat[longueur] = '\0';
    free(texte);
    {
        Valeur v = valeur_texte(resultat, longueur);
        free(resultat);
        return v;
    }
}

static Valeur nat_tronquer(Valeur *args, int n, Position pos)
{
    const char *s;
    long limite;
    size_t total;

    (void)n;
    if (!exiger_texte(&args[0], pos, "tronquer") ||
        !exiger_entier(&args[1], pos, "tronquer")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    total = utf8_longueur(s);
    limite = (long)args[1].comme.nombre;
    if (limite < 0) {
        limite = 0;
    }
    if ((size_t)limite >= total) {
        return valeur_texte_copie(s);
    }
    {
        size_t l = limite > 0 ? (size_t)(limite - 1) : 0;
        size_t octets_coupe = utf8_octets(s, l);
        char *tampon = malloc(octets_coupe + 4);
        if (tampon == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return valeur_rien();
        }
        memcpy(tampon, s, octets_coupe);
        memcpy(tampon + octets_coupe, "…", 3);
        {
            Valeur v = valeur_texte(tampon, octets_coupe + 3);
            free(tampon);
            return v;
        }
    }
}

/* ------------------------------------------------------------------
 * 列表
 * ------------------------------------------------------------------ */
static Valeur nat_ajouter(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "ajouter")) {
        return valeur_rien();
    }
    liste_ajouter(args[0].comme.objet, valeur_copier(args[1]));
    return valeur_rien();
}

static Valeur nat_inserer(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "insérer") ||
        !exiger_entier(&args[1], pos, "insérer")) {
        return valeur_rien();
    }
    {
        long i = (long)args[1].comme.nombre;
        size_t total = liste_taille(args[0].comme.objet);
        if (i < 0 || (size_t)i > total) {
            erreur_signaler(ERREUR_VALEUR, pos,
                            "L’indice d’insertion %ld est hors limites.", i);
            return valeur_rien();
        }
        {
            Valeur liste = valeur_liste();
            for (size_t k = 0; k < total; k++) {
                if ((size_t)i == k) {
                    liste_ajouter(liste.comme.objet, valeur_copier(args[2]));
                }
                liste_ajouter(liste.comme.objet,
                              liste_obtenir(args[0].comme.objet, k));
            }
            if ((size_t)i == total) {
                liste_ajouter(liste.comme.objet, valeur_copier(args[2]));
            }
            for (size_t k = 0; k < total; k++) {
                Valeur x = liste_obtenir(liste.comme.objet, k);
                liste_definir(args[0].comme.objet, k, x);
            }
            if (total != liste_taille(liste.comme.objet)) {
                liste_ajouter(args[0].comme.objet,
                              liste_obtenir(liste.comme.objet, total));
            }
            valeur_liberer(&liste);
        }
    }
    return valeur_rien();
}

static Valeur nat_retirer(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "retirer") ||
        !exiger_entier(&args[1], pos, "retirer")) {
        return valeur_rien();
    }
    {
        long i = (long)args[1].comme.nombre;
        size_t total = liste_taille(args[0].comme.objet);
        if (i < 0 || (size_t)i >= total) {
            erreur_signaler(ERREUR_VALEUR, pos,
                            "L’indice de retrait %ld est hors limites.", i);
            return valeur_rien();
        }
        {
            Valeur retire = liste_obtenir(args[0].comme.objet, (size_t)i);
            for (size_t k = (size_t)i; k + 1 < total; k++) {
                liste_definir(args[0].comme.objet, k,
                              liste_obtenir(args[0].comme.objet, k + 1));
            }
            {
                Valeur jete = liste_retirer_dernier(args[0].comme.objet);
                valeur_liberer(&jete);
            }
            return retire;
        }
    }
}

static Valeur nat_retirer_dernier(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "retirer_dernier")) {
        return valeur_rien();
    }
    {
        size_t total = liste_taille(args[0].comme.objet);
        if (total == 0) {
            erreur_signaler(ERREUR_VALEUR, pos,
                            "Impossible de retirer d’une liste vide.");
            return valeur_rien();
        }
        {
            return liste_retirer_dernier(args[0].comme.objet);
        }
    }
}

static Valeur nat_renverser(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "renverser")) {
        return valeur_rien();
    }
    {
        size_t total = liste_taille(args[0].comme.objet);
        for (size_t i = 0; i < total / 2; i++) {
            liste_echanger(args[0].comme.objet, i, total - 1 - i);
        }
    }
    return valeur_copier(args[0]);
}

static Valeur nat_copier(Valeur *args, int n, Position pos)
{
    (void)n;
    (void)pos;
    if (args[0].type == V_LISTE) {
        Valeur liste = valeur_liste();
        for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
            liste_ajouter(liste.comme.objet,
                          liste_obtenir(args[0].comme.objet, i));
        }
        return liste;
    }
    if (args[0].type == V_DICTIONNAIRE) {
        Valeur dico = valeur_dictionnaire();
        size_t total = dictionnaire_taille(args[0].comme.objet);
        for (size_t i = 0; i < total; i++) {
            dictionnaire_definir(dico.comme.objet,
                                 dictionnaire_cle_a(args[0].comme.objet, i),
                                 dictionnaire_valeur_a(args[0].comme.objet, i));
        }
        return dico;
    }
    return valeur_copier(args[0]);
}

static Valeur nat_indice_de(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "indice_de")) {
        return valeur_rien();
    }
    for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
        Valeur e = liste_obtenir(args[0].comme.objet, i);
        bool egal = valeur_egale(&e, &args[1]);
        valeur_liberer(&e);
        if (egal) {
            return valeur_nombre((double)i, true);
        }
    }
    return valeur_nombre(-1, true);
}

static int comparer_valeurs(const void *a, const void *b)
{
    const Valeur *x = a;
    const Valeur *y = b;

    if (x->type == V_NOMBRE && y->type == V_NOMBRE) {
        if (x->comme.nombre < y->comme.nombre) return -1;
        if (x->comme.nombre > y->comme.nombre) return 1;
        return 0;
    }
    if (x->type == V_TEXTE && y->type == V_TEXTE) {
        return strcmp(x->comme.texte.donnees, y->comme.texte.donnees);
    }
    return 0;
}

static Valeur nat_trier(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "trier")) {
        return valeur_rien();
    }
    {
        size_t total = liste_taille(args[0].comme.objet);
        if (total > 1) {
            Valeur *copie = malloc(total * sizeof *copie);
            if (copie == NULL) {
                erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
                return valeur_rien();
            }
            for (size_t i = 0; i < total; i++) {
                copie[i] = liste_obtenir(args[0].comme.objet, i);
            }
            qsort(copie, total, sizeof(Valeur), comparer_valeurs);
            for (size_t i = 0; i < total; i++) {
                liste_definir(args[0].comme.objet, i, copie[i]);
            }
            free(copie);
        }
    }
    return valeur_copier(args[0]);
}

static Valeur nat_somme_de(Valeur *args, int n, Position pos)
{
    double total = 0;
    bool entier = true;

    (void)n;
    if (!exiger_liste(&args[0], pos, "somme_de")) {
        return valeur_rien();
    }
    for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
        Valeur e = liste_obtenir(args[0].comme.objet, i);
        if (e.type != V_NOMBRE) {
            valeur_liberer(&e);
            erreur_signaler(ERREUR_TYPE, pos,
                            "« somme_de » attend une liste de nombres.");
            return valeur_rien();
        }
        total += e.comme.nombre;
        entier = entier && e.comme.texte.entier;
        valeur_liberer(&e);
    }
    return valeur_nombre(total, entier);
}

static Valeur nat_moyenne_de(Valeur *args, int n, Position pos)
{
    double total = 0;
    size_t nombre;

    (void)n;
    if (!exiger_liste(&args[0], pos, "moyenne_de")) {
        return valeur_rien();
    }
    nombre = liste_taille(args[0].comme.objet);
    if (nombre == 0) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« moyenne_de » ne peut calculer la moyenne d’une liste vide.");
        return valeur_rien();
    }
    for (size_t i = 0; i < nombre; i++) {
        Valeur e = liste_obtenir(args[0].comme.objet, i);
        if (e.type != V_NOMBRE) {
            valeur_liberer(&e);
            erreur_signaler(ERREUR_TYPE, pos,
                            "« moyenne_de » attend une liste de nombres.");
            return valeur_rien();
        }
        total += e.comme.nombre;
        valeur_liberer(&e);
    }
    return valeur_nombre(total / (double)nombre, false);
}

/* ------------------------------------------------------------------
 * 字典
 * ------------------------------------------------------------------ */
static Valeur nat_dictionnaire(Valeur *args, int n, Position pos)
{
    (void)args;
    (void)n;
    (void)pos;
    return valeur_dictionnaire();
}

static Valeur nat_cles(Valeur *args, int n, Position pos)
{
    Valeur liste = valeur_liste();

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "clés")) {
        return valeur_rien();
    }
    for (size_t i = 0; i < dictionnaire_taille(args[0].comme.objet); i++) {
        liste_ajouter(liste.comme.objet,
                      valeur_texte_copie(dictionnaire_cle_a(args[0].comme.objet, i)));
    }
    return liste;
}

static Valeur nat_valeurs(Valeur *args, int n, Position pos)
{
    Valeur liste = valeur_liste();

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "valeurs")) {
        return valeur_rien();
    }
    for (size_t i = 0; i < dictionnaire_taille(args[0].comme.objet); i++) {
        liste_ajouter(liste.comme.objet,
                      dictionnaire_valeur_a(args[0].comme.objet, i));
    }
    return liste;
}

static char *cle_dictionnaire_native(const Valeur *cle, Position pos)
{
    char *texte;

    if (cle->type != V_TEXTE && cle->type != V_NOMBRE) {
        erreur_signaler(ERREUR_TYPE, pos,
                        "Une clé de dictionnaire doit être une chaîne ou un "
                        "nombre, mais reçoit %s.", nom_type_valeur(cle));
        return NULL;
    }
    texte = valeur_vers_texte(cle);
    if (texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos,
                        "Mémoire insuffisante pour une clé de dictionnaire.");
    }
    return texte;
}

static Valeur nat_a_cle(Valeur *args, int n, Position pos)
{
    char *cle;
    bool present;

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "a_clé")) {
        return valeur_rien();
    }
    cle = cle_dictionnaire_native(&args[1], pos);
    if (cle == NULL) {
        return valeur_rien();
    }
    present = dictionnaire_chercher(args[0].comme.objet, cle) != NULL;
    free(cle);
    return valeur_booleen(present);
}

static Valeur nat_obtenir(Valeur *args, int n, Position pos)
{
    Valeur *trouvee;
    char *cle;

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "obtenir")) {
        return valeur_rien();
    }
    cle = cle_dictionnaire_native(&args[1], pos);
    if (cle == NULL) {
        return valeur_rien();
    }
    trouvee = dictionnaire_chercher(args[0].comme.objet, cle);
    free(cle);
    if (trouvee != NULL) {
        return valeur_copier(*trouvee);
    }
    return valeur_copier(args[2]);
}

static Valeur nat_supprimer_cle(Valeur *args, int n, Position pos)
{
    char *cle;

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "supprimer_clé")) {
        return valeur_rien();
    }
    cle = cle_dictionnaire_native(&args[1], pos);
    if (cle == NULL) {
        return valeur_rien();
    }
    dictionnaire_supprimer(args[0].comme.objet, cle);
    free(cle);
    return valeur_rien();
}

/* ------------------------------------------------------------------
 * 数学
 * ------------------------------------------------------------------ */
static Valeur nat_valeur_absolue(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "valeur_absolue")) {
        return valeur_rien();
    }
    /* Le résultat est toujours un décimal. */
    return valeur_nombre(fabs(args[0].comme.nombre), false);
}

static double arrondir_pair(double valeur)
{
    /* Le mode d’arrondi par défaut de la bibliothèque C est
     * « au plus proche, les égalités vers le pair ». */
    return nearbyint(valeur);
}

static Valeur nat_arrondir(Valeur *args, int n, Position pos)
{
    int decimales = 0;
    double valeur;

    if (!exiger_nombre(&args[0], pos, "arrondir")) {
        return valeur_rien();
    }
    if (n > 1) {
        if (!exiger_entier(&args[1], pos, "arrondir")) {
            return valeur_rien();
        }
        decimales = (int)args[1].comme.nombre;
    }
    valeur = args[0].comme.nombre;
    if (decimales > 0) {
        char tampon[512];
        /* Le formatage décimal de printf arrondit la valeur binaire
         * au nombre de décimales demandé. */
        snprintf(tampon, sizeof tampon, "%.*f", decimales, valeur);
        return valeur_nombre(strtod(tampon, NULL), false);
    }
    if (decimales == 0) {
        return valeur_nombre(arrondir_pair(valeur), true);
    }
    {
        double facteur = pow(10.0, -(double)decimales);
        return valeur_nombre(arrondir_pair(valeur / facteur) * facteur, true);
    }
}

static Valeur nat_plancher(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "plancher")) {
        return valeur_rien();
    }
    return valeur_nombre(floor(args[0].comme.nombre), true);
}

static Valeur nat_plafond(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "plafond")) {
        return valeur_rien();
    }
    return valeur_nombre(ceil(args[0].comme.nombre), true);
}

static Valeur nat_racine(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "racine")) {
        return valeur_rien();
    }
    if (args[0].comme.nombre < 0) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« racine » n’accepte pas un nombre négatif.");
        return valeur_rien();
    }
    return valeur_nombre(sqrt(args[0].comme.nombre), false);
}

static Valeur nat_puissance(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "puissance") ||
        !exiger_nombre(&args[1], pos, "puissance")) {
        return valeur_rien();
    }
    return valeur_nombre(pow(args[0].comme.nombre, args[1].comme.nombre), false);
}

static Valeur nat_minimum(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "minimum") ||
        !exiger_nombre(&args[1], pos, "minimum")) {
        return valeur_rien();
    }
    /* Le résultat est toujours un décimal. */
    return valeur_nombre(args[0].comme.nombre < args[1].comme.nombre
                             ? args[0].comme.nombre
                             : args[1].comme.nombre,
                         false);
}

static Valeur nat_maximum(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_nombre(&args[0], pos, "maximum") ||
        !exiger_nombre(&args[1], pos, "maximum")) {
        return valeur_rien();
    }
    /* Le résultat est toujours un décimal. */
    return valeur_nombre(args[0].comme.nombre > args[1].comme.nombre
                             ? args[0].comme.nombre
                             : args[1].comme.nombre,
                         false);
}

static Valeur nat_modulo(Valeur *args, int n, Position pos)
{
    double a;
    double b;
    double r;

    (void)n;
    if (!exiger_nombre(&args[0], pos, "modulo") ||
        !exiger_nombre(&args[1], pos, "modulo")) {
        return valeur_rien();
    }
    a = args[0].comme.nombre;
    b = args[1].comme.nombre;
    if (b == 0) {
        erreur_signaler(ERREUR_VALEUR, pos, "Le modulo par zéro est impossible.");
        return valeur_rien();
    }
    r = fmod(a, b);
    return valeur_nombre(r, args[0].comme.texte.entier && args[1].comme.texte.entier);
}

static Valeur nat_hasard(Valeur *args, int n, Position pos)
{
    (void)args;
    (void)n;
    (void)pos;
    return valeur_nombre((double)rand() / (double)RAND_MAX, false);
}

static Valeur nat_hasard_entier(Valeur *args, int n, Position pos)
{
    long a;
    long b;

    (void)n;
    if (!exiger_entier(&args[0], pos, "hasard_entier") ||
        !exiger_entier(&args[1], pos, "hasard_entier")) {
        return valeur_rien();
    }
    a = (long)args[0].comme.nombre;
    b = (long)args[1].comme.nombre;
    if (b < a) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« hasard_entier » attend une borne inférieure <= borne "
                        "supérieure.");
        return valeur_rien();
    }
    return valeur_nombre((double)(a + rand() % (b - a + 1)), true);
}

/* ------------------------------------------------------------------
 * 时间
 * ------------------------------------------------------------------ */
static Valeur nat_horodatage(Valeur *args, int n, Position pos)
{
    (void)args;
    (void)n;
    (void)pos;
    return valeur_nombre((double)time(NULL), true);
}

static Valeur nat_heure_iso(Valeur *args, int n, Position pos)
{
    char tampon[32];
    time_t maintenant = time(NULL);
    struct tm *local = localtime(&maintenant);

    (void)args;
    (void)n;
    (void)pos;
    strftime(tampon, sizeof tampon, "%Y-%m-%d %H:%M:%S", local);
    return valeur_texte_copie(tampon);
}

static Valeur nat_aujourd_hui(Valeur *args, int n, Position pos)
{
    char tampon[32];
    time_t maintenant = time(NULL);
    struct tm *local = localtime(&maintenant);

    (void)args;
    (void)n;
    (void)pos;
    strftime(tampon, sizeof tampon, "%Y-%m-%d", local);
    return valeur_texte_copie(tampon);
}

static Valeur nat_formater_date(Valeur *args, int n, Position pos)
{
    char tampon[256];
    time_t instant;
    struct tm *tm_val;

    (void)n;
    if (!exiger_entier(&args[0], pos, "formater_date") ||
        !exiger_texte(&args[1], pos, "formater_date")) {
        return valeur_rien();
    }
    instant = (time_t)args[0].comme.nombre;
    tm_val = localtime(&instant);
    if (tm_val == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos, "Horodatage invalide.");
        return valeur_rien();
    }
    strftime(tampon, sizeof tampon, args[1].comme.texte.donnees, tm_val);
    return valeur_texte_copie(tampon);
}

/* ------------------------------------------------------------------
 * 文件
 * ------------------------------------------------------------------ */

/* Helpers de chemin définis plus bas (section « Chemins ») : les
 * primitives de fichiers les réutilisent pour résoudre les chemins
 * relatifs depuis le répertoire courant. */
static char *chemin_resolu(const char *chemin);
static bool chemin_est_fichier(const char *chemin);
static bool chemin_creer_parents(const char *chemin);

static Valeur nat_lire_fichier(Valeur *args, int n, Position pos)
{
    FILE *f;
    long taille;
    char *contenu;

    (void)n;
    if (!exiger_texte(&args[0], pos, "lire_fichier")) {
        return valeur_rien();
    }
    {
        char *chemin = chemin_resolu(args[0].comme.texte.donnees);

        if (chemin == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return valeur_rien();
        }
        f = fopen(chemin, "rb");
        free(chemin);
    }
    if (f == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le fichier « %s » n’existe pas.",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    fseek(f, 0, SEEK_END);
    taille = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (taille < 0) {
        fclose(f);
        erreur_signaler(ERREUR_VALEUR, pos, "Impossible de lire le fichier.");
        return valeur_rien();
    }
    contenu = malloc((size_t)taille + 1);
    if (contenu == NULL) {
        fclose(f);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (fread(contenu, 1, (size_t)taille, f) != (size_t)taille) {
        free(contenu);
        fclose(f);
        erreur_signaler(ERREUR_VALEUR, pos, "Lecture incomplète du fichier.");
        return valeur_rien();
    }
    contenu[taille] = '\0';
    fclose(f);
    {
        Valeur v = valeur_texte(contenu, (size_t)taille);
        free(contenu);
        return v;
    }
}

static Valeur nat_ecrire_fichier(Valeur *args, int n, Position pos)
{
    FILE *f;
    char *chemin;

    (void)n;
    if (!exiger_texte(&args[0], pos, "écrire_fichier") ||
        !exiger_texte(&args[1], pos, "écrire_fichier")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    /* Comme Path.write_text : les dossiers parents sont créés au besoin
     * (écrire_fichier fait déjà chemin.parent.mkdir(parents=True)). */
    if (!chemin_creer_parents(chemin)) {
        /* L’échec de création est rapporté par l’ouverture ci-dessous. */
    }
    f = fopen(chemin, "wb");
    free(chemin);
    if (f == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Impossible d’écrire le fichier « %s ».",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    fwrite(args[1].comme.texte.donnees, 1, args[1].comme.texte.longueur, f);
    fclose(f);
    return valeur_rien();
}

static Valeur nat_ajouter_au_fichier(Valeur *args, int n, Position pos)
{
    FILE *f;
    char *chemin;

    (void)n;
    if (!exiger_texte(&args[0], pos, "ajouter_au_fichier") ||
        !exiger_texte(&args[1], pos, "ajouter_au_fichier")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (!chemin_creer_parents(chemin)) {
        /* L’échec de création est rapporté par l’ouverture ci-dessous. */
    }
    f = fopen(chemin, "ab");
    free(chemin);
    if (f == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Impossible d’ouvrir le fichier « %s ».",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    fwrite(args[1].comme.texte.donnees, 1, args[1].comme.texte.longueur, f);
    fclose(f);
    return valeur_rien();
}

static Valeur nat_fichier_existe(Valeur *args, int n, Position pos)
{
    char *chemin;
    bool existe;

    (void)n;
    if (!exiger_texte(&args[0], pos, "fichier_existe")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    existe = chemin_est_fichier(chemin);
    free(chemin);
    return valeur_booleen(existe);
}

static Valeur nat_supprimer_fichier(Valeur *args, int n, Position pos)
{
    char *chemin;

    (void)n;
    if (!exiger_texte(&args[0], pos, "supprimer_fichier")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    /* Comme Path.unlink conditionnel : seuls les fichiers sont retirés. */
    if (chemin_est_fichier(chemin)) {
        remove(chemin);
    }
    free(chemin);
    return valeur_rien();
}


/* ------------------------------------------------------------------
 * Compléments : texte, listes, dates, encodages
 * ------------------------------------------------------------------ */
static Valeur nat_code_caractere(Valeur *args, int n, Position pos)
{
    size_t avance = 0;
    uint32_t cp;

    (void)n;
    if (!exiger_texte(&args[0], pos, "code_caractère")) {
        return valeur_rien();
    }
    if (utf8_longueur(args[0].comme.texte.donnees) != 1) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "« code_caractère » attend une chaîne d’exactement un caractère.");
        return valeur_rien();
    }
    cp = utf8_decoder(args[0].comme.texte.donnees, &avance);
    return valeur_nombre((double)cp, true);
}

static Valeur nat_caractere_de(Valeur *args, int n, Position pos)
{
    char tampon[8];
    size_t taille = 0;

    (void)n;
    if (!exiger_entier(&args[0], pos, "caractère_de")) {
        return valeur_rien();
    }
    utf8_encoder((uint32_t)args[0].comme.nombre, tampon, &taille);
    return valeur_texte(tampon, taille);
}

static Valeur nat_tranche(Valeur *args, int n, Position pos)
{
    Valeur liste;
    long debut;
    long fin;
    size_t total;

    (void)n;
    if (!exiger_liste(&args[0], pos, "tranche") ||
        !exiger_entier(&args[1], pos, "tranche") ||
        !exiger_entier(&args[2], pos, "tranche")) {
        return valeur_rien();
    }
    total = liste_taille(args[0].comme.objet);
    debut = (long)args[1].comme.nombre;
    fin = (long)args[2].comme.nombre;
    if (debut < 0) debut = 0;
    if (fin > (long)total) fin = (long)total;
    liste = valeur_liste();
    for (long i = debut; i < fin; i++) {
        liste_ajouter(liste.comme.objet, liste_obtenir(args[0].comme.objet, (size_t)i));
    }
    return liste;
}

static Valeur nat_remplir(Valeur *args, int n, Position pos)
{
    Valeur liste;
    long nombre;

    (void)n;
    if (!exiger_entier(&args[0], pos, "remplir")) {
        return valeur_rien();
    }
    nombre = (long)args[0].comme.nombre;
    liste = valeur_liste();
    for (long i = 0; i < nombre; i++) {
        liste_ajouter(liste.comme.objet, valeur_copier(args[1]));
    }
    return liste;
}

static Valeur nat_melanger(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_liste(&args[0], pos, "mélanger")) {
        return valeur_rien();
    }
    {
        size_t total = liste_taille(args[0].comme.objet);
        for (size_t i = total; i > 1; i--) {
            size_t j = (size_t)(rand() % (int)i);
            liste_echanger(args[0].comme.objet, i - 1, j);
        }
    }
    return valeur_copier(args[0]);
}

static Valeur nat_fusionner(Valeur *args, int n, Position pos)
{
    Valeur dico;

    (void)n;
    if (!exiger_dictionnaire(&args[0], pos, "fusionner") ||
        !exiger_dictionnaire(&args[1], pos, "fusionner")) {
        return valeur_rien();
    }
    dico = valeur_dictionnaire();
    for (int k = 0; k < 2; k++) {
        size_t total = dictionnaire_taille(args[k].comme.objet);
        for (size_t i = 0; i < total; i++) {
            dictionnaire_definir(dico.comme.objet,
                                 dictionnaire_cle_a(args[k].comme.objet, i),
                                 dictionnaire_valeur_a(args[k].comme.objet, i));
        }
    }
    return dico;
}

static Valeur nat_formater_nombre(Valeur *args, int n, Position pos)
{
    char tampon[128];
    int decimales;

    (void)n;
    if (!exiger_nombre(&args[0], pos, "formater_nombre") ||
        !exiger_entier(&args[1], pos, "formater_nombre")) {
        return valeur_rien();
    }
    decimales = (int)args[1].comme.nombre;
    if (decimales < 0) decimales = 0;
    snprintf(tampon, sizeof tampon, "%.*f", decimales, args[0].comme.nombre);
    /* espaces tous les milliers */
    {
        char sortie[160];
        size_t l = strlen(tampon);
        size_t pos_out = 0;
        int compteur = 0;
        int depart = 0;

        while (depart < (int)l && tampon[depart] != '.') {
            depart++;
        }
        for (int i = 0; i < (int)l; i++) {
            if (i < depart) {
                int reste = depart - i;
                if (compteur > 0 && reste % 3 == 0) {
                    sortie[pos_out++] = ' ';
                }
                compteur++;
            }
            sortie[pos_out++] = tampon[i];
        }
        sortie[pos_out] = '\0';
        return valeur_texte_copie(sortie);
    }
}

static Valeur nat_sans_accents(Valeur *args, int n, Position pos)
{
    (void)n;
    if (!exiger_texte(&args[0], pos, "sans_accents")) {
        return valeur_rien();
    }
    {
        const unsigned char *s = (const unsigned char *)args[0].comme.texte.donnees;
        char *sortie = malloc(strlen((const char *)s) + 1);
        size_t j = 0;

        if (sortie == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return valeur_rien();
        }
        while (*s) {
            size_t avance = 0;
            uint32_t cp = utf8_decoder((const char *)s, &avance);
            const char *remplacement = NULL;

            switch (cp) {
            case 0x00E0: case 0x00E2: case 0x00E4: case 0x00E1: case 0x00E3: remplacement = "a"; break;
            case 0x00E7: remplacement = "c"; break;
            case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB: remplacement = "e"; break;
            case 0x00EE: case 0x00EF: case 0x00EC: remplacement = "i"; break;
            case 0x00F4: case 0x00F6: case 0x00F2: case 0x00F3: remplacement = "o"; break;
            case 0x00F9: case 0x00FB: case 0x00FC: remplacement = "u"; break;
            case 0x00C0: case 0x00C2: case 0x00C4: remplacement = "A"; break;
            case 0x00C7: remplacement = "C"; break;
            case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB: remplacement = "E"; break;
            case 0x00CE: case 0x00CF: remplacement = "I"; break;
            case 0x00D4: case 0x00D6: remplacement = "O"; break;
            case 0x00D9: case 0x00DB: case 0x00DC: remplacement = "U"; break;
            default: break;
            }
            if (remplacement != NULL) {
                sortie[j++] = remplacement[0];
            } else {
                memcpy(sortie + j, s, avance);
                j += avance;
            }
            s += avance;
        }
        sortie[j] = '\0';
        {
            Valeur v = valeur_texte(sortie, j);
            free(sortie);
            return v;
        }
    }
}

static Valeur nat_horodatage_ms(Valeur *args, int n, Position pos)
{
    (void)args;
    (void)n;
    (void)pos;
#ifndef _WIN32
    {
        struct timeval instant;

        /* Précision milliseconde, comme int(time.time() * 1000). */
        if (gettimeofday(&instant, NULL) == 0) {
            return valeur_nombre((double)instant.tv_sec * 1000.0 +
                                     (double)instant.tv_usec / 1000.0,
                                 true);
        }
    }
#endif
    return valeur_nombre((double)time(NULL) * 1000.0, true);
}

static Valeur nat_date_iso(Valeur *args, int n, Position pos)
{
    char tampon[32];
    time_t instant;
    struct tm *tm_val;

    (void)n;
    if (!exiger_entier(&args[0], pos, "date_iso")) {
        return valeur_rien();
    }
    instant = (time_t)args[0].comme.nombre;
    tm_val = localtime(&instant);
    if (tm_val == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos, "Horodatage invalide.");
        return valeur_rien();
    }
    strftime(tampon, sizeof tampon, "%Y-%m-%d", tm_val);
    return valeur_texte_copie(tampon);
}

static Valeur nat_analyser_date(Valeur *args, int n, Position pos)
{
    const char *formats[] = {
        "%Y-%m-%d %H:%M:%S", "%Y-%m-%dT%H:%M:%S", "%Y-%m-%dT%H:%M",
        "%Y-%m-%d %H:%M", "%Y-%m-%d", "%d/%m/%Y %H:%M", "%d/%m/%Y",
    };

    (void)n;
    if (!exiger_texte(&args[0], pos, "analyser_date")) {
        return valeur_rien();
    }
    for (size_t i = 0; i < sizeof formats / sizeof formats[0]; i++) {
        struct tm tm_val;
        memset(&tm_val, 0, sizeof tm_val);
        if (strptime(args[0].comme.texte.donnees, formats[i], &tm_val) != NULL) {
            tm_val.tm_isdst = -1;
            return valeur_nombre((double)mktime(&tm_val), true);
        }
    }
    erreur_signaler(ERREUR_VALEUR, pos,
                    "« analyser_date » ne reconnaît pas cette date. Formats "
                    "acceptés : AAAA-MM-JJ, AAAA-MM-JJ HH:MM:SS, JJ/MM/AAAA.");
    return valeur_rien();
}

/* Encodage base64 standard avec remplissage : renvoie une chaîne
 * allouée, utilisée par « encoder_base64 » et par le hachage des mots
 * de passe (segment base64 du format pbkdf2_sha256). */
static char *encoder_base64_octets(const unsigned char *s, size_t longueur)
{
    static const char TABLE[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t sortie_l = ((longueur + 2) / 3) * 4;
    char *sortie = malloc(sortie_l + 1);
    size_t i;
    size_t j = 0;

    if (sortie == NULL) {
        return NULL;
    }
    for (i = 0; i + 2 < longueur; i += 3) {
        uint32_t triple = ((uint32_t)s[i] << 16) | ((uint32_t)s[i + 1] << 8) |
                          s[i + 2];
        sortie[j++] = TABLE[(triple >> 18) & 0x3F];
        sortie[j++] = TABLE[(triple >> 12) & 0x3F];
        sortie[j++] = TABLE[(triple >> 6) & 0x3F];
        sortie[j++] = TABLE[triple & 0x3F];
    }
    if (i < longueur) {
        uint32_t triple = (uint32_t)s[i] << 16;
        bool deux = (i + 1 < longueur);

        if (deux) {
            triple |= (uint32_t)s[i + 1] << 8;
        }
        sortie[j++] = TABLE[(triple >> 18) & 0x3F];
        sortie[j++] = TABLE[(triple >> 12) & 0x3F];
        sortie[j++] = deux ? TABLE[(triple >> 6) & 0x3F] : '=';
        sortie[j++] = '=';
    }
    sortie[j] = '\0';
    return sortie;
}

static Valeur nat_encoder_base64(Valeur *args, int n, Position pos)
{
    char *sortie;

    (void)n;
    if (!exiger_texte(&args[0], pos, "encoder_base64")) {
        return valeur_rien();
    }
    sortie = encoder_base64_octets(
        (const unsigned char *)args[0].comme.texte.donnees,
        args[0].comme.texte.longueur);
    if (sortie == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    {
        Valeur v = valeur_texte_copie(sortie);
        free(sortie);
        return v;
    }
}

static Valeur nat_decoder_base64(Valeur *args, int n, Position pos)
{
    const char *s;
    size_t longueur;
    unsigned char *sortie;
    size_t j = 0;
    uint32_t tampon = 0;
    int bits = 0;

    (void)n;
    if (!exiger_texte(&args[0], pos, "décoder_base64")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    longueur = args[0].comme.texte.longueur;
    sortie = malloc(longueur / 4 * 3 + 3);
    if (sortie == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    for (size_t i = 0; i < longueur; i++) {
        char c = s[i];
        int v;

        if (c == '=') break;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else if (c == '\n' || c == '\r') continue;
        else {
            free(sortie);
            erreur_signaler(ERREUR_VALEUR, pos, "Le texte base64 est invalide.");
            return valeur_rien();
        }
        tampon = (tampon << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            sortie[j++] = (unsigned char)((tampon >> bits) & 0xFF);
        }
    }
    {
        Valeur v = valeur_texte((const char *)sortie, j);
        free(sortie);
        return v;
    }
}

static Valeur nat_encoder_url(Valeur *args, int n, Position pos)
{
    static const char hex[] = "0123456789ABCDEF";
    const unsigned char *s;
    size_t longueur;
    char *sortie;
    size_t j = 0;

    (void)n;
    if (!exiger_texte(&args[0], pos, "encoder_url")) {
        return valeur_rien();
    }
    s = (const unsigned char *)args[0].comme.texte.donnees;
    longueur = args[0].comme.texte.longueur;
    sortie = malloc(longueur * 3 + 1);
    if (sortie == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    /* Comme urllib.parse.quote(..., safe="") : seuls les caractères non
     * réservés restent tels quels, chaque octet UTF-8 est échappé. */
    for (size_t i = 0; i < longueur; i++) {
        unsigned char c = s[i];

        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~') {
            sortie[j++] = (char)c;
        } else {
            sortie[j++] = '%';
            sortie[j++] = hex[c >> 4];
            sortie[j++] = hex[c & 0x0F];
        }
    }
    sortie[j] = '\0';
    {
        Valeur v = valeur_texte(sortie, j);
        free(sortie);
        return v;
    }
}

/* ------------------------------------------------------------------
 * Comparaison et tri
 * ------------------------------------------------------------------ */

/* Classe d’une valeur pour « trier_par » : nombres, textes, booléens,
 * puis tout le reste. */
static int classe_de_tri(const Valeur *v)
{
    switch (v->type) {
    case V_NOMBRE:  return 0;
    case V_TEXTE:   return 1;
    case V_BOOLEEN: return 2;
    default:        return 3;
    }
}

static int comparer_cles(const Valeur *a, const Valeur *b)
{
    int ca = classe_de_tri(a);
    int cb = classe_de_tri(b);

    if (ca != cb) {
        return ca < cb ? -1 : 1;
    }
    if (ca == 0) {
        if (a->comme.nombre < b->comme.nombre) return -1;
        if (a->comme.nombre > b->comme.nombre) return 1;
        return 0;
    }
    if (ca == 1) {
        return strcmp(a->comme.texte.donnees, b->comme.texte.donnees);
    }
    if (ca == 2) {
        return (int)a->comme.booleen - (int)b->comme.booleen;
    }
    {
        char *ta = valeur_vers_texte(a);
        char *tb = valeur_vers_texte(b);
        int r = strcmp(ta ? ta : "", tb ? tb : "");

        free(ta);
        free(tb);
        return r;
    }
}

/* Paire (clé, élément) avec l’indice d’origine : le tri reste stable. */
typedef struct {
    Valeur cle;
    Valeur element;
    size_t indice;
} PaireTri;

static int comparer_paires(const void *a, const void *b)
{
    const PaireTri *x = a;
    const PaireTri *y = b;
    int r = comparer_cles(&x->cle, &y->cle);

    if (r != 0) {
        return r;
    }
    if (x->indice < y->indice) return -1;
    if (x->indice > y->indice) return 1;
    return 0;
}

static Valeur nat_trier_par(Valeur *args, int n, Position pos)
{
    PaireTri *paires;
    size_t total;

    (void)n;
    if (!exiger_liste(&args[0], pos, "trier_par")) {
        return valeur_rien();
    }
    total = liste_taille(args[0].comme.objet);
    if (total == 0) {
        return valeur_copier(args[0]);
    }
    paires = malloc(total * sizeof *paires);
    if (paires == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    for (size_t i = 0; i < total; i++) {
        Valeur element = liste_obtenir(args[0].comme.objet, i);

        paires[i].element = valeur_copier(element);
        paires[i].indice = i;
        paires[i].cle = interpreter_appeler_valeur(args[1], &element, 1, pos);
        valeur_liberer(&element);
        if (erreur_presente()) {
            for (size_t k = 0; k <= i; k++) {
                valeur_liberer(&paires[k].cle);
                valeur_liberer(&paires[k].element);
            }
            free(paires);
            return valeur_rien();
        }
    }
    qsort(paires, total, sizeof *paires, comparer_paires);
    for (size_t i = 0; i < total; i++) {
        liste_definir(args[0].comme.objet, i, paires[i].element);
        valeur_liberer(&paires[i].cle);
    }
    free(paires);
    return valeur_copier(args[0]);
}

/* ------------------------------------------------------------------
 * composantes_date
 * ------------------------------------------------------------------ */
static Valeur nat_composantes_date(Valeur *args, int n, Position pos)
{
    time_t instant;
    struct tm *tm_val;
    Valeur dico;

    (void)n;
    if (!exiger_entier(&args[0], pos, "composantes_date")) {
        return valeur_rien();
    }
    instant = (time_t)args[0].comme.nombre;
    tm_val = localtime(&instant);
    if (tm_val == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos, "Horodatage invalide.");
        return valeur_rien();
    }
    dico = valeur_dictionnaire();
    dictionnaire_definir(dico.comme.objet, "année",
                         valeur_nombre((double)(tm_val->tm_year + 1900), true));
    dictionnaire_definir(dico.comme.objet, "mois",
                         valeur_nombre((double)(tm_val->tm_mon + 1), true));
    dictionnaire_definir(dico.comme.objet, "jour",
                         valeur_nombre((double)tm_val->tm_mday, true));
    dictionnaire_definir(dico.comme.objet, "heure",
                         valeur_nombre((double)tm_val->tm_hour, true));
    dictionnaire_definir(dico.comme.objet, "minute",
                         valeur_nombre((double)tm_val->tm_min, true));
    dictionnaire_definir(dico.comme.objet, "seconde",
                         valeur_nombre((double)tm_val->tm_sec, true));
    return dico;
}

/* ------------------------------------------------------------------
 * Chemins (traités en octets UTF-8)
 *
 * La normalisation réduit « . » et les barres obliques redondantes,
 * mais conserve « .. ». Un chemin relatif reste relatif.
 * ------------------------------------------------------------------ */
static char *chemin_normaliser(const char *chemin)
{
    size_t longueur = strlen(chemin);
    char *copie = malloc(longueur + 1);
    char **morceaux = malloc((longueur + 1) * sizeof *morceaux);
    const char *prefixe = "";
    size_t depart = 0;
    size_t nombre = 0;
    char *sortie;
    size_t k = 0;

    if (copie == NULL || morceaux == NULL) {
        free(copie);
        free(morceaux);
        return NULL;
    }
    memcpy(copie, chemin, longueur + 1);

    /* « // » initial n’est conservé que seul (chemin UNC) ; « ///… » se
     * réduit à « / ». */
    if (longueur >= 2 && copie[0] == '/' && copie[1] == '/' &&
        (longueur == 2 || copie[2] != '/')) {
        prefixe = "//";
        depart = 2;
    } else if (longueur >= 1 && copie[0] == '/') {
        prefixe = "/";
        while (depart < longueur && copie[depart] == '/') {
            depart++;
        }
    }

    {
        size_t i = depart;

        while (i < longueur) {
            while (i < longueur && copie[i] == '/') {
                i++;
            }
            if (i >= longueur) {
                break;
            }
            {
                size_t j = i;

                while (j < longueur && copie[j] != '/') {
                    j++;
                }
                if (j < longueur) {
                    copie[j] = '\0';
                }
                if (strcmp(copie + i, ".") != 0) {
                    morceaux[nombre++] = copie + i;
                }
                i = j + 1;
            }
        }
    }

    sortie = malloc(longueur + 4);
    if (sortie == NULL) {
        free(morceaux);
        free(copie);
        return NULL;
    }
    for (const char *p = prefixe; *p != '\0'; p++) {
        sortie[k++] = *p;
    }
    for (size_t m = 0; m < nombre; m++) {
        size_t l = strlen(morceaux[m]);

        if (k > 0 && sortie[k - 1] != '/') {
            sortie[k++] = '/';
        }
        memcpy(sortie + k, morceaux[m], l);
        k += l;
    }
    if (k == 0) {
        sortie[k++] = '.';
    }
    sortie[k] = '\0';
    free(morceaux);
    free(copie);
    return sortie;
}

static char *chemin_courant(void)
{
    char tampon[4096];

#ifndef _WIN32
    if (getcwd(tampon, sizeof tampon) == NULL) {
        return strdup(".");
    }
#else
    if (_getcwd(tampon, sizeof tampon) == NULL) {
        return strdup(".");
    }
#endif
    {
        char *copie = strdup(tampon);

        return copie != NULL ? copie : strdup(".");
    }
}

/* Chemin absolu utilisé par toutes les primitives de fichiers : un
 * chemin relatif est résolu depuis le répertoire courant. */
static char *chemin_resolu(const char *chemin)
{
    char *normalise = chemin_normaliser(chemin != NULL ? chemin : "");

    if (normalise == NULL) {
        return NULL;
    }
    if (normalise[0] == '/') {
        return normalise;
    }
    {
        char *base = chemin_courant();
        char *sortie;
        bool point = strcmp(normalise, ".") == 0;

        if (base == NULL) {
            free(normalise);
            return NULL;
        }
        sortie = malloc(strlen(base) + strlen(normalise) + 2);
        if (sortie == NULL) {
            free(base);
            free(normalise);
            return NULL;
        }
        if (point) {
            sprintf(sortie, "%s", base);
        } else {
            sprintf(sortie, "%s/%s", base, normalise);
        }
        free(base);
        free(normalise);
        return sortie;
    }
}

static bool chemin_est_fichier(const char *chemin)
{
#ifndef _WIN32
    struct stat st;

    /* Un dossier n’est jamais un fichier, même si fopen l’accepte. */
    return stat(chemin, &st) == 0 && S_ISREG(st.st_mode);
#else
    FILE *f = fopen(chemin, "rb");

    if (f == NULL) {
        return false;
    }
    fclose(f);
    return true;
#endif
}

#ifndef _WIN32
static bool chemin_est_dossier(const char *chemin)
{
    struct stat st;

    return stat(chemin, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Crée le chemin et tous ses parents (équivalent de mkdir -p). */
static bool chemin_creer_dossiers(const char *chemin)
{
    char *copie = strdup(chemin);
    bool ok = true;

    if (copie == NULL) {
        return false;
    }
    for (char *p = copie + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(copie, 0777) != 0 && errno != EEXIST) {
                ok = false;
            }
            *p = '/';
        }
    }
    if (ok && mkdir(copie, 0777) != 0 && errno != EEXIST) {
        ok = false;
    }
    free(copie);
    return ok;
}

static int comparer_chaines(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Remplit *liste avec les noms d’entrées triés, hors « . » et « .. ». */
static bool chemin_lister(const char *chemin, Valeur *liste)
{
    DIR *dossier = opendir(chemin);
    struct dirent *entree;
    char **noms = NULL;
    size_t nombre = 0;
    size_t capacite = 0;

    if (dossier == NULL) {
        return false;
    }
    while ((entree = readdir(dossier)) != NULL) {
        if (strcmp(entree->d_name, ".") == 0 ||
            strcmp(entree->d_name, "..") == 0) {
            continue;
        }
        if (nombre == capacite) {
            size_t n2 = capacite == 0 ? 16 : capacite * 2;
            char **agrandi = realloc(noms, n2 * sizeof *agrandi);

            if (agrandi == NULL) {
                break;
            }
            noms = agrandi;
            capacite = n2;
        }
        noms[nombre] = strdup(entree->d_name);
        if (noms[nombre] != NULL) {
            nombre++;
        }
    }
    closedir(dossier);
    qsort(noms, nombre, sizeof *noms, comparer_chaines);
    for (size_t i = 0; i < nombre; i++) {
        liste_ajouter(liste->comme.objet, valeur_texte_copie(noms[i]));
        free(noms[i]);
    }
    free(noms);
    return true;
}
#else
/* Windows : les dossiers ne sont pas pris en charge par cette version.
 * Les fonctions ci-dessous signalent un refus explicite plutôt que de
 * prétendre réussir ; chemins, inclure et JSON restent utilisables. */
static bool chemin_est_dossier(const char *chemin)
{
    (void)chemin;
    return false;
}

static bool chemin_creer_dossiers(const char *chemin)
{
    (void)chemin;
    return false;
}

static bool chemin_lister(const char *chemin, Valeur *liste)
{
    (void)chemin;
    (void)liste;
    return false;
}
#endif

static bool chemin_creer_parents(const char *chemin)
{
    char *copie = strdup(chemin);
    char *barre;
    bool ok;

    if (copie == NULL) {
        return false;
    }
    barre = strrchr(copie, '/');
    if (barre == NULL || barre == copie) {
        free(copie);
        return true;
    }
    *barre = '\0';
    ok = chemin_creer_dossiers(copie);
    free(copie);
    return ok;
}

static Valeur nat_dossier_existe(Valeur *args, int n, Position pos)
{
    char *chemin;
    bool existe;

    (void)n;
    if (!exiger_texte(&args[0], pos, "dossier_existe")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    existe = chemin_est_dossier(chemin);
    free(chemin);
    return valeur_booleen(existe);
}

static Valeur nat_creer_dossier(Valeur *args, int n, Position pos)
{
    char *chemin;
    bool ok;

    (void)n;
    if (!exiger_texte(&args[0], pos, "créer_dossier")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    ok = chemin_est_dossier(chemin) || chemin_creer_dossiers(chemin);
    free(chemin);
#ifndef _WIN32
    if (!ok) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Impossible de créer le dossier « %s ».",
                        args[0].comme.texte.donnees);
    }
#else
    (void)ok;
    erreur_signaler(ERREUR_EXECUTION, pos,
                    "La création de dossiers n’est pas prise en charge sur "
                    "cette plateforme.");
#endif
    return valeur_rien();
}

static Valeur nat_lister_dossier(Valeur *args, int n, Position pos)
{
    char *chemin;
    Valeur liste;
    bool ok;

    (void)n;
    if (!exiger_texte(&args[0], pos, "lister_dossier")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (!chemin_est_dossier(chemin)) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le dossier « %s » n’existe pas.",
                        args[0].comme.texte.donnees);
        free(chemin);
        return valeur_rien();
    }
    liste = valeur_liste();
    ok = chemin_lister(chemin, &liste);
    free(chemin);
    if (!ok) {
        valeur_liberer(&liste);
        erreur_signaler(ERREUR_EXECUTION, pos,
                        "La lecture des dossiers n’est pas prise en charge sur "
                        "cette plateforme.");
        return valeur_rien();
    }
    return liste;
}

static Valeur nat_chemin_absolu(Valeur *args, int n, Position pos)
{
    char *chemin;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "chemin_absolu")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    v = valeur_texte_copie(chemin);
    free(chemin);
    return v;
}

/* ------------------------------------------------------------------
 * JSON
 * ------------------------------------------------------------------ */
static Valeur nat_json_analyser(Valeur *args, int n, Position pos)
{
    JsonErreur erreur;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "json_analyser")) {
        return valeur_rien();
    }
    v = json_analyser_texte(args[0].comme.texte.donnees,
                            args[0].comme.texte.longueur, &erreur);
    if (erreur.message[0] != '\0') {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le texte fourni n’est pas un JSON valide "
                        "(ligne %d, colonne %d).",
                        erreur.ligne, erreur.colonne);
        valeur_liberer(&v);
        return valeur_rien();
    }
    return v;
}

static Valeur nat_json_generer(Valeur *args, int n, Position pos)
{
    bool echec = false;
    char *texte;
    Valeur v;

    (void)n;
    /* En mode permissif, les fonctions deviennent leur texte affichable ;
     * seules les valeurs cycliques échouent. */
    texte = json_serialiser_valeur(&args[0], false, &echec, NULL);
    if (texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (echec) {
        free(texte);
        erreur_signaler(ERREUR_TYPE, pos,
                        "Cette valeur ne peut pas être représentée en JSON.");
        return valeur_rien();
    }
    v = valeur_texte_copie(texte);
    free(texte);
    return v;
}

/* ------------------------------------------------------------------
 * Empreintes, jetons et identifiants
 * ------------------------------------------------------------------ */
static Valeur nat_empreinte_sha256(Valeur *args, int n, Position pos)
{
    unsigned char empreinte[EMPREINTE_TAILLE];
    char *hex;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "empreinte_sha256")) {
        return valeur_rien();
    }
    empreinte_sha256(args[0].comme.texte.donnees, args[0].comme.texte.longueur,
                     empreinte);
    hex = empreinte_vers_hex(empreinte, sizeof empreinte);
    if (hex == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    v = valeur_texte_copie(hex);
    free(hex);
    return v;
}

static Valeur nat_hacher_mot_de_passe(Valeur *args, int n, Position pos)
{
    unsigned char sel[16];
    unsigned char empreinte[EMPREINTE_TAILLE];
    char *sel_hex;
    char *base64;
    char *resultat;
    size_t longueur;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "hacher_mot_de_passe")) {
        return valeur_rien();
    }
    empreinte_aleatoire(sel, sizeof sel);
    sel_hex = empreinte_vers_hex(sel, sizeof sel);
    if (sel_hex == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    /* Le sel utilisé par PBKDF2 est sa forme hexadécimale. */
    empreinte_pbkdf2_sha256(args[0].comme.texte.donnees,
                            args[0].comme.texte.longueur, sel_hex,
                            strlen(sel_hex), 120000, empreinte);
    base64 = encoder_base64_octets(empreinte, sizeof empreinte);
    if (base64 == NULL) {
        free(sel_hex);
        free(base64);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    longueur = strlen(sel_hex) + strlen(base64) + 32;
    resultat = malloc(longueur);
    if (resultat == NULL) {
        free(sel_hex);
        free(base64);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    snprintf(resultat, longueur, "pbkdf2_sha256$120000$%s$%s", sel_hex, base64);
    free(sel_hex);
    free(base64);
    v = valeur_texte_copie(resultat);
    free(resultat);
    return v;
}

/* Comparaison à temps constant : aucune branche ne dépend du contenu. */
static bool comparer_temps_constant(const char *a, const char *b, size_t n)
{
    unsigned char difference = 0;

    for (size_t i = 0; i < n; i++) {
        difference |= (unsigned char)((unsigned char)a[i] ^ (unsigned char)b[i]);
    }
    return difference == 0;
}

static Valeur nat_verifier_mot_de_passe(Valeur *args, int n, Position pos)
{
    const char *empreinte;
    char *copie;
    char *algorithme;
    char *iterations_texte;
    char *sel;
    char *attendu;
    char *premier;
    char *deuxieme;
    char *troisieme;
    bool valide = false;

    (void)n;
    if (!exiger_texte(&args[0], pos, "vérifier_mot_de_passe") ||
        !exiger_texte(&args[1], pos, "vérifier_mot_de_passe")) {
        return valeur_rien();
    }
    empreinte = args[1].comme.texte.donnees;
    copie = strdup(empreinte);
    if (copie == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    premier = strchr(copie, '$');
    deuxieme = premier != NULL ? strchr(premier + 1, '$') : NULL;
    troisieme = deuxieme != NULL ? strchr(deuxieme + 1, '$') : NULL;
    if (premier != NULL && deuxieme != NULL && troisieme != NULL &&
        strchr(troisieme + 1, '$') == NULL) {
        algorithme = copie;
        *premier = '\0';
        iterations_texte = premier + 1;
        *deuxieme = '\0';
        sel = deuxieme + 1;
        *troisieme = '\0';
        attendu = troisieme + 1;

        if (strcmp(algorithme, "pbkdf2_sha256") == 0 &&
            iterations_texte[0] != '\0') {
            bool chiffres = true;
            char *fin = NULL;
            unsigned long iterations;

            for (const char *p = iterations_texte; *p != '\0'; p++) {
                if (!isdigit((unsigned char)*p)) {
                    chiffres = false;
                }
            }
            if (chiffres) {
                iterations = strtoul(iterations_texte, &fin, 10);
                if (fin != NULL && *fin == '\0' && iterations > 0) {
                    unsigned char calcule[EMPREINTE_TAILLE];
                    char *base64;

                    empreinte_pbkdf2_sha256(args[0].comme.texte.donnees,
                                            args[0].comme.texte.longueur, sel,
                                            strlen(sel),
                                            (unsigned int)iterations, calcule);
                    base64 = encoder_base64_octets(calcule, sizeof calcule);
                    if (base64 != NULL) {
                        if (strlen(base64) == strlen(attendu) &&
                            comparer_temps_constant(base64, attendu,
                                                    strlen(base64))) {
                            valide = true;
                        }
                        free(base64);
                    }
                }
            }
        }
    }
    free(copie);
    return valeur_booleen(valide);
}

static Valeur nat_jeton_aleatoire(Valeur *args, int n, Position pos)
{
    long longueur;
    long brut;
    unsigned char *octets;
    char *base64;
    size_t longueur_base;
    size_t gardes;
    char *sortie;
    Valeur v;

    (void)n;
    if (!exiger_entier(&args[0], pos, "jeton_aléatoire")) {
        return valeur_rien();
    }
    longueur = (long)args[0].comme.nombre;
    brut = longueur > 8 ? longueur : 8;   /* secrets.token_urlsafe(max(8, n)) */
    octets = malloc((size_t)brut + 1);
    if (octets == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    empreinte_aleatoire(octets, (size_t)brut);
    /* Base64 URL sans remplissage, comme token_urlsafe. */
    {
        static const char TABLE[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        size_t j = 0;

        base64 = malloc((size_t)brut * 2 + 4);
        if (base64 == NULL) {
            free(octets);
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return valeur_rien();
        }
        for (size_t i = 0; i + 2 < (size_t)brut; i += 3) {
            uint32_t triple = ((uint32_t)octets[i] << 16) |
                              ((uint32_t)octets[i + 1] << 8) | octets[i + 2];
            base64[j++] = TABLE[(triple >> 18) & 0x3F];
            base64[j++] = TABLE[(triple >> 12) & 0x3F];
            base64[j++] = TABLE[(triple >> 6) & 0x3F];
            base64[j++] = TABLE[triple & 0x3F];
        }
        {
            size_t reste = (size_t)brut % 3;
            size_t i = (size_t)brut - reste;

            if (reste > 0) {
                uint32_t triple = (uint32_t)octets[i] << 16;

                if (reste == 2) {
                    triple |= (uint32_t)octets[i + 1] << 8;
                }
                base64[j++] = TABLE[(triple >> 18) & 0x3F];
                base64[j++] = TABLE[(triple >> 12) & 0x3F];
                if (reste == 2) {
                    base64[j++] = TABLE[(triple >> 6) & 0x3F];
                }
            }
        }
        base64[j] = '\0';
        longueur_base = j;
    }
    free(octets);
    /* Découpe [:longueur] : un indice négatif retire des caractères
     * depuis la fin. */
    if (longueur >= 0) {
        gardes = (size_t)longueur < longueur_base ? (size_t)longueur
                                                  : longueur_base;
    } else {
        size_t retires = (size_t)(-longueur);

        gardes = retires < longueur_base ? longueur_base - retires : 0;
    }
    sortie = malloc(gardes + 1);
    if (sortie == NULL) {
        free(base64);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    memcpy(sortie, base64, gardes);
    sortie[gardes] = '\0';
    free(base64);
    v = valeur_texte_copie(sortie);
    free(sortie);
    return v;
}

static Valeur nat_identifiant_unique(Valeur *args, int n, Position pos)
{
    unsigned char octets[16];
    char *hex;
    Valeur v;

    (void)args;
    (void)n;
    /* Même forme que uuid4().hex : 32 chiffres hexadécimaux, version 4
     * et variante RFC 4122 inscrites dans les octets. */
    empreinte_aleatoire(octets, sizeof octets);
    octets[6] = (unsigned char)((octets[6] & 0x0F) | 0x40);
    octets[8] = (unsigned char)((octets[8] & 0x3F) | 0x80);
    hex = empreinte_vers_hex(octets, sizeof octets);
    if (hex == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    v = valeur_texte_copie(hex);
    free(hex);
    return v;
}

/* ------------------------------------------------------------------
 * vers_json / depuis_json
 * ------------------------------------------------------------------ */
static Valeur nat_vers_json(Valeur *args, int n, Position pos)
{
    bool echec = false;
    const char *type_echec = NULL;
    char *texte;
    Valeur v;

    (void)n;
    texte = json_serialiser_valeur(&args[0], true, &echec, &type_echec);
    if (echec) {
        free(texte);
        erreur_signaler(ERREUR_VALEUR, pos,
                        "La valeur ne peut pas être convertie en JSON : %s.",
                        type_echec != NULL ? type_echec : "valeur inconnue");
        return valeur_rien();
    }
    if (texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    v = valeur_texte_copie(texte);
    free(texte);
    return v;
}

static Valeur nat_depuis_json(Valeur *args, int n, Position pos)
{
    JsonErreur erreur;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "depuis_json")) {
        return valeur_rien();
    }
    v = json_analyser_texte(args[0].comme.texte.donnees,
                            args[0].comme.texte.longueur, &erreur);
    if (erreur.message[0] != '\0') {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "JSON invalide à la position %zu : %s.",
                        erreur.position, erreur.message);
        valeur_liberer(&v);
        return valeur_rien();
    }
    return v;
}

/* ------------------------------------------------------------------
 * décoder_url : même comportement que urllib.parse.unquote, y compris
 * le remplacement des séquences UTF-8 invalides par U+FFFD.
 * ------------------------------------------------------------------ */
static Valeur nat_decoder_url(Valeur *args, int n, Position pos)
{
    const char *s;
    size_t longueur;
    unsigned char *brut;
    size_t j = 0;
    size_t i;
    char *sortie;
    size_t sortie_l = 0;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "décoder_url")) {
        return valeur_rien();
    }
    s = args[0].comme.texte.donnees;
    longueur = args[0].comme.texte.longueur;
    brut = malloc(longueur + 1);
    sortie = malloc(longueur * 3 + 4);
    if (brut == NULL || sortie == NULL) {
        free(brut);
        free(sortie);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    for (i = 0; i < longueur; i++) {
        if (s[i] == '%' && i + 2 < longueur &&
            isxdigit((unsigned char)s[i + 1]) &&
            isxdigit((unsigned char)s[i + 2])) {
            int haut = isdigit((unsigned char)s[i + 1])
                           ? s[i + 1] - '0'
                           : tolower((unsigned char)s[i + 1]) - 'a' + 10;
            int bas = isdigit((unsigned char)s[i + 2])
                          ? s[i + 2] - '0'
                          : tolower((unsigned char)s[i + 2]) - 'a' + 10;

            brut[j++] = (unsigned char)(haut * 16 + bas);
            i += 2;
        } else {
            /* « + » n’est pas converti en espace par unquote. */
            brut[j++] = (unsigned char)s[i];
        }
    }

    i = 0;
    while (i < j) {
        unsigned char c = brut[i];
        size_t attendu = 0;

        if (c < 0x80) {
            sortie[sortie_l++] = (char)c;
            i++;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF) {
            attendu = 2;
        } else if (c >= 0xE0 && c <= 0xEF) {
            attendu = 3;
        } else if (c >= 0xF0 && c <= 0xF4) {
            attendu = 4;
        }

        if (attendu > 0) {
            bool valide = true;
            size_t continuations = 0;
            uint32_t cp = 0;

            /* Contraintes de la deuxième unité (RFC 3629) : rejette les
             * surlongueurs, les substituts et les points > U+10FFFF. */
            if (i + 1 < j) {
                unsigned char d = brut[i + 1];

                if ((c == 0xE0 && (d < 0xA0 || d > 0xBF)) ||
                    (c == 0xED && (d < 0x80 || d > 0x9F)) ||
                    (c == 0xF0 && (d < 0x90 || d > 0xBF)) ||
                    (c == 0xF4 && (d < 0x80 || d > 0x8F))) {
                    valide = false;
                }
            }
            if (c == 0xE0) cp = c & 0x0F;
            else if (c >= 0xF0) cp = c & 0x07;
            else cp = c & 0x1F;
            if (valide) {
                while (continuations + 1 < attendu && i + 1 + continuations < j &&
                       (brut[i + 1 + continuations] & 0xC0) == 0x80) {
                    cp = (cp << 6) | (brut[i + 1 + continuations] & 0x3F);
                    continuations++;
                }
                if (continuations + 1 == attendu) {
                    char tampon[4];
                    size_t taille = 0;

                    utf8_encoder(cp, tampon, &taille);
                    for (size_t x = 0; x < taille; x++) {
                        sortie[sortie_l++] = tampon[x];
                    }
                    i += attendu;
                    continue;
                }
            }
            memcpy(sortie + sortie_l, "\xEF\xBF\xBD", 3);
            sortie_l += 3;
            i += 1 + continuations;
            continue;
        }
        memcpy(sortie + sortie_l, "\xEF\xBF\xBD", 3);
        sortie_l += 3;
        i++;
    }
    sortie[sortie_l] = '\0';
    free(brut);
    v = valeur_texte(sortie, sortie_l);
    free(sortie);
    return v;
}

/* ------------------------------------------------------------------
 * Système
 * ------------------------------------------------------------------ */
static Valeur nat_journaliser(Valeur *args, int n, Position pos)
{
    char horodatage[32];
    time_t maintenant = time(NULL);
    struct tm *local = localtime(&maintenant);
    char *message;

    (void)n;
    (void)pos;
    if (local != NULL) {
        strftime(horodatage, sizeof horodatage, "%H:%M:%S", local);
    } else {
        snprintf(horodatage, sizeof horodatage, "00:00:00");
    }
    message = valeur_vers_texte(&args[0]);
    printf("[%s] %s\n", horodatage, message ? message : "");
    fflush(stdout);
    free(message);
    return valeur_rien();
}

static Valeur nat_variable_environnement(Valeur *args, int n, Position pos)
{
    const char *valeur;

    (void)n;
    if (!exiger_texte(&args[0], pos, "variable_environnement")) {
        return valeur_rien();
    }
    valeur = getenv(args[0].comme.texte.donnees);
    if (valeur == NULL) {
        return valeur_copier(args[1]);
    }
    return valeur_texte_copie(valeur);
}

/* ------------------------------------------------------------------
 * Tri et filtrage de masse
 * ------------------------------------------------------------------ */
static void cle_de_colonne(const Valeur *element, const char *colonne,
                           Valeur *sortie)
{
    if (element->type != V_DICTIONNAIRE) {
        *sortie = valeur_nombre(3, true);
        return;
    }
    {
        Valeur *valeur = dictionnaire_chercher(element->comme.objet, colonne);

        if (valeur == NULL) {
            *sortie = valeur_nombre(2, true);
            return;
        }
        if (valeur->type == V_NOMBRE || valeur->type == V_TEXTE ||
            valeur->type == V_BOOLEEN) {
            *sortie = valeur_copier(*valeur);
        } else {
            *sortie = valeur_nombre(3, true);
        }
    }
}

static const char *g_colonne_tri = NULL;
static bool g_tri_inverse = false;

static int comparer_lignes(const void *a, const void *b)
{
    const PaireTri *x = a;
    const PaireTri *y = b;
    Valeur ca = valeur_rien();
    Valeur cb = valeur_rien();
    int r;

    cle_de_colonne(&x->element, g_colonne_tri, &ca);
    cle_de_colonne(&y->element, g_colonne_tri, &cb);
    r = comparer_cles(&ca, &cb);
    valeur_liberer(&ca);
    valeur_liberer(&cb);
    if (g_tri_inverse) {
        r = -r;
    }
    if (r != 0) {
        return r;
    }
    if (x->indice < y->indice) return -1;
    if (x->indice > y->indice) return 1;
    return 0;
}

static Valeur nat_trier_lignes(Valeur *args, int n, Position pos)
{
    const char *sens = "asc";
    size_t total;

    if (!exiger_liste(&args[0], pos, "trier_lignes") ||
        !exiger_texte(&args[1], pos, "trier_lignes")) {
        return valeur_rien();
    }
    if (n > 2) {
        if (!exiger_texte(&args[2], pos, "trier_lignes")) {
            return valeur_rien();
        }
        sens = args[2].comme.texte.donnees;
    }
    total = liste_taille(args[0].comme.objet);
    if (total > 1) {
        PaireTri *paires = malloc(total * sizeof *paires);
        if (paires == NULL) {
            erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
            return valeur_rien();
        }
        for (size_t i = 0; i < total; i++) {
            paires[i].element = liste_obtenir(args[0].comme.objet, i);
            paires[i].cle = valeur_rien();
            paires[i].indice = i;
        }
        g_colonne_tri = args[1].comme.texte.donnees;
        g_tri_inverse = strcmp(sens, "desc") == 0;
        qsort(paires, total, sizeof *paires, comparer_lignes);
        for (size_t i = 0; i < total; i++) {
            liste_definir(args[0].comme.objet, i, paires[i].element);
        }
        free(paires);
    }
    return valeur_copier(args[0]);
}

static Valeur nat_filtrer_rapide(Valeur *args, int n, Position pos)
{
    Valeur resultat;
    char *attendu_texte;

    (void)n;
    if (!exiger_liste(&args[0], pos, "filtrer_rapide") ||
        !exiger_texte(&args[1], pos, "filtrer_rapide")) {
        return valeur_rien();
    }
    attendu_texte = valeur_vers_texte(&args[2]);
    if (attendu_texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    resultat = valeur_liste();
    for (size_t i = 0; i < liste_taille(args[0].comme.objet); i++) {
        Valeur element = liste_obtenir(args[0].comme.objet, i);

        if (element.type == V_DICTIONNAIRE) {
            Valeur *valeur = dictionnaire_chercher(element.comme.objet,
                                                   args[1].comme.texte.donnees);

            if (valeur != NULL) {
                char *texte = valeur_vers_texte(valeur);

                if (texte != NULL && strcmp(texte, attendu_texte) == 0) {
                    liste_ajouter(resultat.comme.objet, valeur_copier(element));
                }
                free(texte);
            }
        }
        valeur_liberer(&element);
    }
    free(attendu_texte);
    return resultat;
}

/* ------------------------------------------------------------------
 * inclure : charge un fichier Luciole et l’exécute dans la portée
 * globale courante.
 * ------------------------------------------------------------------ */
static Valeur nat_inclure(Valeur *args, int n, Position pos)
{
    char *chemin;
    FILE *f;
    long taille;
    char *source;

    (void)n;
    if (!exiger_texte(&args[0], pos, "inclure")) {
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (!chemin_est_fichier(chemin)) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le module « %s » est introuvable.",
                        args[0].comme.texte.donnees);
        free(chemin);
        return valeur_rien();
    }
    f = fopen(chemin, "rb");
    if (f == NULL) {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le module « %s » est introuvable.",
                        args[0].comme.texte.donnees);
        free(chemin);
        return valeur_rien();
    }
    fseek(f, 0, SEEK_END);
    taille = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (taille < 0) {
        fclose(f);
        free(chemin);
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Impossible de lire le module « %s ».",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    source = malloc((size_t)taille + 1);
    if (source == NULL) {
        fclose(f);
        free(chemin);
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    if (fread(source, 1, (size_t)taille, f) != (size_t)taille) {
        fclose(f);
        free(source);
        free(chemin);
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Impossible de lire le module « %s ».",
                        args[0].comme.texte.donnees);
        return valeur_rien();
    }
    fclose(f);
    source[taille] = '\0';
    {
        int resultat = interpreter_executer_inclusion(source, chemin);

        free(source);
        free(chemin);
        if (resultat != 0) {
            return valeur_rien();
        }
    }
    return valeur_rien();
}

/* ------------------------------------------------------------------
 * lire_json / écrire_json
 * ------------------------------------------------------------------ */
static Valeur nat_lire_json(Valeur *args, int n, Position pos)
{
    Valeur contenu;
    JsonErreur erreur;
    Valeur v;

    (void)n;
    if (!exiger_texte(&args[0], pos, "lire_json")) {
        return valeur_rien();
    }
    contenu = nat_lire_fichier(args, 1, pos);
    if (erreur_presente()) {
        return valeur_rien();
    }
    v = json_analyser_texte(contenu.comme.texte.donnees,
                            contenu.comme.texte.longueur, &erreur);
    valeur_liberer(&contenu);
    if (erreur.message[0] != '\0') {
        erreur_signaler(ERREUR_VALEUR, pos,
                        "Le texte fourni n’est pas un JSON valide "
                        "(ligne %d, colonne %d).",
                        erreur.ligne, erreur.colonne);
        valeur_liberer(&v);
        return valeur_rien();
    }
    return v;
}

static Valeur nat_ecrire_json(Valeur *args, int n, Position pos)
{
    bool echec = false;
    char *texte;
    char *chemin;
    Valeur valeur_texte_json;
    Valeur arguments[2];

    (void)n;
    if (!exiger_texte(&args[0], pos, "écrire_json")) {
        return valeur_rien();
    }
    texte = json_serialiser_valeur(&args[1], false, &echec, NULL);
    if (texte == NULL || echec) {
        free(texte);
        erreur_signaler(ERREUR_TYPE, pos,
                        "Cette valeur ne peut pas être représentée en JSON.");
        return valeur_rien();
    }
    chemin = chemin_resolu(args[0].comme.texte.donnees);
    if (chemin != NULL) {
        if (chemin_creer_parents(chemin)) {
            /* Les dossiers parents sont créés comme Path.mkdir(parents=True). */
        }
    }
    free(chemin);
    valeur_texte_json = valeur_texte_copie(texte);
    free(texte);
    arguments[0] = args[0];
    arguments[1] = valeur_texte_json;
    nat_ecrire_fichier(arguments, 2, pos);
    valeur_liberer(&valeur_texte_json);
    return valeur_rien();
}

/* ------------------------------------------------------------------
 * attendre
 * ------------------------------------------------------------------ */
static Valeur nat_attendre(Valeur *args, int n, Position pos)
{
    long millisecondes;

    (void)n;
    if (!exiger_entier(&args[0], pos, "attendre")) {
        return valeur_rien();
    }
    millisecondes = (long)args[0].comme.nombre;
    if (millisecondes < 0) {
        millisecondes = 0;
    }
#ifndef _WIN32
    {
        struct timespec duree;

        duree.tv_sec = millisecondes / 1000;
        duree.tv_nsec = (long)(millisecondes % 1000) * 1000000L;
        while (nanosleep(&duree, &duree) != 0 && errno == EINTR) {
            /* Reprend après une interruption par un signal. */
        }
    }
#else
    Sleep((DWORD)millisecondes);
#endif
    return valeur_rien();
}

/* ------------------------------------------------------------------
 * dossier_courant
 * ------------------------------------------------------------------ */
static Valeur nat_dossier_courant(Valeur *args, int n, Position pos)
{
    char *courant;
    Valeur v;

    (void)args;
    (void)n;
    (void)pos;
    courant = chemin_courant();
    if (courant == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return valeur_rien();
    }
    v = valeur_texte_copie(courant);
    free(courant);
    return v;
}

/* ------------------------------------------------------------------
 * 安装
 * ------------------------------------------------------------------ */
typedef struct {
    const char *nom;
    NativeFn appel;
    int arite;
    int arite_min;
    int arite_max;
} Definition;

static const Definition DEFINITIONS[] = {
    {"afficher", nat_afficher, 1, 0, 0},
    {"saisir", nat_saisir, 1, 0, 0},
    {"longueur", nat_longueur, 1, 0, 0},
    {"type_de", nat_type_de, 1, 0, 0},
    {"en_entier", nat_en_entier, 1, 0, 0},
    {"en_décimal", nat_en_decimal, 1, 0, 0},
    {"en_texte", nat_en_texte, 1, 0, 0},

    {"majuscules", nat_majuscules, 1, 0, 0},
    {"minuscules", nat_minuscules, 1, 0, 0},
    {"éplucher", nat_eplucher, 1, 0, 0},
    {"découper", nat_decouper, 2, 0, 0},
    {"découper_lignes", nat_decouper_lignes, 1, 0, 0},
    {"remplacer", nat_remplacer, 3, 0, 0},
    {"contient", nat_contient, 2, 0, 0},
    {"commence_par", nat_commence_par, 2, 0, 0},
    {"finit_par", nat_finit_par, 2, 0, 0},
    {"sous_chaine", nat_sous_chaine, 3, 0, 0},
    {"position_de", nat_position_de, 2, 0, 0},
    {"joindre", nat_joindre, 2, 0, 0},
    {"répéter", nat_repeter, 2, 0, 0},
    {"est_vide", nat_est_vide, 1, 0, 0},
    {"échapper_html", nat_echapper_html, 1, 0, 0},
    {"tronquer", nat_tronquer, 2, 0, 0},

    {"ajouter", nat_ajouter, 2, 0, 0},
    {"insérer", nat_inserer, 3, 0, 0},
    {"retirer", nat_retirer, 2, 0, 0},
    {"retirer_dernier", nat_retirer_dernier, 1, 0, 0},
    {"trier", nat_trier, 1, 0, 0},
    {"renverser", nat_renverser, 1, 0, 0},
    {"indice_de", nat_indice_de, 2, 0, 0},
    {"copier", nat_copier, 1, 0, 0},
    {"somme_de", nat_somme_de, 1, 0, 0},
    {"moyenne_de", nat_moyenne_de, 1, 0, 0},

    {"dictionnaire", nat_dictionnaire, 0, 0, 0},
    {"clés", nat_cles, 1, 0, 0},
    {"valeurs", nat_valeurs, 1, 0, 0},
    {"a_clé", nat_a_cle, 2, 0, 0},
    {"obtenir", nat_obtenir, 3, 0, 0},
    {"supprimer_clé", nat_supprimer_cle, 2, 0, 0},

    {"valeur_absolue", nat_valeur_absolue, 1, 0, 0},
    {"arrondir", nat_arrondir, -1, 1, 2},
    {"plancher", nat_plancher, 1, 0, 0},
    {"plafond", nat_plafond, 1, 0, 0},
    {"racine", nat_racine, 1, 0, 0},
    {"puissance", nat_puissance, 2, 0, 0},
    {"minimum", nat_minimum, 2, 0, 0},
    {"maximum", nat_maximum, 2, 0, 0},
    {"modulo", nat_modulo, 2, 0, 0},
    {"hasard", nat_hasard, 0, 0, 0},
    {"hasard_entier", nat_hasard_entier, 2, 0, 0},

    {"horodatage", nat_horodatage, 0, 0, 0},
    {"heure_iso", nat_heure_iso, 0, 0, 0},
    {"aujourd_hui", nat_aujourd_hui, 0, 0, 0},
    {"formater_date", nat_formater_date, 2, 0, 0},

    {"lire_fichier", nat_lire_fichier, 1, 0, 0},
    {"écrire_fichier", nat_ecrire_fichier, 2, 0, 0},
    {"ajouter_au_fichier", nat_ajouter_au_fichier, 2, 0, 0},
    {"fichier_existe", nat_fichier_existe, 1, 0, 0},
    {"supprimer_fichier", nat_supprimer_fichier, 1, 0, 0},

    {"code_caractère", nat_code_caractere, 1, 0, 0},
    {"caractère_de", nat_caractere_de, 1, 0, 0},
    {"tranche", nat_tranche, 3, 0, 0},
    {"remplir", nat_remplir, 2, 0, 0},
    {"mélanger", nat_melanger, 1, 0, 0},
    {"fusionner", nat_fusionner, 2, 0, 0},
    {"formater_nombre", nat_formater_nombre, 2, 0, 0},
    {"sans_accents", nat_sans_accents, 1, 0, 0},
    {"horodatage_ms", nat_horodatage_ms, 0, 0, 0},
    {"date_iso", nat_date_iso, 1, 0, 0},
    {"analyser_date", nat_analyser_date, 1, 0, 0},
    {"encoder_base64", nat_encoder_base64, 1, 0, 0},
    {"décoder_base64", nat_decoder_base64, 1, 0, 0},
    {"encoder_url", nat_encoder_url, 1, 0, 0},
    {"décoder_url", nat_decoder_url, 1, 0, 0},

    {"trier_par", nat_trier_par, 2, 0, 0},
    {"composantes_date", nat_composantes_date, 1, 0, 0},

    {"dossier_existe", nat_dossier_existe, 1, 0, 0},
    {"créer_dossier", nat_creer_dossier, 1, 0, 0},
    {"lister_dossier", nat_lister_dossier, 1, 0, 0},
    {"chemin_absolu", nat_chemin_absolu, 1, 0, 0},
    {"dossier_courant", nat_dossier_courant, 0, 0, 0},

    {"json_analyser", nat_json_analyser, 1, 0, 0},
    {"json_générer", nat_json_generer, 1, 0, 0},
    {"vers_json", nat_vers_json, 1, 0, 0},
    {"depuis_json", nat_depuis_json, 1, 0, 0},
    {"lire_json", nat_lire_json, 1, 0, 0},
    {"écrire_json", nat_ecrire_json, 2, 0, 0},

    {"empreinte_sha256", nat_empreinte_sha256, 1, 0, 0},
    {"hacher_mot_de_passe", nat_hacher_mot_de_passe, 1, 0, 0},
    {"vérifier_mot_de_passe", nat_verifier_mot_de_passe, 2, 0, 0},
    {"jeton_aléatoire", nat_jeton_aleatoire, 1, 0, 0},
    {"identifiant_unique", nat_identifiant_unique, 0, 0, 0},

    {"journaliser", nat_journaliser, 1, 0, 0},
    {"variable_environnement", nat_variable_environnement, 2, 0, 0},
    {"trier_lignes", nat_trier_lignes, 3, 0, 0},
    {"filtrer_rapide", nat_filtrer_rapide, 3, 0, 0},
    {"inclure", nat_inclure, 1, 0, 0},
    {"attendre", nat_attendre, 1, 0, 0},
};

static Native *g_natives = NULL;
static size_t g_nombre_natives = 0;

void primitives_installer(void)
{
    size_t total = sizeof DEFINITIONS / sizeof DEFINITIONS[0];

    srand((unsigned)time(NULL));

    g_natives = calloc(total, sizeof *g_natives);
    if (g_natives == NULL) {
        return;
    }
    g_nombre_natives = total;

    for (size_t i = 0; i < total; i++) {
        Valeur v;

        g_natives[i].nom = DEFINITIONS[i].nom;
        g_natives[i].appel = DEFINITIONS[i].appel;
        g_natives[i].arite = DEFINITIONS[i].arite;
        g_natives[i].arite_min = DEFINITIONS[i].arite_min;
        g_natives[i].arite_max = DEFINITIONS[i].arite_max;

        memset(&v, 0, sizeof v);
        v.type = V_NATIVE;
        v.comme.native = &g_natives[i];
        environnement_definir_global(DEFINITIONS[i].nom, v, false);
    }
}
