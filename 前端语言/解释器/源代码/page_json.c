/* ============================================================
 * page_json.c —— JSON natif pour Luciole
 *
 * Le format d’échange des requêtes est JSON, mais il ne sert jamais
 * d’intermédiaire d’interface : seules les données passent par JSON.
 * ============================================================ */

#include "page_json.h"

#include "page_util.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *texte;
    size_t longueur;
    size_t position;
    char *erreur;
} JsonAnalyseur;

static void signaler(JsonAnalyseur *a, const char *message)
{
    if (a->erreur == NULL) {
        PageTampon t;

        page_tampon_init(&t);
        page_tampon_ajouter_f(&t, "JSON position %zu : %s", a->position, message);
        a->erreur = page_dupliquer(t.donnees);
        page_tampon_liberer(&t);
    }
}

static void sauter_espaces(JsonAnalyseur *a)
{
    while (a->position < a->longueur) {
        char c = a->texte[a->position];

        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            a->position++;
        } else {
            break;
        }
    }
}

static bool valeur(JsonAnalyseur *a, Valeur *sortie);

static void ajouter_utf8(PageTampon *t, uint32_t cp)
{
    char tampon[4];

    if (cp < 0x80) {
        tampon[0] = (char)cp;
        page_tampon_ajouter(t, tampon, 1);
    } else if (cp < 0x800) {
        tampon[0] = (char)(0xC0 | (cp >> 6));
        tampon[1] = (char)(0x80 | (cp & 0x3F));
        page_tampon_ajouter(t, tampon, 2);
    } else if (cp < 0x10000) {
        tampon[0] = (char)(0xE0 | (cp >> 12));
        tampon[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tampon[2] = (char)(0x80 | (cp & 0x3F));
        page_tampon_ajouter(t, tampon, 3);
    } else {
        tampon[0] = (char)(0xF0 | (cp >> 18));
        tampon[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tampon[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tampon[3] = (char)(0x80 | (cp & 0x3F));
        page_tampon_ajouter(t, tampon, 4);
    }
}

static int hexa(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static char *chaine_json(JsonAnalyseur *a)
{
    PageTampon t;

    page_tampon_init(&t);
    a->position++; /* guillemet */
    while (a->position < a->longueur) {
        unsigned char c = (unsigned char)a->texte[a->position];

        if (c == '"') {
            a->position++;
            if (t.donnees == NULL) {
                page_tampon_ajouter_texte(&t, "");
            }
            return t.donnees;
        }
        if (c == '\\') {
            char code;

            a->position++;
            if (a->position >= a->longueur) {
                break;
            }
            code = a->texte[a->position++];
            switch (code) {
            case '"': page_tampon_ajouter_c(&t, '"'); break;
            case '\\': page_tampon_ajouter_c(&t, '\\'); break;
            case '/': page_tampon_ajouter_c(&t, '/'); break;
            case 'b': page_tampon_ajouter_c(&t, '\b'); break;
            case 'f': page_tampon_ajouter_c(&t, '\f'); break;
            case 'n': page_tampon_ajouter_c(&t, '\n'); break;
            case 'r': page_tampon_ajouter_c(&t, '\r'); break;
            case 't': page_tampon_ajouter_c(&t, '\t'); break;
            case 'u': {
                uint32_t cp = 0;

                if (a->position + 4 > a->longueur) {
                    signaler(a, "séquence \\u incomplète");
                    page_tampon_liberer(&t);
                    return NULL;
                }
                for (int i = 0; i < 4; i++) {
                    int v = hexa(a->texte[a->position + i]);

                    if (v < 0) {
                        signaler(a, "séquence \\u invalide");
                        page_tampon_liberer(&t);
                        return NULL;
                    }
                    cp = cp * 16 + (uint32_t)v;
                }
                a->position += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && a->position + 6 <= a->longueur &&
                    a->texte[a->position] == '\\' &&
                    a->texte[a->position + 1] == 'u') {
                    uint32_t bas = 0;

                    for (int i = 0; i < 4; i++) {
                        bas = bas * 16 + (uint32_t)hexa(a->texte[a->position + 2 + i]);
                    }
                    if (bas >= 0xDC00 && bas <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (bas - 0xDC00);
                        a->position += 6;
                    }
                }
                ajouter_utf8(&t, cp);
                break;
            }
            default:
                signaler(a, "échappement JSON inconnu");
                page_tampon_liberer(&t);
                return NULL;
            }
            continue;
        }
        if (c < 0x20) {
            signaler(a, "caractère de contrôle dans une chaîne");
            page_tampon_liberer(&t);
            return NULL;
        }
        page_tampon_ajouter_c(&t, (char)c);
        a->position++;
    }
    signaler(a, "chaîne JSON non terminée");
    page_tampon_liberer(&t);
    return NULL;
}

static bool objet(JsonAnalyseur *a, Valeur *sortie)
{
    *sortie = valeur_dictionnaire();
    a->position++; /* { */
    sauter_espaces(a);
    if (a->position < a->longueur && a->texte[a->position] == '}') {
        a->position++;
        return true;
    }
    for (;;) {
        char *cle;
        Valeur v = valeur_rien();

        sauter_espaces(a);
        if (a->position >= a->longueur || a->texte[a->position] != '"') {
            signaler(a, "clé d’objet attendue");
            return false;
        }
        cle = chaine_json(a);
        if (cle == NULL) {
            return false;
        }
        sauter_espaces(a);
        if (a->position >= a->longueur || a->texte[a->position] != ':') {
            free(cle);
            signaler(a, "« : » attendu après la clé");
            return false;
        }
        a->position++;
        if (!valeur(a, &v)) {
            free(cle);
            return false;
        }
        dictionnaire_definir(sortie->comme.objet, cle, v);
        free(cle);
        sauter_espaces(a);
        if (a->position < a->longueur && a->texte[a->position] == ',') {
            a->position++;
            continue;
        }
        if (a->position < a->longueur && a->texte[a->position] == '}') {
            a->position++;
            return true;
        }
        signaler(a, "« } » attendu");
        return false;
    }
}

static bool tableau(JsonAnalyseur *a, Valeur *sortie)
{
    *sortie = valeur_liste();
    a->position++; /* [ */
    sauter_espaces(a);
    if (a->position < a->longueur && a->texte[a->position] == ']') {
        a->position++;
        return true;
    }
    for (;;) {
        Valeur v = valeur_rien();

        if (!valeur(a, &v)) {
            return false;
        }
        liste_ajouter(sortie->comme.objet, v);
        sauter_espaces(a);
        if (a->position < a->longueur && a->texte[a->position] == ',') {
            a->position++;
            continue;
        }
        if (a->position < a->longueur && a->texte[a->position] == ']') {
            a->position++;
            return true;
        }
        signaler(a, "« ] » attendu");
        return false;
    }
}

static bool valeur(JsonAnalyseur *a, Valeur *sortie)
{
    sauter_espaces(a);
    if (a->position >= a->longueur) {
        signaler(a, "valeur JSON attendue");
        return false;
    }
    switch (a->texte[a->position]) {
    case '{':
        return objet(a, sortie);
    case '[':
        return tableau(a, sortie);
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
        if (a->position + 4 <= a->longueur &&
            memcmp(a->texte + a->position, "true", 4) == 0) {
            a->position += 4;
            *sortie = valeur_booleen(true);
            return true;
        }
        break;
    case 'f':
        if (a->position + 5 <= a->longueur &&
            memcmp(a->texte + a->position, "false", 5) == 0) {
            a->position += 5;
            *sortie = valeur_booleen(false);
            return true;
        }
        break;
    case 'n':
        if (a->position + 4 <= a->longueur &&
            memcmp(a->texte + a->position, "null", 4) == 0) {
            a->position += 4;
            *sortie = valeur_rien();
            return true;
        }
        break;
    default: {
        char *fin = NULL;
        double d;

        d = strtod(a->texte + a->position, &fin);
        if (fin != NULL && fin != a->texte + a->position) {
            bool entier = true;
            size_t consomme = (size_t)(fin - (a->texte + a->position));

            for (size_t i = 0; i < consomme; i++) {
                if (a->texte[a->position + i] == '.' ||
                    a->texte[a->position + i] == 'e' ||
                    a->texte[a->position + i] == 'E') {
                    entier = false;
                }
            }
            a->position += consomme;
            *sortie = valeur_nombre(d, entier);
            return true;
        }
        break;
    }
    }
    signaler(a, "valeur JSON invalide");
    return false;
}

Valeur page_json_analyser(const char *texte, size_t longueur, char **erreur)
{
    JsonAnalyseur a;
    Valeur sortie = valeur_rien();

    memset(&a, 0, sizeof a);
    a.texte = texte;
    a.longueur = longueur;
    if (!valeur(&a, &sortie)) {
        if (erreur != NULL) {
            *erreur = a.erreur != NULL ? a.erreur : page_dupliquer("JSON invalide");
        } else {
            free(a.erreur);
        }
        return valeur_rien();
    }
    sauter_espaces(&a);
    if (a.position < a.longueur) {
        signaler(&a, "texte après la valeur JSON");
        if (erreur != NULL) {
            *erreur = a.erreur;
        } else {
            free(a.erreur);
        }
        valeur_liberer(&sortie);
        return valeur_rien();
    }
    if (erreur != NULL) {
        *erreur = NULL;
    }
    return sortie;
}

static void echapper(PageTampon *t, const char *texte, size_t longueur)
{
    page_tampon_ajouter_c(t, '"');
    for (size_t i = 0; i < longueur; i++) {
        unsigned char c = (unsigned char)texte[i];

        switch (c) {
        case '"': page_tampon_ajouter_texte(t, "\\\""); break;
        case '\\': page_tampon_ajouter_texte(t, "\\\\"); break;
        case '\n': page_tampon_ajouter_texte(t, "\\n"); break;
        case '\r': page_tampon_ajouter_texte(t, "\\r"); break;
        case '\t': page_tampon_ajouter_texte(t, "\\t"); break;
        default:
            if (c < 0x20) {
                page_tampon_ajouter_f(t, "\\u%04x", c);
            } else {
                page_tampon_ajouter_c(t, (char)c);
            }
        }
    }
    page_tampon_ajouter_c(t, '"');
}

static void serialiser(PageTampon *t, const Valeur *v)
{
    char tampon[64];

    if (v == NULL) {
        page_tampon_ajouter_texte(t, "null");
        return;
    }
    switch (v->type) {
    case V_RIEN:
        page_tampon_ajouter_texte(t, "null");
        return;
    case V_BOOLEEN:
        page_tampon_ajouter_texte(t, v->comme.booleen ? "true" : "false");
        return;
    case V_NOMBRE:
        if (v->grand != NULL) {
            page_tampon_ajouter_texte(t, v->grand);
        } else if (v->comme.texte.entier) {
            snprintf(tampon, sizeof tampon, "%.0f", v->comme.nombre);
            page_tampon_ajouter_texte(t, tampon);
        } else {
            snprintf(tampon, sizeof tampon, "%.17g", v->comme.nombre);
            page_tampon_ajouter_texte(t, tampon);
        }
        return;
    case V_TEXTE:
        echapper(t, v->comme.texte.donnees != NULL ? v->comme.texte.donnees : "",
                 v->comme.texte.longueur);
        return;
    case V_LISTE: {
        size_t n = liste_taille(v->comme.objet);

        page_tampon_ajouter_c(t, '[');
        for (size_t i = 0; i < n; i++) {
            Valeur e = liste_obtenir(v->comme.objet, i);

            if (i > 0) {
                page_tampon_ajouter_c(t, ',');
            }
            serialiser(t, &e);
            valeur_liberer(&e);
        }
        page_tampon_ajouter_c(t, ']');
        return;
    }
    case V_DICTIONNAIRE: {
        size_t n = dictionnaire_taille(v->comme.objet);

        page_tampon_ajouter_c(t, '{');
        for (size_t i = 0; i < n; i++) {
            const char *cle = dictionnaire_cle_a(v->comme.objet, i);
            Valeur e = dictionnaire_valeur_a(v->comme.objet, i);

            if (i > 0) {
                page_tampon_ajouter_c(t, ',');
            }
            echapper(t, cle != NULL ? cle : "", cle != NULL ? strlen(cle) : 0);
            page_tampon_ajouter_c(t, ':');
            serialiser(t, &e);
            valeur_liberer(&e);
        }
        page_tampon_ajouter_c(t, '}');
        return;
    }
    default:
        page_tampon_ajouter_texte(t, "null");
        return;
    }
}

char *page_json_serialiser(const Valeur *valeur)
{
    PageTampon t;

    page_tampon_init(&t);
    serialiser(&t, valeur);
    if (t.donnees == NULL) {
        return page_dupliquer("null");
    }
    return t.donnees;
}
