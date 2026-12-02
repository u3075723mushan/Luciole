/* ============================================================
 * utf8.c —— UTF-8 编解码（法语重音与中文均需支持）
 * ============================================================ */

#include "luciole.h"

size_t utf8_longueur(const char *s)
{
    size_t n = 0;

    if (s == NULL) {
        return 0;
    }
    while (*s != '\0') {
        unsigned char c = (unsigned char)*s;
        /* 只统计起始字节 */
        if ((c & 0xC0) != 0x80) {
            n++;
        }
        s++;
    }
    return n;
}

size_t utf8_octets(const char *s, size_t n)
{
    size_t octets = 0;

    if (s == NULL) {
        return 0;
    }
    while (s[octets] != '\0' && n > 0) {
        octets++;
        while ((s[octets] & 0xC0) == 0x80) {
            octets++;
        }
        n--;
    }
    return octets;
}

uint32_t utf8_decoder(const char *s, size_t *avance)
{
    const unsigned char *p = (const unsigned char *)s;
    uint32_t cp;
    size_t attendu;

    if (p[0] < 0x80) {
        *avance = 1;
        return p[0];
    }

    if ((p[0] & 0xE0) == 0xC0) {
        attendu = 2;
        cp = (uint32_t)(p[0] & 0x1F);
    } else if ((p[0] & 0xF0) == 0xE0) {
        attendu = 3;
        cp = (uint32_t)(p[0] & 0x0F);
    } else if ((p[0] & 0xF8) == 0xF0) {
        attendu = 4;
        cp = (uint32_t)(p[0] & 0x07);
    } else {
        /* Octet de continuation isolé ou octet invalide : un seul octet. */
        *avance = 1;
        return 0xFFFD;
    }

    /* Vérifie chaque octet de continuation avant de le lire : une chaîne
     * tronquée ne doit jamais faire lire au-delà du zéro terminal. */
    for (size_t i = 1; i < attendu; i++) {
        unsigned char suivant = p[i];

        if (suivant == '\0' || (suivant & 0xC0) != 0x80) {
            *avance = 1;
            return 0xFFFD;
        }
        cp = (cp << 6) | (uint32_t)(suivant & 0x3F);
    }

    *avance = attendu;
    return cp;
}

void utf8_encoder(uint32_t cp, char *sortie, size_t *taille)
{
    if (cp < 0x80) {
        sortie[0] = (char)cp;
        *taille = 1;
    } else if (cp < 0x800) {
        sortie[0] = (char)(0xC0 | (cp >> 6));
        sortie[1] = (char)(0x80 | (cp & 0x3F));
        *taille = 2;
    } else if (cp < 0x10000) {
        sortie[0] = (char)(0xE0 | (cp >> 12));
        sortie[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        sortie[2] = (char)(0x80 | (cp & 0x3F));
        *taille = 3;
    } else {
        sortie[0] = (char)(0xF0 | (cp >> 18));
        sortie[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        sortie[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        sortie[3] = (char)(0x80 | (cp & 0x3F));
        *taille = 4;
    }
}

size_t utf8_longueur_n(const char *s, size_t octets)
{
    size_t n = 0;
    size_t i = 0;

    if (s == NULL) {
        return 0;
    }
    while (i < octets && s[i] != '\0') {
        if (((unsigned char)s[i] & 0xC0) != 0x80) {
            n++;
        }
        i++;
    }
    return n;
}
