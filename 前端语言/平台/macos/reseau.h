/* reseau.h —— client HTTP(S) natif pour le navigateur et les pages */

#ifndef LUCIOLE_RESEAU_H
#define LUCIOLE_RESEAU_H

#include <stdbool.h>

/* Exécute une requête HTTP(S). Renvoie une chaîne JSON :
 * {"statut":200,"corps":"…","entetes":{…}} ou {"statut":0,"erreur":"…"}.
 * Le résultat est alloué (free). */
char *reseau_requete(const char *methode, const char *url, const char *corps,
                     const char *entetes, double delai_secondes);

/* Récupère le corps texte d’une URL. En cas d’erreur, renvoie NULL et
 * remplit *erreur avec un message alloué. */
char *reseau_lire_texte(const char *url, char **erreur);

/* Télécharge une URL vers un fichier local. */
bool reseau_telecharger(const char *url, const char *chemin);

#endif /* LUCIOLE_RESEAU_H */
