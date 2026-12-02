/* ============================================================
 * json.c —— JSON natif de l’interpréteur
 *
 * Le format suit la convention JSON compacte : UTF-8 brut, séparateurs
 * "," et ":", entiers écrits sans point décimal, « rien » devenant
 * null. Les messages et les positions d’erreur suivent la convention
 * ligne/colonne en caractères.
 * ============================================================ */

#include "json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Profondeur d’imbrication maximale : au-delà, l’erreur est signalée au
 * lieu de laisser la pile déborder (les structures cycliques des listes
 * et dictionnaires ne sont pas représentables en JSON). */
#define JSON_PROFONDEUR_MAX 200

/* ------------------------------------------------------------------
 * Tampon de sortie
 * ------------------------------------------------------------------ */
typedef struct {
    char *donnees;
    size_t longueur;
    size_t capacite;
} TamponJson;

static bool tampon_reserver(TamponJson *t, size_t supplement)
{
    if (t->longueur + supplement + 1 > t->capacite) {
        size_t n = t->capacite == 0 ? 128 : t->capacite;
        char *agrandi;

        while (n < t->longueur + supplement + 1) {
            n *= 2;
        }
        agrandi = realloc(t->donnees, n);
        if (agrandi == NULL) {
            return false;
        }
        t->donnees = agrandi;
        t->capacite = n;
    }
    return true;
}

static void tampon_ajouter(TamponJson *t, const char *texte, size_t longueur)
{
    if (!tampon_reserver(t, longueur)) {
        return;
    }
    if (longueur > 0) {
        memcpy(t->donnees + t->longueur, texte, longueur);
    }
    t->longueur += longueur;
    t->donnees[t->longueur] = '\0';
}

static void tampon_c(TamponJson *t, char c)
{
    tampon_ajouter(t, &c, 1);
}

static void tampon_texte(TamponJson *t, const char *texte)
{
    tampon_ajouter(t, texte, strlen(texte));
}

/* ------------------------------------------------------------------
 * Analyse
 * ------------------------------------------------------------------ */
typedef struct {
    const char *texte;
    size_t longueur;
    size_t position;    /* octets consommés */
    size_t caracteres;  /* caractères consommés (colonnes en caractères) */
    int profondeur;     /* imbrication courante */
    bool echec;
    JsonErreur *erreur;
} JsonAnalyseur;

static unsigned char pic(JsonAnalyseur *a)
{
    return a->position < a->longueur ? (unsigned char)a->texte[a->position] : 0;
}

static void avancer(JsonAnalyseur *a)
{
    if (a->position >= a->longueur) {
        return;
    }
    if (((unsigned char)a->texte[a->position] & 0xC0) != 0x80) {
        a->caracteres++;
    }
    a->position++;
}

static size_t compter_caracteres(const char *texte, size_t octets)
{
    size_t n = 0;

    for (size_t i = 0; i < octets && texte[i] != '\0'; i++) {
        if (((unsigned char)texte[i] & 0xC0) != 0x80) {
            n++;
        }
    }
    return n;
}

static void position_ligne_colonne(const char *texte, size_t longueur,
                                   size_t caracteres, int *ligne, int *colonne)
{
    size_t i = 0;
    size_t l = 1;
    size_t debut_ligne = 0;
    size_t restants = caracteres;

    while (i < longueur && restants > 0) {
        if (texte[i] == '\n') {
            l++;
            debut_ligne = i + 1;
        }
        if (((unsigned char)texte[i] & 0xC0) != 0x80) {
            restants--;
        }
        i++;
    }
    *ligne = (int)l;
    *colonne = (int)(compter_caracteres(texte, i) -
                     compter_caracteres(texte, debut_ligne)) + 1;
}

/* Signale une erreur à la position courante (ou à position_caractere). */
static void signaler_a(JsonAnalyseur *a, const char *message,
                       size_t position_caractere)
{
    if (a->echec) {
        return;
    }
    a->echec = true;
    if (a->erreur != NULL) {
        snprintf(a->erreur->message, sizeof a->erreur->message, "%s", message);
        a->erreur->position = position_caractere;
        position_ligne_colonne(a->texte, a->longueur, position_caractere,
                               &a->erreur->ligne, &a->erreur->colonne);
    }
}

static void signaler(JsonAnalyseur *a, const char *message)
{
    signaler_a(a, message, a->caracteres);
}

