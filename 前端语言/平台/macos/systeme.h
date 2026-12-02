/* systeme.h —— dialogues et services natifs macOS */

#ifndef LUCIOLE_SYSTEME_H
#define LUCIOLE_SYSTEME_H

#include <stdbool.h>

char *systeme_choisir_fichier(const char *filtre);
char *systeme_enregistrer_fichier(const char *suggestion);
void systeme_notifier(const char *titre, const char *message);
bool systeme_ouvrir_url_externe(const char *url);

#endif /* LUCIOLE_SYSTEME_H */
