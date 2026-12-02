/* ============================================================
 * erreur.c —— 错误报告与法语信息
 * ============================================================ */

#include "luciole.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static TypeErreur g_type;
static Position g_position;
static char g_message[1024];
static bool g_presente = false;

const char *libelle_erreur(TypeErreur type)
{
    switch (type) {
    case ERREUR_LEXICALE:  return "Erreur lexicale";
    case ERREUR_SYNTAXE:   return "Erreur de syntaxe";
    case ERREUR_NOM:       return "Erreur de nom";
    case ERREUR_LIAISON:   return "Erreur de liaison";
    case ERREUR_TYPE:      return "Erreur de type";
    case ERREUR_VALEUR:    return "Erreur de valeur";
    case ERREUR_EXECUTION: return "Erreur d’exécution";
    case ERREUR_MEMOIRE:   return "Erreur de mémoire";
    }
    return "Erreur";
}

void erreur_reinitialiser(void)
{
    g_presente = false;
    g_message[0] = '\0';
}

void erreur_signaler(TypeErreur type, Position pos, const char *format, ...)
{
    va_list arguments;

    if (g_presente) {
        return; /* 保留第一个错误 */
    }

    g_type = type;
    g_position = pos;
    va_start(arguments, format);
    vsnprintf(g_message, sizeof g_message, format, arguments);
    va_end(arguments);
    g_presente = true;
}

bool erreur_presente(void)
{
    return g_presente;
}

TypeErreur erreur_type_courante(void)
{
    return g_type;
}

const char *erreur_message_courant(void)
{
    return g_message;
}

Position erreur_position_courante(void)
{
    return g_position;
}

static size_t longueur_utf8(const char *p)
{
    unsigned char c = (unsigned char)p[0];

    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

/* Affiche une ligne en développant les tabulations (arrêt tous les
 * 4 caractères) ; renvoie la colonne d’affichage. */
static int afficher_ligne_developpee(FILE *flux, const char *debut,
                                     const char *fin)
{
    const char *p = debut;
    int colonne = 0;

    while (p < fin) {
        if (*p == '\t') {
            int espaces = 4 - (colonne % 4);
            for (int i = 0; i < espaces; i++) {
                fputc(' ', flux);
            }
            colonne += espaces;
            p++;
        } else {
            size_t n = longueur_utf8(p);
            if (p + n > fin) {
                n = 1;
            }
            fwrite(p, 1, n, flux);
            colonne++;
            p += n;
        }
    }
    return colonne;
}

void erreur_afficher(FILE *flux, const char *source)
{
    if (!g_presente) {
        return;
    }

    fprintf(flux, "%s — %s, ligne %d, colonne %d\n",
            libelle_erreur(g_type),
            g_position.fichier ? g_position.fichier : "<luciole>",
            g_position.ligne,
            g_position.colonne);

    /* Extrait de la ligne fautive avec un curseur. */
    if (source != NULL) {
        const char *debut = source;
        int ligne = 1;

        while (*debut != '\0' && ligne < g_position.ligne) {
            if (*debut == '\n') {
                ligne++;
            }
            debut++;
        }

        if (ligne == g_position.ligne) {
            const char *fin = debut;
            while (*fin != '\0' && *fin != '\n') {
                fin++;
            }
            if (fin > debut) {
                int decalage = 0;
                const char *p = debut;
                int colonne = 1;

                while (p < fin && colonne < g_position.colonne) {
                    if (*p == '\t') {
                        decalage += 4 - (decalage % 4);
                        p++;
                    } else {
                        size_t n = longueur_utf8(p);
                        decalage++;
                        p += n;
                    }
                    colonne++;
                }

                fputs("  ", flux);
                afficher_ligne_developpee(flux, debut, fin);
                fputs("\n  ", flux);
                for (int i = 0; i < decalage; i++) {
                    fputc(' ', flux);
                }
                fputs("^\n\n", flux);
            }
        }
    }

    fprintf(flux, "  %s\n", g_message);
}