static void sauter_espaces(JsonAnalyseur *a)
{
    for (;;) {
        unsigned char c = pic(a);

        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            avancer(a);
        } else {
            return;
        }
    }
}

static bool valeur_json(JsonAnalyseur *a, Valeur *sortie);

static void ajouter_utf8(TamponJson *t, uint32_t cp)
{
    char tampon[4];
    size_t n;

    if (cp < 0x80) {
        tampon[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        tampon[0] = (char)(0xC0 | (cp >> 6));
        tampon[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        tampon[0] = (char)(0xE0 | (cp >> 12));
        tampon[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tampon[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        tampon[0] = (char)(0xF0 | (cp >> 18));
        tampon[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tampon[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tampon[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    tampon_ajouter(t, tampon, n);
}

static int hexa(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Lit une chaîne JSON ; renvoie une chaîne allouée ou NULL après
 * signalement. Les positions d’erreur sont comptées en caractères. */
static char *chaine_json(JsonAnalyseur *a)
{
    TamponJson t;
    size_t depart = a->caracteres;

    memset(&t, 0, sizeof t);
    avancer(a); /* guillemet ouvrant */
    for (;;) {
        unsigned char c;
        size_t position = a->caracteres;

        if (a->position >= a->longueur) {
            signaler_a(a, "Unterminated string starting at", depart);
            free(t.donnees);
            return NULL;
        }
        c = pic(a);
        if (c == '"') {
            avancer(a);
            if (t.donnees == NULL) {
                t.donnees = malloc(1);
                if (t.donnees == NULL) {
                    erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                                    "Mémoire insuffisante.");
                    return NULL;
                }
                t.donnees[0] = '\0';
            }
            return t.donnees;
        }
        if (c == '\\') {
            unsigned char code;

            avancer(a);
            if (a->position >= a->longueur) {
                signaler_a(a, "Unterminated string starting at", depart);
                free(t.donnees);
                return NULL;
            }
            code = pic(a);
            switch (code) {
            case '"': tampon_c(&t, '"'); break;
            case '\\': tampon_c(&t, '\\'); break;
            case '/': tampon_c(&t, '/'); break;
            case 'b': tampon_c(&t, '\b'); break;
            case 'f': tampon_c(&t, '\f'); break;
            case 'n': tampon_c(&t, '\n'); break;
            case 'r': tampon_c(&t, '\r'); break;
            case 't': tampon_c(&t, '\t'); break;
            case 'u': {
                uint32_t cp = 0;

                if (a->longueur - a->position < 5) {
                    signaler_a(a, "Invalid \\uXXXX escape", position);
                    free(t.donnees);
                    return NULL;
                }
                for (int i = 1; i <= 4; i++) {
                    int v = hexa((unsigned char)a->texte[a->position + i]);

                    if (v < 0) {
                        signaler_a(a, "Invalid \\uXXXX escape", position);
                        free(t.donnees);
                        return NULL;
                    }
                    cp = cp * 16 + (uint32_t)v;
                }
                for (int i = 0; i < 5; i++) {
                    avancer(a);
                }
                if (cp >= 0xD800 && cp <= 0xDBFF &&
                    a->longueur - a->position >= 6 &&
                    a->texte[a->position] == '\\' &&
                    a->texte[a->position + 1] == 'u') {
                    uint32_t bas = 0;
                    bool valide = true;

                    for (int i = 0; i < 4; i++) {
                        int v = hexa((unsigned char)a->texte[a->position + 2 + i]);

                        if (v < 0) {
                            valide = false;
                            break;
                        }
                        bas = bas * 16 + (uint32_t)v;
                    }
                    if (valide && bas >= 0xDC00 && bas <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (bas - 0xDC00);
                        for (int i = 0; i < 6; i++) {
                            avancer(a);
                        }
                    }
                }
                ajouter_utf8(&t, cp);
                continue;
            }
            default:
                signaler_a(a, "Invalid \\escape", position);
                free(t.donnees);
                return NULL;
            }
            avancer(a);
            continue;
        }
        if (c < 0x20) {
            signaler_a(a, "Invalid control character at", position);
            free(t.donnees);
            return NULL;
        }
        tampon_c(&t, (char)c);
        avancer(a);
    }
}

static bool objet_json(JsonAnalyseur *a, Valeur *sortie)
{
    *sortie = valeur_dictionnaire();
    avancer(a); /* { */
    sauter_espaces(a);
    if (pic(a) == '}') {
        avancer(a);
        return true;
    }
    for (;;) {
        char *cle;
        Valeur v = valeur_rien();

        sauter_espaces(a);
        if (pic(a) != '"') {
            signaler(a, "Expecting property name enclosed in double quotes");
            return false;
        }
        cle = chaine_json(a);
        if (cle == NULL) {
            return false;
        }
        sauter_espaces(a);
        if (pic(a) != ':') {
            free(cle);
            signaler(a, "Expecting ':' delimiter");
            return false;
        }
        avancer(a);
        if (!valeur_json(a, &v)) {
            free(cle);
            return false;
        }
        dictionnaire_definir(sortie->comme.objet, cle, v);
        free(cle);
        sauter_espaces(a);
        if (pic(a) == ',') {
            size_t virgule = a->caracteres;

            avancer(a);
            sauter_espaces(a);
            if (pic(a) == '}') {
                signaler(a, "Illegal trailing comma before end of object");
                (void)virgule;
                return false;
            }
            continue;
        }
        if (pic(a) == '}') {
            avancer(a);
            return true;
        }
        signaler(a, "Expecting ',' delimiter");
        return false;
    }
}

static bool tableau_json(JsonAnalyseur *a, Valeur *sortie)
{
    *sortie = valeur_liste();
    avancer(a); /* [ */
    sauter_espaces(a);
    if (pic(a) == ']') {
        avancer(a);
        return true;
    }
    for (;;) {
        Valeur v = valeur_rien();

        if (!valeur_json(a, &v)) {
            return false;
        }
        liste_ajouter(sortie->comme.objet, v);
        sauter_espaces(a);
        if (pic(a) == ',') {
            size_t virgule = a->caracteres;

            avancer(a);
            sauter_espaces(a);
            if (pic(a) == ']') {
                signaler_a(a, "Illegal trailing comma before end of array",
                           virgule);
                return false;
            }
            continue;
        }
        if (pic(a) == ']') {
            avancer(a);
            return true;
        }
        signaler(a, "Expecting ',' delimiter");
        return false;
    }
}

/* Lit un nombre selon la grammaire JSON ; renvoie false si aucun nombre
 * n’est présent (la position est alors restaurée). */
static bool nombre_json(JsonAnalyseur *a, Valeur *sortie)
{
    size_t debut = a->position;
    size_t debut_caracteres = a->caracteres;
    bool reel = false;
    char *texte;

    if (pic(a) == '-') {
        avancer(a);
    }
    if (pic(a) >= '1' && pic(a) <= '9') {
        while (pic(a) >= '0' && pic(a) <= '9') {
            avancer(a);
        }
    } else if (pic(a) == '0') {
        avancer(a);
    } else {
        a->position = debut;
        a->caracteres = debut_caracteres;
        return false;
    }
    if (pic(a) == '.') {
        size_t sauvegarde = a->position;
        size_t sauvegarde_car = a->caracteres;

        avancer(a);
        if (pic(a) >= '0' && pic(a) <= '9') {
            reel = true;
            while (pic(a) >= '0' && pic(a) <= '9') {
                avancer(a);
            }
        } else {
            a->position = sauvegarde;
            a->caracteres = sauvegarde_car;
        }
    }
    if (pic(a) == 'e' || pic(a) == 'E') {
        size_t sauvegarde = a->position;
        size_t sauvegarde_car = a->caracteres;

        avancer(a);
        if (pic(a) == '+' || pic(a) == '-') {
            avancer(a);
        }
        if (pic(a) >= '0' && pic(a) <= '9') {
            reel = true;
            while (pic(a) >= '0' && pic(a) <= '9') {
                avancer(a);
            }
        } else {
            a->position = sauvegarde;
            a->caracteres = sauvegarde_car;
        }
    }

    texte = malloc(a->position - debut + 1);
    if (texte == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, (Position){NULL, 0, 0},
                        "Mémoire insuffisante.");
        return false;
    }
    memcpy(texte, a->texte + debut, a->position - debut);
    texte[a->position - debut] = '\0';
    if (reel) {
        *sortie = valeur_nombre(strtod(texte, NULL), false);
    } else if (strcmp(texte, "-0") == 0) {
        /* « -0 » est lu comme l’entier 0, sans signe. */
        *sortie = valeur_nombre(0.0, true);
    } else {
        /* Les entiers passent par la représentation décimale exacte :
         * « 25 » reste un entier, un très grand entier reste exact. */
        *sortie = valeur_grand(texte);
    }
    free(texte);
    return true;
}

static bool valeur_json(JsonAnalyseur *a, Valeur *sortie)
{
    sauter_espaces(a);
    if (a->position >= a->longueur) {
        signaler(a, "Expecting value");
        return false;
    }
    if (a->profondeur >= JSON_PROFONDEUR_MAX) {
        signaler(a, "Maximum recursion depth exceeded");
        return false;
    }
    switch (pic(a)) {
    case '{': {
        bool ok;

        a->profondeur++;
        ok = objet_json(a, sortie);
        a->profondeur--;
        return ok;
    }
    case '[': {
        bool ok;

        a->profondeur++;
        ok = tableau_json(a, sortie);
        a->profondeur--;
        return ok;
    }
    case '"': {
        char *texte = chaine_json(a);

        if (texte == NULL) {
            return false;
        }
        *sortie = valeur_texte_copie(texte);
        free(texte);
        return true;
    }
    case 't':
        if (a->longueur - a->position >= 4 &&
            memcmp(a->texte + a->position, "true", 4) == 0) {
            a->position += 4;
            a->caracteres += 4;
            *sortie = valeur_booleen(true);
            return true;
        }
        break;
    case 'f':
        if (a->longueur - a->position >= 5 &&
            memcmp(a->texte + a->position, "false", 5) == 0) {
            a->position += 5;
            a->caracteres += 5;
            *sortie = valeur_booleen(false);
            return true;
        }
        break;
    case 'n':
        if (a->longueur - a->position >= 4 &&
            memcmp(a->texte + a->position, "null", 4) == 0) {
            a->position += 4;
            a->caracteres += 4;
            *sortie = valeur_rien();
            return true;
        }
        break;
    case 'N':
        if (a->longueur - a->position >= 3 &&
            memcmp(a->texte + a->position, "NaN", 3) == 0) {
            a->position += 3;
            a->caracteres += 3;
            *sortie = valeur_nombre(NAN, false);
            return true;
        }
        break;
    case 'I':
        if (a->longueur - a->position >= 8 &&
            memcmp(a->texte + a->position, "Infinity", 8) == 0) {
            a->position += 8;
            a->caracteres += 8;
            *sortie = valeur_nombre(INFINITY, false);
            return true;
        }
        break;
    case '-':
        if (a->longueur - a->position >= 9 &&
            memcmp(a->texte + a->position, "-Infinity", 9) == 0) {
            a->position += 9;
            a->caracteres += 9;
            *sortie = valeur_nombre(-INFINITY, false);
            return true;
        }
        if (nombre_json(a, sortie)) {
            return true;
        }
        break;
    default:
        if (nombre_json(a, sortie)) {
            return true;
        }
        break;
    }
    signaler(a, "Expecting value");
    return false;
}

Valeur json_analyser_texte(const char *texte, size_t longueur,
                           JsonErreur *erreur)
{
    JsonAnalyseur a;
    Valeur sortie = valeur_rien();

    memset(&a, 0, sizeof a);
    a.texte = texte != NULL ? texte : "";
    a.longueur = texte != NULL ? longueur : 0;
    a.erreur = erreur;
    if (erreur != NULL) {
        memset(erreur, 0, sizeof *erreur);
    }

    /* Le BOM en tête est refusé. */
    if (a.longueur >= 3 && (unsigned char)a.texte[0] == 0xEF &&
        (unsigned char)a.texte[1] == 0xBB && (unsigned char)a.texte[2] == 0xBF) {
        if (erreur != NULL) {
            snprintf(erreur->message, sizeof erreur->message,
                     "Unexpected UTF-8 BOM (decode using utf-8-sig)");
            erreur->position = 0;
            erreur->ligne = 1;
            erreur->colonne = 1;
        }
        return valeur_rien();
    }

    if (!valeur_json(&a, &sortie)) {
        valeur_liberer(&sortie);
        return valeur_rien();
    }
    sauter_espaces(&a);
    if (a.position < a.longueur) {
        signaler(&a, "Extra data");
        valeur_liberer(&sortie);
        return valeur_rien();
    }
    return sortie;
}

/* ------------------------------------------------------------------
 * Sérialisation
 * ------------------------------------------------------------------ */
static void echapper_chaine(TamponJson *t, const char *texte, size_t longueur)
{
    tampon_c(t, '"');
    for (size_t i = 0; i < longueur; i++) {
        unsigned char c = (unsigned char)texte[i];

        switch (c) {
        case '"': tampon_texte(t, "\\\""); break;
        case '\\': tampon_texte(t, "\\\\"); break;
        case '\b': tampon_texte(t, "\\b"); break;
        case '\f': tampon_texte(t, "\\f"); break;
        case '\n': tampon_texte(t, "\\n"); break;
        case '\r': tampon_texte(t, "\\r"); break;
        case '\t': tampon_texte(t, "\\t"); break;
        default:
            if (c < 0x20) {
                char tampon[8];

                snprintf(tampon, sizeof tampon, "\\u%04x", c);
                tampon_texte(t, tampon);
            } else {
                tampon_c(t, (char)c);
            }
            break;
        }
    }
    tampon_c(t, '"');
}

/* Écrit un décimal avec la notation la plus courte : notation
 * scientifique quand l’exposant sort de [-4, 16), point décimal
 * toujours présent. */
static void decimal_vers_texte(double valeur, char *sortie, size_t taille)
{
    char scientifique[64];
    char chiffres[32];
    int exposant;
    int precision;
    bool negatif = signbit(valeur) != 0;
    double absolu = fabs(valeur);
    size_t j = 0;

    if (isnan(valeur)) {
        snprintf(sortie, taille, "NaN");
        return;
    }
    if (isinf(valeur)) {
        snprintf(sortie, taille, valeur < 0 ? "-Infinity" : "Infinity");
        return;
    }

    /* Plus courte représentation qui relit exactement la même valeur. */
    for (precision = 1; precision <= 17; precision++) {
        snprintf(scientifique, sizeof scientifique, "%.*e", precision - 1,
                 absolu);
        if (strtod(scientifique, NULL) == absolu) {
            break;
        }
    }
    if (precision > 17) {
        precision = 17;
    }

    {
        const char *p = scientifique;
        size_t n = 0;

        while (*p != '\0' && *p != 'e' && *p != 'E') {
            if (*p >= '0' && *p <= '9' && n + 1 < sizeof chiffres) {
                chiffres[n++] = *p;
            }
            p++;
        }
        chiffres[n] = '\0';
        exposant = (*p == 'e' || *p == 'E') ? (int)strtol(p + 1, NULL, 10) : 0;
        while (n > 1 && chiffres[n - 1] == '0') {
            chiffres[--n] = '\0';
        }

        if (negatif) {
            sortie[j++] = '-';
        }
        if (exposant > -5 && exposant < 16) {
            int decalage = exposant + 1;

            if (decalage <= 0) {
                sortie[j++] = '0';
                sortie[j++] = '.';
                for (int k = 0; k < -decalage && j + 1 < taille; k++) {
                    sortie[j++] = '0';
                }
                for (size_t k = 0; k < n && j + 1 < taille; k++) {
                    sortie[j++] = chiffres[k];
                }
            } else if ((size_t)decalage >= n) {
                for (size_t k = 0; k < n && j + 1 < taille; k++) {
                    sortie[j++] = chiffres[k];
                }
                for (size_t k = n; k < (size_t)decalage && j + 1 < taille; k++) {
                    sortie[j++] = '0';
                }
                sortie[j++] = '.';
                sortie[j++] = '0';
            } else {
                for (int k = 0; k < decalage && j + 1 < taille; k++) {
                    sortie[j++] = chiffres[k];
                }
                sortie[j++] = '.';
                for (size_t k = (size_t)decalage; k < n && j + 1 < taille; k++) {
                    sortie[j++] = chiffres[k];
                }
            }
        } else {
            char exposant_texte[16];
            int e = exposant;
            char chiffres_exp[8];
            int m = 0;
            int k = 0;

            sortie[j++] = chiffres[0];
            if (n > 1) {
                sortie[j++] = '.';
                for (size_t x = 1; x < n && j + 1 < taille; x++) {
                    sortie[j++] = chiffres[x];
                }
            }
            if (e < 0) {
                e = -e;
            }
            do {
                chiffres_exp[m++] = (char)('0' + e % 10);
                e /= 10;
            } while (e > 0 && m < (int)sizeof chiffres_exp);
            exposant_texte[k++] = 'e';
            exposant_texte[k++] = exposant < 0 ? '-' : '+';
            if (m < 2) {
                exposant_texte[k++] = '0';
            }
            while (m > 0) {
                exposant_texte[k++] = chiffres_exp[--m];
            }
            exposant_texte[k] = '\0';
            for (k = 0; exposant_texte[k] != '\0' && j + 1 < taille; k++) {
                sortie[j++] = exposant_texte[k];
            }
        }
        sortie[j] = '\0';
    }
}

static void serialiser(TamponJson *t, const Valeur *v, bool strict,
                       bool *echec, const char **type_echec, int profondeur)
{
    if (v == NULL) {
        tampon_texte(t, "null");
        return;
    }
    if (profondeur > JSON_PROFONDEUR_MAX) {
        /* Référence circulaire ou imbrication démesurée : une erreur
         * de conversion est signalée. */
        if (echec != NULL) {
            *echec = true;
        }
        if (type_echec != NULL) {
            *type_echec = "référence circulaire";
        }
        return;
    }
    switch (v->type) {
    case V_RIEN:
        tampon_texte(t, "null");
        return;
    case V_BOOLEEN:
        tampon_texte(t, v->comme.booleen ? "true" : "false");
        return;
    case V_NOMBRE: {
        char tampon[64];

        if (v->grand != NULL) {
            tampon_texte(t, v->grand);
        } else if (v->comme.texte.entier) {
            snprintf(tampon, sizeof tampon, "%.0f", v->comme.nombre);
            tampon_texte(t, tampon);
        } else {
            decimal_vers_texte(v->comme.nombre, tampon, sizeof tampon);
            tampon_texte(t, tampon);
        }
        return;
    }
    case V_TEXTE:
        echapper_chaine(t, v->comme.texte.donnees != NULL
                               ? v->comme.texte.donnees
                               : "",
                        v->comme.texte.longueur);
        return;
    case V_LISTE: {
        size_t n = liste_taille(v->comme.objet);

        tampon_c(t, '[');
        for (size_t i = 0; i < n; i++) {
            Valeur e = liste_obtenir(v->comme.objet, i);

            if (i > 0) {
                tampon_c(t, ',');
            }
            serialiser(t, &e, strict, echec, type_echec, profondeur + 1);
            valeur_liberer(&e);
        }
        tampon_c(t, ']');
        return;
    }
    case V_DICTIONNAIRE: {
        size_t n = dictionnaire_taille(v->comme.objet);

        tampon_c(t, '{');
        for (size_t i = 0; i < n; i++) {
            const char *cle = dictionnaire_cle_a(v->comme.objet, i);
            Valeur e = dictionnaire_valeur_a(v->comme.objet, i);

            if (i > 0) {
                tampon_c(t, ',');
            }
            echapper_chaine(t, cle != NULL ? cle : "",
                            cle != NULL ? strlen(cle) : 0);
            tampon_c(t, ':');
            serialiser(t, &e, strict, echec, type_echec, profondeur + 1);
            valeur_liberer(&e);
        }
        tampon_c(t, '}');
        return;
    }
    default: {
        /* Fonctions : échec explicite en mode strict ; texte affichable
         * en mode permissif, comme le fait « json_générer ». */
        if (strict) {
            if (echec != NULL) {
                *echec = true;
            }
            if (type_echec != NULL) {
                *type_echec = nom_type_valeur(v);
            }
            tampon_texte(t, "null");
            return;
        }
        {
            char *texte = valeur_vers_texte(v);

            if (texte != NULL) {
                echapper_chaine(t, texte, strlen(texte));
                free(texte);
            } else {
                tampon_texte(t, "null");
            }
        }
        return;
    }
    }
}

char *json_serialiser_valeur(const Valeur *valeur, bool strict, bool *echec,
                             const char **type_echec)
{
    TamponJson t;

    memset(&t, 0, sizeof t);
    if (echec != NULL) {
        *echec = false;
    }
    if (type_echec != NULL) {
        *type_echec = NULL;
    }
    serialiser(&t, valeur, strict, echec, type_echec, 0);
    if (t.donnees == NULL) {
        t.donnees = malloc(5);
        if (t.donnees == NULL) {
            return NULL;
        }
        memcpy(t.donnees, "null", 5);
    }
    return t.donnees;
}
