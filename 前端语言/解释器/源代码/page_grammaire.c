#include "page_grammaire.h"

#include "page_util.h"

#include <stddef.h>

/* ------------------------------------------------------------------
 * Éléments natifs
 *
 * Les noms sont français et décrivent la fonction, pas un tag HTML :
 * « colonne » est une pile verticale, « rangée » une pile horizontale,
 * « grille » une grille de cellules, « empilé » une superposition.
 * ------------------------------------------------------------------ */
static const struct {
    const char *nom;
    PageGenreElement genre;
} ELEMENTS[] = {
    /* conteneurs */
    {"page", PAGE_ELEMENT_CONTENEUR},
    {"colonne", PAGE_ELEMENT_CONTENEUR},
    {"rangée", PAGE_ELEMENT_CONTENEUR},
    {"rangee", PAGE_ELEMENT_CONTENEUR},
    {"grille", PAGE_ELEMENT_CONTENEUR},
    {"empilé", PAGE_ELEMENT_CONTENEUR},
    {"empile", PAGE_ELEMENT_CONTENEUR},
    {"défilement", PAGE_ELEMENT_CONTENEUR},
    {"defilement", PAGE_ELEMENT_CONTENEUR},
    {"carte", PAGE_ELEMENT_CONTENEUR},
    {"panneau", PAGE_ELEMENT_CONTENEUR},
    {"section", PAGE_ELEMENT_CONTENEUR},
    {"barre", PAGE_ELEMENT_CONTENEUR},
    {"onglets", PAGE_ELEMENT_CONTENEUR},
    {"onglet", PAGE_ELEMENT_CONTENEUR},
    {"accordéon", PAGE_ELEMENT_CONTENEUR},
    {"accordeon", PAGE_ELEMENT_CONTENEUR},
    {"liste", PAGE_ELEMENT_FEUILLE},
    {"tableau", PAGE_ELEMENT_FEUILLE},
    {"arbre", PAGE_ELEMENT_CONTENEUR},
    {"modal", PAGE_ELEMENT_CONTENEUR},
    {"tiroir", PAGE_ELEMENT_CONTENEUR},
    {"menu", PAGE_ELEMENT_CONTENEUR},
    {"infobulle", PAGE_ELEMENT_CONTENEUR},
    {"formulaire", PAGE_ELEMENT_CONTENEUR},
    {"groupe", PAGE_ELEMENT_CONTENEUR},

    /* feuilles */
    {"titre", PAGE_ELEMENT_FEUILLE},
    {"sous_titre", PAGE_ELEMENT_FEUILLE},
    {"texte", PAGE_ELEMENT_FEUILLE},
    {"étiquette", PAGE_ELEMENT_FEUILLE},
    {"etiquette", PAGE_ELEMENT_FEUILLE},
    {"métrique", PAGE_ELEMENT_FEUILLE},
    {"metrique", PAGE_ELEMENT_FEUILLE},
    {"badge", PAGE_ELEMENT_FEUILLE},
    {"lien", PAGE_ELEMENT_FEUILLE},
    {"séparateur", PAGE_ELEMENT_FEUILLE},
    {"separateur", PAGE_ELEMENT_FEUILLE},
    {"vide", PAGE_ELEMENT_FEUILLE},
    {"image", PAGE_ELEMENT_FEUILLE},
    {"icône", PAGE_ELEMENT_FEUILLE},
    {"icone", PAGE_ELEMENT_FEUILLE},
    {"bouton", PAGE_ELEMENT_FEUILLE},
    {"champ", PAGE_ELEMENT_FEUILLE},
    {"champ_secret", PAGE_ELEMENT_FEUILLE},
    {"zone_texte", PAGE_ELEMENT_FEUILLE},
    {"case", PAGE_ELEMENT_FEUILLE},
    {"radio", PAGE_ELEMENT_FEUILLE},
    {"interrupteur", PAGE_ELEMENT_FEUILLE},
    {"sélection", PAGE_ELEMENT_FEUILLE},
    {"selection", PAGE_ELEMENT_FEUILLE},
    {"curseur", PAGE_ELEMENT_FEUILLE},
    {"progression", PAGE_ELEMENT_FEUILLE},
    {"date", PAGE_ELEMENT_FEUILLE},
    {"pagination", PAGE_ELEMENT_FEUILLE},
    {"graphique", PAGE_ELEMENT_FEUILLE},
    {"zone_dessin", PAGE_ELEMENT_FEUILLE},
    {"chargement", PAGE_ELEMENT_FEUILLE},
    {"fil_ariane", PAGE_ELEMENT_FEUILLE},
    {"notification", PAGE_ELEMENT_FEUILLE},
    {"info", PAGE_ELEMENT_FEUILLE},
    {"alerte", PAGE_ELEMENT_FEUILLE},
    {"succès", PAGE_ELEMENT_FEUILLE},
    {"succes", PAGE_ELEMENT_FEUILLE}
};

#define NOMBRE_ELEMENTS (sizeof ELEMENTS / sizeof ELEMENTS[0])

