/* ============================================================
 * page_util.h —— petites fonctions partagées du moteur d’interface
 * ============================================================ */

#ifndef LUCIOLE_PAGE_UTIL_H
#define LUCIOLE_PAGE_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

char *page_dupliquer(const char *texte);
char *page_dupliquer_n(const char *texte, size_t longueur);
void page_liberer(void *pointeur);

/* Tampon de texte croissant, toujours terminé par zéro. */
typedef struct {
    char *donnees;
    size_t longueur;
    size_t capacite;
} PageTampon;

void page_tampon_init(PageTampon *t);
bool page_tampon_ajouter(PageTampon *t, const char *texte, size_t longueur);
bool page_tampon_ajouter_c(PageTampon *t, char c);
bool page_tampon_ajouter_f(PageTampon *t, const char *format, ...);
bool page_tampon_ajouter_texte(PageTampon *t, const char *texte);
void page_tampon_vider(PageTampon *t);
void page_tampon_liberer(PageTampon *t);

/* Approximation UTF-8 : nombre de points de code, découpe sûre. */
size_t page_utf8_longueur(const char *texte);
size_t page_utf8_octets(const char *texte, size_t caracteres);
uint32_t page_utf8_decoder(const char *texte, size_t *avance);
bool page_texte_egal(const char *a, const char *b);
bool page_texte_contient(const char *texte, const char *motif);

/* Lecture de fichier UTF-8 (BOM toléré). */
char *page_lire_fichier(const char *chemin, size_t *taille);

#endif /* LUCIOLE_PAGE_UTIL_H */
