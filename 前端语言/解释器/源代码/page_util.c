#include "page_util.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

char *page_dupliquer_n(const char *texte, size_t longueur)
{
    char *copie;

    if (texte == NULL) {
        return NULL;
    }
    copie = malloc(longueur + 1);
    if (copie == NULL) {
        return NULL;
    }
    memcpy(copie, texte, longueur);
    copie[longueur] = '\0';
    return copie;
}

char *page_dupliquer(const char *texte)
{
    return texte == NULL ? NULL : page_dupliquer_n(texte, strlen(texte));
}

void page_liberer(void *pointeur)
{
    free(pointeur);
}

void page_tampon_init(PageTampon *t)
{
    t->donnees = NULL;
    t->longueur = 0;
    t->capacite = 0;
}

static bool tampon_reserver(PageTampon *t, size_t supplement)
{
    size_t besoin = t->longueur + supplement + 1;

    if (besoin <= t->capacite) {
        return true;
    }
    {
        size_t capacite = t->capacite == 0 ? 128 : t->capacite;
        char *nouveau;

        while (capacite < besoin) {
            capacite *= 2;
        }
        nouveau = realloc(t->donnees, capacite);
        if (nouveau == NULL) {
            return false;
        }
        t->donnees = nouveau;
        t->capacite = capacite;
    }
    return true;
}

bool page_tampon_ajouter(PageTampon *t, const char *texte, size_t longueur)
{
    if (!tampon_reserver(t, longueur)) {
        return false;
    }
    memcpy(t->donnees + t->longueur, texte, longueur);
    t->longueur += longueur;
    t->donnees[t->longueur] = '\0';
    return true;
}

bool page_tampon_ajouter_c(PageTampon *t, char c)
{
    return page_tampon_ajouter(t, &c, 1);
}

bool page_tampon_ajouter_texte(PageTampon *t, const char *texte)
{
    return page_tampon_ajouter(t, texte, strlen(texte));
}

bool page_tampon_ajouter_f(PageTampon *t, const char *format, ...)
{
    va_list ap;
    va_list copie;
    int besoin;
    char *temporaire;

    va_start(ap, format);
    va_copy(copie, ap);
    besoin = vsnprintf(NULL, 0, format, copie);
    va_end(copie);
    if (besoin < 0) {
        va_end(ap);
        return false;
    }
    temporaire = malloc((size_t)besoin + 1);
    if (temporaire == NULL) {
        va_end(ap);
        return false;
    }
    vsnprintf(temporaire, (size_t)besoin + 1, format, ap);
    va_end(ap);
    {
        bool ok = page_tampon_ajouter(t, temporaire, (size_t)besoin);
        free(temporaire);
        return ok;
    }
}

void page_tampon_vider(PageTampon *t)
{
    t->longueur = 0;
    if (t->donnees != NULL) {
        t->donnees[0] = '\0';
    }
}

void page_tampon_liberer(PageTampon *t)
{
    free(t->donnees);
    t->donnees = NULL;
    t->longueur = 0;
    t->capacite = 0;
}

size_t page_utf8_longueur(const char *texte)
{
    size_t n = 0;

    if (texte == NULL) {
        return 0;
    }
    while (*texte != '\0') {
        unsigned char c = (unsigned char)*texte;

        if ((c & 0xC0) != 0x80) {
            n++;
        }
        texte++;
    }
    return n;
}

size_t page_utf8_octets(const char *texte, size_t caracteres)
{
    size_t i = 0;
    size_t n = 0;

    while (texte[i] != '\0' && n < caracteres) {
        if (((unsigned char)texte[i] & 0xC0) != 0x80) {
            n++;
        }
        i++;
    }
    return i;
}

uint32_t page_utf8_decoder(const char *texte, size_t *avance)
{
    const unsigned char *s = (const unsigned char *)texte;
    uint32_t cp;
    size_t n;

    if (s[0] == 0) {
        *avance = 0;
        return 0;
    }
    if (s[0] < 0x80) {
        *avance = 1;
        return s[0];
    }
    if ((s[0] & 0xE0) == 0xC0) {
        cp = s[0] & 0x1F;
        n = 2;
    } else if ((s[0] & 0xF0) == 0xE0) {
        cp = s[0] & 0x0F;
        n = 3;
    } else if ((s[0] & 0xF8) == 0xF0) {
        cp = s[0] & 0x07;
        n = 4;
    } else {
        *avance = 1;
        return 0xFFFD;
    }
    for (size_t i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) {
            *avance = 1;
            return 0xFFFD;
        }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *avance = n;
    return cp;
}

bool page_texte_egal(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return a == b;
    }
    return strcmp(a, b) == 0;
}

bool page_texte_contient(const char *texte, const char *motif)
{
    return texte != NULL && motif != NULL && strstr(texte, motif) != NULL;
}

char *page_lire_fichier(const char *chemin, size_t *taille)
{
    FILE *f = fopen(chemin, "rb");
    long t;
    char *contenu;
    size_t lus;

    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    t = ftell(f);
    if (t < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    contenu = malloc((size_t)t + 1);
    if (contenu == NULL) {
        fclose(f);
        return NULL;
    }
    lus = fread(contenu, 1, (size_t)t, f);
    fclose(f);
    contenu[lus] = '\0';
    if (lus >= 3 && (unsigned char)contenu[0] == 0xEF &&
        (unsigned char)contenu[1] == 0xBB && (unsigned char)contenu[2] == 0xBF) {
        memmove(contenu, contenu + 3, lus - 3);
        lus -= 3;
        contenu[lus] = '\0';
    }
    if (taille != NULL) {
        *taille = lus;
    }
    return contenu;
}