PageGenreElement page_grammaire_element(const char *type)
{
    if (type == NULL) {
        return PAGE_ELEMENT_INCONNU;
    }
    for (size_t i = 0; i < NOMBRE_ELEMENTS; i++) {
        if (page_texte_egal(ELEMENTS[i].nom, type)) {
            return ELEMENTS[i].genre;
        }
    }
    return PAGE_ELEMENT_INCONNU;
}

size_t page_grammaire_nombre_elements(void)
{
    return NOMBRE_ELEMENTS;
}

const char *page_grammaire_element_a(size_t index)
{
    return index < NOMBRE_ELEMENTS ? ELEMENTS[index].nom : NULL;
}

/* ------------------------------------------------------------------
 * Attributs
 * ------------------------------------------------------------------ */
static const char *ATTRIBUTS[] = {
    /* identité et style */
    "classe", "id", "style", "thème", "theme",
    "fond", "couleur", "bord", "bord_couleur", "rayon", "ombre",
    "opacité", "opacite", "police", "taille", "gras", "italique",
    "souligné", "souligne", "alignement", "interligne", "majuscules",
    "dégradé", "degrade", "dégradé_vers", "degrade_vers",
    "dégradé_direction", "degrade_direction",

    /* mise en page */
    "disposition", "espace", "marge", "marge_haut", "marge_bas",
    "marge_gauche", "marge_droite", "largeur", "hauteur",
    "min_largeur", "max_largeur", "min_hauteur", "max_hauteur",
    "poids", "remplir", "enrouler", "aligner", "justifier",
    "colonnes", "lignes", "écart", "ecart", "position", "haut", "gauche",
    "droite", "bas", "visibilité", "visibilite", "débordement",
    "debordement", "défilement", "defilement", "ancre",

    /* contenu et données */
    "texte", "valeur", "nom", "placeholder", "aide", "lié", "lie",
    "options", "source", "colonnes_tableau", "sélection", "selection",
    "secret", "désactivé", "desactive", "requis", "lecture_seule",
    "min", "max", "pas", "format", "devise", "pourcentage",

    /* composants */
    "en-tête", "en_tete", "pied", "action", "méthode", "methode",
    "champs", "ton", "icône", "icone", "src", "description", "titre",
    "ouvert", "fermé", "ferme", "actif", "onglet_actif", "niveau",
    "indéterminé", "indetermine", "multi", "recherche", "total",
    "page_courante", "taille_page", "série", "serie", "données", "donnees",
    "type_graphique", "légende", "legende", "points", "orientation",
    "aria", "rôle", "role"
};

#define NOMBRE_ATTRIBUTS (sizeof ATTRIBUTS / sizeof ATTRIBUTS[0])

bool page_grammaire_attribut(const char *nom)
{
    if (nom == NULL) {
        return false;
    }
    for (size_t i = 0; i < NOMBRE_ATTRIBUTS; i++) {
        if (page_texte_egal(ATTRIBUTS[i], nom)) {
            return true;
        }
    }
    return false;
}

size_t page_grammaire_nombre_attributs(void)
{
    return NOMBRE_ATTRIBUTS;
}

const char *page_grammaire_attribut_a(size_t index)
{
    return index < NOMBRE_ATTRIBUTS ? ATTRIBUTS[index] : NULL;
}

bool page_grammaire_attribut_composant(const char *nom)
{
    static const char *COMPOSANTS[] = {
        "placeholder", "lié", "lie", "options", "source", "secret",
        "multi", "recherche", "min", "max", "pas", "format", "devise",
        "pourcentage", "série", "serie", "données", "donnees",
        "type_graphique", "légende", "legende", "points", "orientation",
        "onglet_actif", "niveau", "indéterminé", "indetermine",
        "total", "page_courante", "taille_page", "src", "alt"
    };

    for (size_t i = 0; i < sizeof COMPOSANTS / sizeof COMPOSANTS[0]; i++) {
        if (page_texte_egal(COMPOSANTS[i], nom)) {
            return true;
        }
    }
    return false;
}

bool page_grammaire_evenement(const char *nom)
{
    static const char *EVENEMENTS[] = {
        "au_clic", "au_double_clic", "au_changement", "au_saisir",
        "au_soumission", "au_survol", "au_sortie", "au_focus", "au_blur",
        "au_clavier", "au_défilement", "au_defilement", "au_glisser",
        "au_déposer", "au_deposer", "au_redimension", "à_la_redimension",
        "a_la_redimension", "au_chargement", "au_minuteur"
    };

    for (size_t i = 0; i < sizeof EVENEMENTS / sizeof EVENEMENTS[0]; i++) {
        if (page_texte_egal(EVENEMENTS[i], nom)) {
            return true;
        }
    }
    return false;
}

bool page_grammaire_etat_style(const char *nom)
{
    static const char *ETATS[] = {
        "survol", "focus", "actif", "désactivé", "desactive",
        "sélectionné", "selectionne", "erreur", "succès", "succes"
    };

    for (size_t i = 0; i < sizeof ETATS / sizeof ETATS[0]; i++) {
        if (page_texte_egal(ETATS[i], nom)) {
            return true;
        }
    }
    return false;
}
