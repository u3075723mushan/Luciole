/* ============================================================
 * page_formats.c —— analyse des sources .lui et .page
 *
 * Le moteur accepte trois écritures de la même arborescence native :
 *
 *   .lucp  langage d’interface complet (page_analyseur.c)
 *   .lui   document de nœuds, une ligne par nœud
 *   .page  langage de page simplifié, blocs terminés par « fin »
 *
 * Aucun de ces formats ne produit de HTML, de CSS ou de JavaScript :
 * ils décrivent tous le même arbre de nœuds natifs.
 * ============================================================ */

#include "page_formats.h"

#include "page_analyseur.h"
#include "page_grammaire.h"
#include "page_util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define SEPARATEUR_CELLULE '\x1f'

/* ------------------------------------------------------------------
 * Fabriques de nœuds partagées
 * ------------------------------------------------------------------ */
static PageModele *creer_element(const char *type, Position pos)
{
    PageModele *n = page_modele_creer(PAGE_N_ELEMENT, pos);

    if (n == NULL) {
        return NULL;
    }
    n->type = page_dupliquer(type);
    if (n->type == NULL) {
        page_modele_liberer(n);
        return NULL;
    }
    return n;
}

static void ajouter_enfant(PageModele *parent, PageModele *enfant)
{
    PageModele **nouveaux;

    if (parent == NULL || enfant == NULL) {
        page_modele_liberer(enfant);
        return;
    }
    nouveaux = realloc(parent->enfants,
                       (parent->nombre_enfants + 1) * sizeof *nouveaux);
    if (nouveaux == NULL) {
        page_modele_liberer(enfant);
        return;
    }
    parent->enfants = nouveaux;
    parent->enfants[parent->nombre_enfants++] = enfant;
}

static void ajouter_attribut(PageModele *noeud, const char *nom, PageValeur *v,
                            Position pos)
{
    PageAttribut *a;

    if (noeud == NULL || nom == NULL || v == NULL) {
        page_valeur_liberer(v);
        return;
    }
    a = page_attribut_ajouter(&noeud->attributs, &noeud->nombre_attributs, nom,
                              pos);
    if (a == NULL) {
        page_valeur_liberer(v);
        return;
    }
    a->valeurs = calloc(1, sizeof *a->valeurs);
    if (a->valeurs == NULL) {
        page_valeur_liberer(v);
        return;
    }
    a->valeurs[0] = *v;
    a->nombre_valeurs = 1;
    free(v);
}

static void attribut_texte(PageModele *noeud, const char *nom, const char *texte,
                          Position pos)
{
    ajouter_attribut(noeud, nom, page_valeur_texte(texte != NULL ? texte : "",
                                                   pos), pos);
}

static void attribut_nombre(PageModele *noeud, const char *nom, double valeur,
                            Position pos)
{
    ajouter_attribut(noeud, nom, page_valeur_nombre(valeur, pos), pos);
}

static void attribut_booleen(PageModele *noeud, const char *nom, bool valeur,
                             Position pos)
{
    ajouter_attribut(noeud, nom, page_valeur_booleen(valeur, pos), pos);
}

static bool noeud_option_vraie(const PageModele *noeud, const char *nom)
{
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        if (page_texte_egal(noeud->attributs[i].nom, nom) &&
            noeud->attributs[i].nombre_valeurs > 0) {
            const PageValeur *v = &noeud->attributs[i].valeurs[0];

            if (v->genre == PAGE_V_BOOLEEN) {
                return v->booleen;
            }
            if (v->genre == PAGE_V_TEXTE && v->texte != NULL) {
                return strcmp(v->texte, "vrai") == 0 || strcmp(v->texte, "1") == 0;
            }
            if (v->genre == PAGE_V_NOMBRE) {
                return v->nombre != 0;
            }
            return false;
        }
    }
    return false;
}

static const char *noeud_option_texte(const PageModele *noeud, const char *nom)
{
    for (size_t i = 0; i < noeud->nombre_attributs; i++) {
        if (page_texte_egal(noeud->attributs[i].nom, nom) &&
            noeud->attributs[i].nombre_valeurs > 0 &&
            noeud->attributs[i].valeurs[0].genre == PAGE_V_TEXTE) {
            return noeud->attributs[i].valeurs[0].texte;
        }
    }
    return NULL;
}

static Noeud *litteral_texte(const char *texte, Position pos)
{
    Noeud *n = noeud_creer(N_LITTERAL, pos);

    if (n == NULL) {
        return NULL;
    }
    n->comme.litteral.valeur = valeur_texte_copie(texte != NULL ? texte : "");
    n->comme.litteral.est_texte = true;
    n->comme.litteral.texte = NULL;
    return n;
}

static Noeud *liste_textes(char **textes, size_t nombre, Position pos)
{
    Noeud *n = noeud_creer(N_LISTE, pos);

    if (n == NULL) {
        return NULL;
    }
    n->comme.liste.elements = calloc(nombre > 0 ? nombre : 1,
                                     sizeof *n->comme.liste.elements);
    if (n->comme.liste.elements == NULL) {
        noeud_liberer(n);
        return NULL;
    }
    for (size_t i = 0; i < nombre; i++) {
        n->comme.liste.elements[i] = litteral_texte(textes[i], pos);
        if (n->comme.liste.elements[i] == NULL) {
            noeud_liberer(n);
            return NULL;
        }
    }
    n->comme.liste.nombre = nombre;
    return n;
}

/* ------------------------------------------------------------------
 * Tableau statique : colonnes + lignes deviennent les attributs
 * « colonnes » et « source », que le moteur sait déjà dessiner.
 * ------------------------------------------------------------------ */
typedef struct {
    char **cellules;
    size_t nombre;
} LigneTableau;

static void lignes_liberer(LigneTableau *lignes, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        for (size_t k = 0; k < lignes[i].nombre; k++) {
            free(lignes[i].cellules[k]);
        }
        free(lignes[i].cellules);
    }
    free(lignes);
}

static void finaliser_tableau(PageModele *tableau, char **colonnes,
                              size_t nombre_colonnes, LigneTableau *lignes,
                              size_t nombre_lignes, Position pos)
{
    Noeud *colonnes_expr;
    Noeud *source_expr;

    colonnes_expr = liste_textes(colonnes, nombre_colonnes, pos);
    if (colonnes_expr == NULL) {
        return;
    }
    ajouter_attribut(tableau, "colonnes", page_valeur_expression(colonnes_expr, pos),
                     pos);

    source_expr = noeud_creer(N_LISTE, pos);
    if (source_expr == NULL) {
        return;
    }
    source_expr->comme.liste.elements =
        calloc(nombre_lignes > 0 ? nombre_lignes : 1,
               sizeof *source_expr->comme.liste.elements);
    if (source_expr->comme.liste.elements == NULL) {
        noeud_liberer(source_expr);
        return;
    }
    for (size_t i = 0; i < nombre_lignes; i++) {
        size_t n = lignes[i].nombre < nombre_colonnes ? lignes[i].nombre
                                                      : nombre_colonnes;
        Noeud *dico = noeud_creer(N_DICTIONNAIRE, pos);

        if (dico == NULL) {
            noeud_liberer(source_expr);
            return;
        }
        dico->comme.dictionnaire.cles =
            calloc(n > 0 ? n : 1, sizeof *dico->comme.dictionnaire.cles);
        dico->comme.dictionnaire.valeurs =
            calloc(n > 0 ? n : 1, sizeof *dico->comme.dictionnaire.valeurs);
        if (dico->comme.dictionnaire.cles == NULL ||
            dico->comme.dictionnaire.valeurs == NULL) {
            noeud_liberer(dico);
            noeud_liberer(source_expr);
            return;
        }
        for (size_t c = 0; c < n; c++) {
            dico->comme.dictionnaire.cles[c] = litteral_texte(colonnes[c], pos);
            dico->comme.dictionnaire.valeurs[c] =
                litteral_texte(lignes[i].cellules[c], pos);
            if (dico->comme.dictionnaire.cles[c] == NULL ||
                dico->comme.dictionnaire.valeurs[c] == NULL) {
                dico->comme.dictionnaire.nombre = c;
                noeud_liberer(dico);
                noeud_liberer(source_expr);
                return;
            }
        }
        dico->comme.dictionnaire.nombre = n;
        source_expr->comme.liste.elements[i] = dico;
    }
    source_expr->comme.liste.nombre = nombre_lignes;
    ajouter_attribut(tableau, "source", page_valeur_expression(source_expr, pos),
                     pos);
}

/* ------------------------------------------------------------------
 * Métrique : une carte de trois textes, que le moteur sait dessiner.
 * ------------------------------------------------------------------ */
static void construire_metrique(PageModele *parent, char **cellules,
                                size_t nombre, Position pos)
{
    static const char *ROLES[3] = {"etiquette", "titre", "texte"};
    static const double TAILLES[3] = {12, 22, 12};
    PageModele *carte = creer_element("carte", pos);

    if (carte == NULL) {
        return;
    }
    for (size_t i = 0; i < nombre && i < 3; i++) {
        PageModele *enfant = creer_element(ROLES[i], pos);

        if (enfant == NULL) {
            continue;
        }
        enfant->contenu = page_valeur_texte(cellules[i], pos);
        attribut_nombre(enfant, "taille", TAILLES[i], pos);
        if (i == 0) {
            attribut_booleen(enfant, "gras", true, pos);
        }
        ajouter_enfant(carte, enfant);
    }
    ajouter_enfant(parent, carte);
}

/* Le titre d’une carte est rendu comme un titre enfant : le moteur ne
 * dessine pas de contenu propre pour un conteneur. */
static void carte_avec_titre(PageModele *carte, const char *titre, Position pos)
{
    PageModele *enfant;

    if (carte == NULL || titre == NULL || titre[0] == '\0') {
        return;
    }
    if (carte->nombre_enfants > 0) {
        return;
    }
    enfant = creer_element("titre", pos);
    if (enfant == NULL) {
        return;
    }
    enfant->contenu = page_valeur_texte(titre, pos);
    attribut_nombre(enfant, "taille", 17, pos);
    attribut_booleen(enfant, "gras", true, pos);
    ajouter_enfant(carte, enfant);
}

/* ------------------------------------------------------------------
 * Bouton : « action /route » devient un vrai gestionnaire de clic.
 * ------------------------------------------------------------------ */
static void relier_bouton(PageModele *bouton, Position pos)
{
    const char *action = noeud_option_texte(bouton, "action");
    Noeud *appel;
    Noeud *nom;
    Noeud *argument;

    if (action == NULL) {
        return;
    }
    /* une route interne (« /chemin ») ou une adresse absolue */
    if (action[0] != '/' && strncmp(action, "http://", 7) != 0 &&
        strncmp(action, "https://", 8) != 0) {
        return;
    }
    for (size_t i = 0; i < bouton->nombre_attributs; i++) {
        if (page_texte_egal(bouton->attributs[i].nom, "au_clic")) {
            return; /* un gestionnaire explicite l’emporte */
        }
        /* un formulaire déclaratif soumet au lieu de naviguer */
        if (page_texte_egal(bouton->attributs[i].nom, "champs")) {
            return;
        }
    }
    appel = noeud_creer(N_APPEL, pos);
    nom = noeud_creer(N_NOM, pos);
    argument = litteral_texte(action, pos);
    if (appel == NULL || nom == NULL || argument == NULL) {
        noeud_liberer(appel);
        noeud_liberer(nom);
        noeud_liberer(argument);
        return;
    }
    nom->comme.nom.nom = page_dupliquer("naviguer");
    appel->comme.appel.fonction = nom;
    appel->comme.appel.arguments = calloc(1, sizeof *appel->comme.appel.arguments);
    if (appel->comme.appel.arguments == NULL) {
        noeud_liberer(appel);
        return;
    }
    appel->comme.appel.arguments[0] = argument;
    appel->comme.appel.nombre = 1;
    ajouter_attribut(bouton, "au_clic", page_valeur_expression(appel, pos), pos);
}

/* ------------------------------------------------------------------
 * Détection du format
 * ------------------------------------------------------------------ */
/* Cherche un marqueur propre au .lucp hors des chaînes et commentaires.
 * Le langage de page n’utilise ni « = », ni blocs « style »/« état »/
 * « thème »/« vue » : leur présence suffit à trancher. */
static bool source_contient_lucp(const char *source)
{
    static const char *MOTS[] = {
        "thème", "theme", "état", "etat", "dérivé", "derive",
        "style", "vue", "route", "composant", "fonction", "inclure",
        "au_démarrage", "au_demarrage", "au_démontage", "au_demontage"
    };
    const char *p = source;
    bool dans_chaine = false;

    while (*p != '\0') {
        char c = *p;

        if (dans_chaine) {
            if (c == '\\' && p[1] != '\0') {
                p += 2;
                continue;
            }
            if (c == '"') {
                dans_chaine = false;
            }
            p++;
            continue;
        }
        if (c == '"') {
            dans_chaine = true;
            p++;
            continue;
        }
        if (c == '#') {
            while (*p != '\0' && *p != '\n') {
                p++;
            }
            continue;
        }
        if (c == '/') {
            while (*p != '\0' && *p != '\n') {
                p++;
            }
            continue;
        }
        if (c == '=' && p[1] != '=') {
            return true;
        }
        for (size_t i = 0; i < sizeof MOTS / sizeof MOTS[0]; i++) {
            size_t n = strlen(MOTS[i]);

            if (strncmp(p, MOTS[i], n) == 0) {
                char avant = p == source ? ' ' : p[-1];
                char apres = p[n];

                if (!isalnum((unsigned char)avant) && avant != '_' &&
                    (apres == '\0' || (!isalnum((unsigned char)apres) &&
                                       apres != '_'))) {
                    return true;
                }
            }
        }
        p++;
    }
    return false;
}

PageFormat page_format_detecter(const char *source)
{
    const char *p = source;

    if (source == NULL) {
        return PAGE_FORMAT_LUCP;
    }
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB &&
        (unsigned char)p[2] == 0xBF) {
        p += 3;
    }
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    if (*p == '\0') {
        return PAGE_FORMAT_LUCP;
    }
    if (strncmp(p, "PAGE|", 5) == 0) {
        return PAGE_FORMAT_LUI;
    }
    if (strncmp(p, "page", 4) != 0 || (p[4] != ' ' && p[4] != '\t')) {
        return PAGE_FORMAT_LUCP;
    }
    {
        const char *apres = p + 4;

        while (*apres == ' ' || *apres == '\t') {
            apres++;
        }
        if (*apres != '"') {
            return PAGE_FORMAT_LUCP;
        }
    }
    return source_contient_lucp(source) ? PAGE_FORMAT_LUCP : PAGE_FORMAT_PAGE;
}

/* ==================================================================
 * .lui — une ligne par nœud
 * ================================================================== */
typedef struct {
    const char *debut;
    size_t longueur;
} Morceau;

typedef struct {
    const char *code;
    size_t longueur;
    Morceau options;
    Morceau cellules;
    bool a_cellules;
} LigneLui;

typedef struct {
    char **lignes;
    int *numeros;
    size_t nombre;
    size_t i;
    const char *fichier;
} LectureLui;

static void lecture_liberer(LectureLui *l)
{
    for (size_t i = 0; i < l->nombre; i++) {
        free(l->lignes[i]);
    }
    free(l->lignes);
    free(l->numeros);
    l->lignes = NULL;
    l->numeros = NULL;
    l->nombre = 0;
}

static bool decouper_ligne(const char *texte, size_t longueur, LigneLui *sortie)
{
    size_t barres[2];
    size_t trouvees = 0;

    memset(sortie, 0, sizeof *sortie);
    for (size_t i = 0; i < longueur && trouvees < 2; i++) {
        if (texte[i] == '|') {
            barres[trouvees++] = i;
        }
    }
    if (trouvees == 0) {
        sortie->code = texte;
        sortie->longueur = longueur;
        return longueur > 0;
    }
    sortie->code = texte;
    sortie->longueur = barres[0];
    sortie->options.debut = texte + barres[0] + 1;
    sortie->options.longueur =
        (trouvees > 1 ? barres[1] : longueur) - barres[0] - 1;
    if (trouvees > 1) {
        sortie->cellules.debut = texte + barres[1] + 1;
        sortie->cellules.longueur = longueur - barres[1] - 1;
        sortie->a_cellules = true;
    }
    return sortie->longueur > 0;
}

static size_t decouper_cellules(Morceau champ, char ***sortie)
{
    size_t nombre = 1;
    size_t index = 0;
    size_t debut = 0;

    *sortie = NULL;
    if (champ.debut == NULL || champ.longueur == 0) {
        return 0;
    }
    for (size_t i = 0; i < champ.longueur; i++) {
        if (champ.debut[i] == SEPARATEUR_CELLULE) {
            nombre++;
        }
    }
    *sortie = calloc(nombre, sizeof **sortie);
    if (*sortie == NULL) {
        return 0;
    }
    for (size_t i = 0; i <= champ.longueur; i++) {
        if (i == champ.longueur || champ.debut[i] == SEPARATEUR_CELLULE) {
            if (index < nombre) {
                (*sortie)[index++] = page_dupliquer_n(champ.debut + debut,
                                                      i - debut);
            }
            debut = i + 1;
        }
    }
    return index;
}

static void cellules_liberer(char **cellules, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(cellules[i]);
    }
    free(cellules);
}

/* Inverse de l’échappement du rendu : « %2C » redevient « , », etc. */
static char *decoder_option(const char *texte)
{
    PageTampon t;
    size_t n;
    size_t i = 0;

    if (texte == NULL) {
        return NULL;
    }
    n = strlen(texte);
    page_tampon_init(&t);
    while (i < n) {
        if (texte[i] == '%' && i + 2 < n) {
            int h = -1;
            int b = -1;

            if (texte[i + 1] >= '0' && texte[i + 1] <= '9') {
                h = texte[i + 1] - '0';
            } else if (texte[i + 1] >= 'A' && texte[i + 1] <= 'F') {
                h = texte[i + 1] - 'A' + 10;
            }
            if (texte[i + 2] >= '0' && texte[i + 2] <= '9') {
                b = texte[i + 2] - '0';
            } else if (texte[i + 2] >= 'A' && texte[i + 2] <= 'F') {
                b = texte[i + 2] - 'A' + 10;
            }
            if (h >= 0 && b >= 0) {
                page_tampon_ajouter_c(&t, (char)(h * 16 + b));
                i += 3;
                continue;
            }
        }
        page_tampon_ajouter_c(&t, texte[i]);
        i++;
    }
    if (t.donnees == NULL) {
        return page_dupliquer("");
    }
    return t.donnees;
}

static bool texte_vers_nombre(const char *texte, double *sortie)
{
    char *fin = NULL;
    double v;

    if (texte == NULL || texte[0] == '\0') {
        return false;
    }
    v = strtod(texte, &fin);
    if (fin == NULL || *fin != '\0') {
        return false;
    }
    *sortie = v;
    return true;
}

/* Un « 1 » n’est un booléen que si l’attribut est un drapeau : sans cette
 * liste, « bord=1 » ou « marge=0 » seraient lus comme vrai/faux et perdus. */
static bool est_drapeau_lui(const char *nom)
{
    static const char *DRAPEAUX[] = {
        "gras", "italique", "souligné", "souligne", "centre", "secret",
        "enrouler", "remplir", "désactivé", "desactive", "requis",
        "lecture_seule", "multi", "recherche", "ouvert", "actif",
        "indéterminé", "indetermine", "pourcentage", "plein_écran",
        "plein_ecran"
    };

    for (size_t i = 0; i < sizeof DRAPEAUX / sizeof DRAPEAUX[0]; i++) {
        if (page_texte_egal(nom, DRAPEAUX[i])) {
            return true;
        }
    }
    return false;
}

static void appliquer_options(PageModele *noeud, Morceau options, Position pos)
{
    size_t debut = 0;

    if (options.debut == NULL || options.longueur == 0) {
        return;
    }
    for (size_t i = 0; i <= options.longueur; i++) {
        if (i == options.longueur || options.debut[i] == ',') {
            size_t longueur = i - debut;
            const char *morceau = options.debut + debut;

            if (longueur > 0) {
                const char *egal = memchr(morceau, '=', longueur);

                if (egal != NULL) {
                    size_t n_nom = (size_t)(egal - morceau);
                    char *nom = page_dupliquer_n(morceau, n_nom);
                    char *brut = page_dupliquer_n(egal + 1,
                                                  longueur - n_nom - 1);
                    char *valeur = decoder_option(brut);

                    free(brut);
                    double nombre = 0;

                    if (nom != NULL && valeur != NULL && est_drapeau_lui(nom) &&
                        (strcmp(valeur, "1") == 0 || strcmp(valeur, "0") == 0)) {
                        attribut_booleen(noeud, nom, strcmp(valeur, "1") == 0, pos);
                    } else if (valeur != NULL &&
                               texte_vers_nombre(valeur, &nombre)) {
                        attribut_nombre(noeud, nom, nombre, pos);
                    } else if (nom != NULL) {
                        attribut_texte(noeud, nom, valeur, pos);
                    }
                    free(nom);
                    free(valeur);
                }
            }
            debut = i + 1;
        }
    }
}

static const struct {
    const char *code;
    const char *type;
    bool conteneur;
} CODES_LUI[] = {
    {"COL", "colonne", true},
    {"LIG", "rangée", true},
    {"CARTE", "carte", true},
    {"TITRE", "titre", false},
    {"TEXTE", "texte", false},
    {"ETIQ", "étiquette", false},
    {"BTN", "bouton", false},
    {"CHAMP", "champ", false},
    {"TAB", "tableau", false},
    {"RANGEE", "rangée", false},
    {"FILET", "séparateur", false},
    {"VIDE", "vide", false},
    {"METRIQUE", "metrique", false}
};

static const char *code_vers_type(const char *code, bool *conteneur)
{
    for (size_t i = 0; i < sizeof CODES_LUI / sizeof CODES_LUI[0]; i++) {
        if (page_texte_egal(CODES_LUI[i].code, code)) {
            *conteneur = CODES_LUI[i].conteneur;
            return CODES_LUI[i].type;
        }
    }
    *conteneur = false;
    return NULL;
}

static bool lire_texte_lui(LectureLui *l, Position *pos, LigneLui *ligne)
{
    while (l->i < l->nombre) {
        const char *texte = l->lignes[l->i];
        size_t longueur = strlen(texte);
        size_t k = 0;

        pos->fichier = l->fichier;
        pos->ligne = l->numeros[l->i];
        pos->colonne = 1;
        while (k < longueur && (texte[k] == ' ' || texte[k] == '\t' ||
                                texte[k] == '\r')) {
            k++;
        }
        if (k == longueur) {
            l->i++;
            continue;
        }
        pos->colonne = (int)k + 1;
        return decouper_ligne(texte + k, longueur - k, ligne);
    }
    return false;
}

static bool traiter_tableau(LectureLui *l, PageModele *noeud, LigneLui *ligne,
                            Position pos)
{
    char **colonnes = NULL;
    size_t nombre_colonnes = decouper_cellules(ligne->cellules, &colonnes);
    LigneTableau *lignes = NULL;
    size_t nombre_lignes = 0;

    for (;;) {
        Position pos_interne;
        LigneLui interne;
        char *code;

        if (!lire_texte_lui(l, &pos_interne, &interne)) {
            break;
        }
        code = page_dupliquer_n(interne.code, interne.longueur);
        if (code == NULL) {
            break;
        }
        if (page_texte_egal(code, "FIN")) {
            free(code);
            l->i++;
            break;
        }
        if (!page_texte_egal(code, "RANGEE")) {
            free(code);
            break;
        }
        free(code);
        {
            char **cellules = NULL;
            size_t nombre = decouper_cellules(interne.cellules, &cellules);
            LigneTableau *nouveaux = realloc(lignes,
                                             (nombre_lignes + 1) * sizeof *lignes);

            if (nouveaux == NULL) {
                cellules_liberer(cellules, nombre);
                break;
            }
            lignes = nouveaux;
            lignes[nombre_lignes].cellules = cellules;
            lignes[nombre_lignes].nombre = nombre;
            nombre_lignes++;
        }
        l->i++;
    }
    finaliser_tableau(noeud, colonnes, nombre_colonnes, lignes, nombre_lignes, pos);
    cellules_liberer(colonnes, nombre_colonnes);
    lignes_liberer(lignes, nombre_lignes);
    return true;
}

typedef enum {
    LUI_BLOC_DOCUMENT,  /* racine du fichier : s’arrête à FINPAGE ou EOF */
    LUI_BLOC_PAGE,      /* bloc ouvert par PAGE : se ferme par FINPAGE */
    LUI_BLOC_CONTENEUR  /* bloc ouvert par COL/LIG/CARTE : se ferme par FIN */
} LuiBloc;

static bool lire_noeuds_lui(LectureLui *l, PageModele *parent,
                            PageDocument *doc, PageModele **racine,
                            LuiBloc bloc)
{
    for (;;) {
        Position pos;
        LigneLui ligne;
        char *code;
        const char *type;
        bool conteneur;
        PageModele *noeud;

        if (!lire_texte_lui(l, &pos, &ligne)) {
            if (bloc == LUI_BLOC_CONTENEUR) {
                erreur_signaler(ERREUR_SYNTAXE, pos,
                                "Le document .lui se termine sans le « FIN » "
                                "attendu.");
                return false;
            }
            return true;
        }
        code = page_dupliquer_n(ligne.code, ligne.longueur);
        if (code == NULL) {
            return false;
        }
        if (page_texte_egal(code, "FIN")) {
            free(code);
            l->i++;
            if (bloc == LUI_BLOC_CONTENEUR) {
                return true;
            }
            erreur_signaler(ERREUR_SYNTAXE, pos,
                            bloc == LUI_BLOC_PAGE
                                ? "« FIN » n’est pas attendu ici : le bloc ouvert "
                                  "par « PAGE » se ferme par « FINPAGE »."
                                : "« FIN » ferme un conteneur qui n’a pas été ouvert.");
            return false;
        }
        if (page_texte_egal(code, "FINPAGE")) {
            free(code);
            l->i++;
            if (bloc == LUI_BLOC_CONTENEUR) {
                erreur_signaler(ERREUR_SYNTAXE, pos,
                                "« FINPAGE » apparaît avant la fermeture du conteneur.");
                return false;
            }
            return true;
        }
        if (page_texte_egal(code, "PAGE")) {
            char **cellules = NULL;
            size_t nombre = decouper_cellules(ligne.cellules, &cellules);

            free(code);
            l->i++;
            if (bloc != LUI_BLOC_DOCUMENT) {
                cellules_liberer(cellules, nombre);
                erreur_signaler(ERREUR_SYNTAXE, pos,
                                "« PAGE » ne peut ouvrir qu’un seul document.");
                return false;
            }
            *racine = creer_element("page", pos);
            if (*racine == NULL) {
                cellules_liberer(cellules, nombre);
                return false;
            }
            if (nombre > 0) {
                free(doc->titre);
                doc->titre = page_dupliquer(cellules[0]);
                doc->position = pos;
            }
            cellules_liberer(cellules, nombre);
            appliquer_options(*racine, ligne.options, pos);
            return lire_noeuds_lui(l, *racine, doc, racine, LUI_BLOC_PAGE);
        }

        type = code_vers_type(code, &conteneur);
        if (type == NULL) {
            erreur_signaler(ERREUR_SYNTAXE, pos,
                            "Le code de nœud « %s » n’existe pas dans un "
                            "document .lui.", code);
            free(code);
            return false;
        }
        free(code);
        noeud = creer_element(type, pos);
        if (noeud == NULL) {
            return false;
        }
        l->i++;

        if (page_texte_egal(type, "metrique")) {
            char **cellules = NULL;
            size_t nombre = decouper_cellules(ligne.cellules, &cellules);

            construire_metrique(parent, cellules, nombre, pos);
            cellules_liberer(cellules, nombre);
            if (parent != NULL && parent->nombre_enfants > 0) {
                appliquer_options(parent->enfants[parent->nombre_enfants - 1],
                                  ligne.options, pos);
            }
            page_modele_liberer(noeud);
            continue;
        }

        if (page_texte_egal(type, "vide")) {
            char **cellules = NULL;
            size_t nombre = decouper_cellules(ligne.cellules, &cellules);

            if (nombre > 0) {
                attribut_nombre(noeud, "hauteur", atof(cellules[0]), pos);
            }
            cellules_liberer(cellules, nombre);
        } else if (page_texte_egal(type, "tableau")) {
            traiter_tableau(l, noeud, &ligne, pos);
        } else {
            char **cellules = NULL;
            size_t nombre = decouper_cellules(ligne.cellules, &cellules);

            if (nombre > 0 && page_texte_egal(type, "carte")) {
                carte_avec_titre(noeud, cellules[0], pos);
            } else if (nombre > 0) {
                noeud->contenu = page_valeur_texte(cellules[0], pos);
            }
            cellules_liberer(cellules, nombre);
        }

        appliquer_options(noeud, ligne.options, pos);
        if (page_texte_egal(noeud->type, "champ") &&
            noeud_option_vraie(noeud, "secret")) {
            free(noeud->type);
            noeud->type = page_dupliquer("champ_secret");
        }
        relier_bouton(noeud, pos);

        if (conteneur) {
            if (!lire_noeuds_lui(l, noeud, doc, racine, LUI_BLOC_CONTENEUR)) {
                page_modele_liberer(noeud);
                return false;
            }
        }
        ajouter_enfant(parent, noeud);
    }
}

PageDocument *page_lui_analyser(const char *source, const char *fichier)
{
    LectureLui lecture;
    PageDocument *doc;
    PageModele *racine = NULL;
    const char *p;
    size_t capacite = 0;
    int numero = 1;

    if (source == NULL) {
        return NULL;
    }
    erreur_reinitialiser();
    memset(&lecture, 0, sizeof lecture);
    lecture.fichier = fichier;
    for (p = source;;) {
        const char *fin = strchr(p, '\n');
        size_t longueur = fin != NULL ? (size_t)(fin - p) : strlen(p);

        /* un fichier écrit sous Windows finit ses lignes par CRLF : le
         * retour chariot ne fait pas partie du nœud. */
        while (longueur > 0 && (p[longueur - 1] == '\r' ||
                                p[longueur - 1] == ' ' ||
                                p[longueur - 1] == '\t')) {
            longueur--;
        }
        if (lecture.nombre == capacite) {
            size_t nouvelle = capacite == 0 ? 32 : capacite * 2;
            char **lignes = realloc(lecture.lignes, nouvelle * sizeof *lignes);
            int *numeros = realloc(lecture.numeros, nouvelle * sizeof *numeros);

            if (lignes == NULL || numeros == NULL) {
                free(lignes);
                free(numeros);
                lecture_liberer(&lecture);
                return NULL;
            }
            lecture.lignes = lignes;
            lecture.numeros = numeros;
            capacite = nouvelle;
        }
        lecture.lignes[lecture.nombre] = page_dupliquer_n(p, longueur);
        lecture.numeros[lecture.nombre] = numero;
        if (lecture.lignes[lecture.nombre] == NULL) {
            lecture_liberer(&lecture);
            return NULL;
        }
        lecture.nombre++;
        if (fin == NULL) {
            break;
        }
        p = fin + 1;
        numero++;
    }

    doc = page_document_creer();
    if (doc == NULL) {
        lecture_liberer(&lecture);
        return NULL;
    }
    if (!lire_noeuds_lui(&lecture, NULL, doc, &racine, LUI_BLOC_DOCUMENT)) {
        if (racine != NULL && (doc->nombre_racine == 0 ||
                               doc->racine[0] != racine)) {
            page_modele_liberer(racine);
        }
        page_document_liberer(doc);
        lecture_liberer(&lecture);
        return NULL;
    }
    lecture_liberer(&lecture);
    if (racine == NULL) {
        erreur_signaler(ERREUR_SYNTAXE, (Position){fichier, 1, 1},
                        "Un document .lui commence par une ligne « PAGE|… ».");
        page_document_liberer(doc);
        return NULL;
    }
    doc->racine = calloc(1, sizeof *doc->racine);
    if (doc->racine == NULL) {
        page_modele_liberer(racine);
        page_document_liberer(doc);
        return NULL;
    }
    doc->racine[0] = racine;
    doc->nombre_racine = 1;
    if (doc->titre == NULL) {
        doc->titre = page_dupliquer("");
    }
    return doc;
}

/* ==================================================================
 * .page — langage de page simplifié
 * ================================================================== */
typedef enum {
    PAGE_JETON_MOT,
    PAGE_JETON_CHAINE,
    PAGE_JETON_NOMBRE,
    PAGE_JETON_FIN
} GenreJetonPage;

typedef struct {
    GenreJetonPage genre;
    char *texte;
    double nombre;
    int ligne;
    int colonne;
} JetonPage;

typedef struct {
    JetonPage *jetons;
    size_t nombre;
    size_t i;
    const char *fichier;
    char *source;
} AnalysePage;

static const char *MOTS_RESERVES[] = {
    "page", "colonne", "ligne", "carte", "rangee", "tableau",
    "titre", "texte", "etiquette", "metrique", "bouton", "champ",
    "filet", "vide", "fin"
};

static const char *OPTIONS_VALEUR[] = {
    "taille", "couleur", "fond", "marge", "espace", "rayon", "bord",
    "largeur", "hauteur", "nom", "valeur", "action", "methode", "champs",
    "ton", "aide", "placeholder", "alignement", "poids",
    "marge_haut", "marge_bas", "marge_gauche", "marge_droite",
    "interligne", "bord_couleur"
};

static const char *OPTIONS_DRAPEAU[] = {"gras", "centre", "secret",
                                        "italique", "enrouler"};

static bool est_dans(const char *valeur, const char *const *liste, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (page_texte_egal(valeur, liste[i])) {
            return true;
        }
    }
    return false;
}

/* Les noms du langage de page sont traduits vers ceux du moteur :
 * « filet » est un séparateur, « ligne » une rangée, etc. */
static const char *element_page_vers_moteur(const char *mot)
{
    if (page_texte_egal(mot, "filet")) {
        return "séparateur";
    }
    if (page_texte_egal(mot, "etiquette")) {
        return "étiquette";
    }
    if (page_texte_egal(mot, "metrique")) {
        return "métrique";
    }
    if (page_texte_egal(mot, "ligne")) {
        return "rangée";
    }
    if (page_texte_egal(mot, "rangee")) {
        return "rangée";
    }
    return mot;
}

static bool mot_reserve(const char *mot)
{
    return est_dans(mot, MOTS_RESERVES,
                    sizeof MOTS_RESERVES / sizeof MOTS_RESERVES[0]);
}

static void jetons_liberer(JetonPage *jetons, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        free(jetons[i].texte);
    }
    free(jetons);
}

static bool ajouter_jeton(JetonPage **jetons, size_t *nombre, size_t *capacite,
                          GenreJetonPage genre, const char *texte, double v,
                          int ligne, int colonne)
{
    if (*nombre == *capacite) {
        size_t nouvelle = *capacite == 0 ? 64 : *capacite * 2;
        JetonPage *nouveaux = realloc(*jetons, nouvelle * sizeof *nouveaux);

        if (nouveaux == NULL) {
            return false;
        }
        *jetons = nouveaux;
        *capacite = nouvelle;
    }
    (*jetons)[*nombre].genre = genre;
    (*jetons)[*nombre].texte = page_dupliquer(texte);
    if ((*jetons)[*nombre].texte == NULL) {
        return false;
    }
    (*jetons)[*nombre].nombre = v;
    (*jetons)[*nombre].ligne = ligne;
    (*jetons)[*nombre].colonne = colonne;
    (*nombre)++;
    return true;
}

static bool est_hexa(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

/* Un « # » ouvre une couleur nue quand la suite est hexadécimale, de
 * longueur 3, 4, 6 ou 8, et se termine par une espace ou la fin de ligne. */
static bool couleur_nue(const char *source, size_t i, size_t n, size_t *fin)
{
    size_t j = i + 1;
    size_t longueur;

    while (j < n && isalnum((unsigned char)source[j])) {
        j++;
    }
    longueur = j - i;
    if (longueur != 4 && longueur != 5 && longueur != 7 && longueur != 9) {
        return false;
    }
    for (size_t k = i + 1; k < j; k++) {
        if (!est_hexa(source[k])) {
            return false;
        }
    }
    if (j < n && !(source[j] == ' ' || source[j] == '\t' || source[j] == '\r' ||
                   source[j] == '\n')) {
        return false;
    }
    *fin = j;
    return true;
}

static bool lexer_page(const char *source, const char *fichier,
                       JetonPage **sortie, size_t *nombre)
{
    size_t i = 0;
    size_t n;
    int ligne = 1;
    int colonne = 1;
    size_t capacite = 0;

    *sortie = NULL;
    *nombre = 0;
    if ((unsigned char)source[0] == 0xEF && (unsigned char)source[1] == 0xBB &&
        (unsigned char)source[2] == 0xBF) {
        i = 3;
    }
    n = strlen(source);

    while (i < n) {
        char c = source[i];

        if (c == '\n') {
            i++;
            ligne++;
            colonne = 1;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            colonne++;
            continue;
        }
        if (c == '/' && i + 1 < n && source[i + 1] == '/') {
            while (i < n && source[i] != '\n') {
                i++;
            }
            continue;
        }
        if (c == '#') {
            size_t fin = 0;

            if (couleur_nue(source, i, n, &fin)) {
                char *texte = page_dupliquer_n(source + i, fin - i);

                if (texte == NULL ||
                    !ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_MOT,
                                   texte, 0, ligne, colonne)) {
                    free(texte);
                    jetons_liberer(*sortie, *nombre);
                    *sortie = NULL;
                    *nombre = 0;
                    return false;
                }
                free(texte);
                colonne += (int)(fin - i);
                i = fin;
                continue;
            }
            while (i < n && source[i] != '\n') {
                i++;
            }
            continue;
        }
        if (c == '"') {
            PageTampon t;
            int debut_ligne = ligne;
            int debut_colonne = colonne;

            page_tampon_init(&t);
            i++;
            colonne++;
            while (i < n && source[i] != '"') {
                if (source[i] == '\\' && i + 1 < n) {
                    char suivant = source[i + 1];

                    if (suivant == 'n') {
                        page_tampon_ajouter_c(&t, '\n');
                    } else if (suivant == 't') {
                        page_tampon_ajouter_c(&t, '\t');
                    } else if (suivant == 'r') {
                        page_tampon_ajouter_c(&t, '\r');
                    } else {
                        page_tampon_ajouter_c(&t, suivant);
                    }
                    i += 2;
                    colonne += 2;
                    continue;
                }
                if (source[i] == '\n') {
                    erreur_signaler(ERREUR_LEXICALE,
                                    (Position){fichier, debut_ligne, debut_colonne},
                                    "Chaîne non terminée.");
                    page_tampon_liberer(&t);
                    jetons_liberer(*sortie, *nombre);
                    *sortie = NULL;
                    *nombre = 0;
                    return false;
                }
                page_tampon_ajouter_c(&t, source[i]);
                i++;
                colonne++;
            }
            if (i >= n) {
                erreur_signaler(ERREUR_LEXICALE,
                                (Position){fichier, debut_ligne, debut_colonne},
                                "Chaîne non terminée.");
                page_tampon_liberer(&t);
                jetons_liberer(*sortie, *nombre);
                *sortie = NULL;
                *nombre = 0;
                return false;
            }
            i++;
            colonne++;
            if (!ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_CHAINE,
                               t.donnees != NULL ? t.donnees : "", 0, debut_ligne,
                               debut_colonne)) {
                page_tampon_liberer(&t);
                jetons_liberer(*sortie, *nombre);
                *sortie = NULL;
                *nombre = 0;
                return false;
            }
            page_tampon_liberer(&t);
            continue;
        }
        if (isdigit((unsigned char)c) ||
            (c == '-' && i + 1 < n && isdigit((unsigned char)source[i + 1]))) {
            size_t debut = i;
            int debut_colonne = colonne;
            size_t fin_unite;

            if (c == '-') {
                i++;
                colonne++;
            }
            while (i < n && (isdigit((unsigned char)source[i]) || source[i] == '.')) {
                i++;
                colonne++;
            }
            fin_unite = i;
            while (fin_unite < n && (isalnum((unsigned char)source[fin_unite]) ||
                                     source[fin_unite] == '%')) {
                fin_unite++;
            }
            if (fin_unite > i &&
                (fin_unite >= n || source[fin_unite] == ' ' ||
                 source[fin_unite] == '\t' || source[fin_unite] == '\r' ||
                 source[fin_unite] == '\n')) {
                char *texte = page_dupliquer_n(source + debut, fin_unite - debut);

                if (texte == NULL ||
                    !ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_MOT,
                                   texte, 0, ligne, debut_colonne)) {
                    free(texte);
                    jetons_liberer(*sortie, *nombre);
                    *sortie = NULL;
                    *nombre = 0;
                    return false;
                }
                free(texte);
                colonne += (int)(fin_unite - i);
                i = fin_unite;
                continue;
            }
            {
                PageTampon t;

                page_tampon_init(&t);
                page_tampon_ajouter(&t, source + debut, i - debut);
                if (!ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_NOMBRE,
                                   t.donnees != NULL ? t.donnees : "", 0,
                                   ligne, debut_colonne)) {
                    page_tampon_liberer(&t);
                    jetons_liberer(*sortie, *nombre);
                    *sortie = NULL;
                    *nombre = 0;
                    return false;
                }
                (*sortie)[*nombre - 1].nombre =
                    strtod(t.donnees != NULL ? t.donnees : "0", NULL);
                page_tampon_liberer(&t);
            }
            continue;
        }
        if (c == '/' || c == '.' ||
            (c == '%' && i + 1 < n && isdigit((unsigned char)source[i + 1]))) {
            size_t debut = i;
            int debut_colonne = colonne;
            char *texte;

            i++;
            colonne++;
            while (i < n && (isalnum((unsigned char)source[i]) ||
                             source[i] == '_' || source[i] == '-' ||
                             source[i] == '/' || source[i] == '.' ||
                             source[i] == ':' || source[i] == '%')) {
                i++;
                colonne++;
            }
            texte = page_dupliquer_n(source + debut, i - debut);
            if (texte == NULL ||
                !ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_MOT, texte,
                               0, ligne, debut_colonne)) {
                free(texte);
                jetons_liberer(*sortie, *nombre);
                *sortie = NULL;
                *nombre = 0;
                return false;
            }
            free(texte);
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_' || c == '$' || (unsigned char)c >= 0x80) {
            size_t debut = i;
            int debut_colonne = colonne;
            char *texte;

            while (i < n) {
                unsigned char u = (unsigned char)source[i];

                if (isalnum(u) || u == '_' || u == '-' || u == '$' || u >= 0x80) {
                    i++;
                    colonne++;
                } else {
                    break;
                }
            }
            texte = page_dupliquer_n(source + debut, i - debut);
            if (texte == NULL ||
                !ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_MOT, texte,
                               0, ligne, debut_colonne)) {
                free(texte);
                jetons_liberer(*sortie, *nombre);
                *sortie = NULL;
                *nombre = 0;
                return false;
            }
            free(texte);
            continue;
        }
        {
            char message[64];

            snprintf(message, sizeof message,
                     "Caractère inattendu « %c » dans une page.", c);
            erreur_signaler(ERREUR_LEXICALE, (Position){fichier, ligne, colonne},
                            "%s", message);
            jetons_liberer(*sortie, *nombre);
            *sortie = NULL;
            *nombre = 0;
            return false;
        }
    }
    if (!ajouter_jeton(sortie, nombre, &capacite, PAGE_JETON_FIN, "", 0, ligne,
                       colonne)) {
        jetons_liberer(*sortie, *nombre);
        *sortie = NULL;
        *nombre = 0;
        return false;
    }
    return true;
}

static JetonPage *jeton_courant(AnalysePage *a)
{
    return &a->jetons[a->i < a->nombre ? a->i : a->nombre - 1];
}

static bool page_erreur(AnalysePage *a, const char *message)
{
    JetonPage *j = jeton_courant(a);

    erreur_signaler(ERREUR_SYNTAXE, (Position){a->fichier, j->ligne, j->colonne},
                    "%s", message);
    return false;
}

static void avancer_page(AnalysePage *a)
{
    if (a->i < a->nombre - 1) {
        a->i++;
    }
}

static bool est_mot_page(AnalysePage *a, const char *mot)
{
    JetonPage *j = jeton_courant(a);

    return j->genre == PAGE_JETON_MOT && page_texte_egal(j->texte, mot);
}

/* Options : « nom valeur » ou drapeau. */
static void lire_options(AnalysePage *a, PageModele *noeud)
{
    for (;;) {
        JetonPage *j = jeton_courant(a);

        if (j->genre != PAGE_JETON_MOT) {
            return;
        }
        if (est_dans(j->texte, OPTIONS_DRAPEAU,
                     sizeof OPTIONS_DRAPEAU / sizeof OPTIONS_DRAPEAU[0])) {
            attribut_booleen(noeud, j->texte, true,
                             (Position){a->fichier, j->ligne, j->colonne});
            avancer_page(a);
            continue;
        }
        if (est_dans(j->texte, OPTIONS_VALEUR,
                     sizeof OPTIONS_VALEUR / sizeof OPTIONS_VALEUR[0])) {
            char *nom = page_dupliquer(j->texte);
            JetonPage *v = &a->jetons[a->i + 1 < a->nombre ? a->i + 1 : a->nombre - 1];
            Position pos = {a->fichier, j->ligne, j->colonne};

            avancer_page(a);
            if (v->genre == PAGE_JETON_CHAINE) {
                attribut_texte(noeud, nom, v->texte, pos);
                avancer_page(a);
            } else if (v->genre == PAGE_JETON_NOMBRE) {
                attribut_nombre(noeud, nom, v->nombre, pos);
                avancer_page(a);
            } else if (v->genre == PAGE_JETON_MOT &&
                       (page_texte_egal(v->texte, "vrai") ||
                        page_texte_egal(v->texte, "faux"))) {
                attribut_booleen(noeud, nom, page_texte_egal(v->texte, "vrai"), pos);
                avancer_page(a);
            } else if (v->genre == PAGE_JETON_MOT && !mot_reserve(v->texte)) {
                attribut_texte(noeud, nom, v->texte, pos);
                avancer_page(a);
            } else {
                char message[256];

                snprintf(message, sizeof message,
                         "Valeur attendue après « %s ».", nom);
                page_erreur(a, message);
                free(nom);
                return;
            }
            free(nom);
            continue;
        }
        return;
    }
}

static bool lire_instructions(AnalysePage *a, PageModele *parent, bool racine,
                              PageDocument *doc);

static bool lire_tableau(AnalysePage *a, PageModele *noeud)
{
    char **colonnes = NULL;
    size_t nombre_colonnes = 0;
    LigneTableau *lignes = NULL;
    size_t nombre_lignes = 0;
    Position pos = {a->fichier, jeton_courant(a)->ligne,
                    jeton_courant(a)->colonne};

    while (jeton_courant(a)->genre == PAGE_JETON_CHAINE) {
        char **nouveaux = realloc(colonnes,
                                  (nombre_colonnes + 1) * sizeof *nouveaux);

        if (nouveaux == NULL) {
            break;
        }
        colonnes = nouveaux;
        colonnes[nombre_colonnes++] = page_dupliquer(jeton_courant(a)->texte);
        avancer_page(a);
    }
    if (nombre_colonnes == 0) {
        return page_erreur(a, "Un tableau demande au moins une colonne.");
    }
    lire_options(a, noeud);

    for (;;) {
        JetonPage *j = jeton_courant(a);

        if (j->genre == PAGE_JETON_FIN) {
            return page_erreur(a, "Le tableau doit se terminer par « fin ».");
        }
        if (est_mot_page(a, "fin")) {
            avancer_page(a);
            break;
        }
        if (!est_mot_page(a, "rangee")) {
            return page_erreur(a, "Un tableau ne contient que des « rangee ».");
        }
        avancer_page(a);
        {
            char **cellules = NULL;
            size_t nombre = 0;

            while (jeton_courant(a)->genre == PAGE_JETON_CHAINE) {
                char **nouveaux = realloc(cellules,
                                          (nombre + 1) * sizeof *nouveaux);

                if (nouveaux == NULL) {
                    break;
                }
                cellules = nouveaux;
                cellules[nombre++] = page_dupliquer(jeton_courant(a)->texte);
                avancer_page(a);
            }
            lire_options(a, noeud);
            {
                LigneTableau *nouveaux = realloc(lignes,
                                                 (nombre_lignes + 1) * sizeof *lignes);

                if (nouveaux == NULL) {
                    cellules_liberer(cellules, nombre);
                    break;
                }
                lignes = nouveaux;
                lignes[nombre_lignes].cellules = cellules;
                lignes[nombre_lignes].nombre = nombre;
                nombre_lignes++;
            }
        }
    }
    finaliser_tableau(noeud, colonnes, nombre_colonnes, lignes, nombre_lignes, pos);
    cellules_liberer(colonnes, nombre_colonnes);
    lignes_liberer(lignes, nombre_lignes);
    return true;
}

static bool lire_instruction(AnalysePage *a, PageModele *parent)
{
    JetonPage *j = jeton_courant(a);
    Position pos = {a->fichier, j->ligne, j->colonne};
    PageModele *noeud;
    bool conteneur = false;

    if (j->genre != PAGE_JETON_MOT) {
        return page_erreur(a, "Instruction de page attendue.");
    }
    if (page_texte_egal(j->texte, "colonne") || page_texte_egal(j->texte, "ligne") ||
        page_texte_egal(j->texte, "carte")) {
        conteneur = true;
    } else if (page_texte_egal(j->texte, "titre") ||
               page_texte_egal(j->texte, "texte") ||
               page_texte_egal(j->texte, "etiquette") ||
               page_texte_egal(j->texte, "bouton") ||
               page_texte_egal(j->texte, "champ") ||
               page_texte_egal(j->texte, "metrique") ||
               page_texte_egal(j->texte, "filet") ||
               page_texte_egal(j->texte, "vide") ||
               page_texte_egal(j->texte, "tableau")) {
        conteneur = false;
    } else {
        char message[256];

        snprintf(message, sizeof message, "Instruction de page inconnue : « %s ».",
                 j->texte);
        return page_erreur(a, message);
    }

    /* métrique : trois cellules, rendues par une carte de textes */
    if (page_texte_egal(j->texte, "metrique")) {
        char *cellules[3] = {NULL, NULL, NULL};
        size_t nombre = 0;

        avancer_page(a);
        while (nombre < 3 && jeton_courant(a)->genre == PAGE_JETON_CHAINE) {
            cellules[nombre++] = page_dupliquer(jeton_courant(a)->texte);
            avancer_page(a);
        }
        if (nombre == 0) {
            for (size_t k = 0; k < 3; k++) {
                free(cellules[k]);
            }
            return page_erreur(a, "« metrique » attend un libellé entre guillemets.");
        }
        {
            PageModele *avant = parent;
            PageModele *tempo = creer_element("carte", pos);
            PageModele *vide = NULL;

            (void)avant;
            (void)vide;
            if (tempo == NULL) {
                for (size_t k = 0; k < 3; k++) {
                    free(cellules[k]);
                }
                return false;
            }
            construire_metrique(parent, cellules, nombre, pos);
            for (size_t k = 0; k < 3; k++) {
                free(cellules[k]);
            }
            lire_options(a, parent->enfants[parent->nombre_enfants - 1]);
            page_modele_liberer(tempo);
        }
        return true;
    }

    avancer_page(a);
    noeud = creer_element(element_page_vers_moteur(j->texte), pos);
    if (noeud == NULL) {
        return false;
    }

    if (conteneur) {
        if (page_texte_egal(j->texte, "carte") &&
            jeton_courant(a)->genre == PAGE_JETON_CHAINE) {
            carte_avec_titre(noeud, jeton_courant(a)->texte, pos);
            avancer_page(a);
        }
        lire_options(a, noeud);
        if (!lire_instructions(a, noeud, false, NULL)) {
            page_modele_liberer(noeud);
            return false;
        }
        ajouter_enfant(parent, noeud);
        return true;
    }

    if (page_texte_egal(j->texte, "filet")) {
        lire_options(a, noeud);
        ajouter_enfant(parent, noeud);
        return true;
    }
    if (page_texte_egal(j->texte, "vide")) {
        if (jeton_courant(a)->genre != PAGE_JETON_NOMBRE) {
            page_modele_liberer(noeud);
            return page_erreur(a, "« vide » attend une hauteur en nombre.");
        }
        attribut_nombre(noeud, "hauteur", jeton_courant(a)->nombre, pos);
        avancer_page(a);
        lire_options(a, noeud);
        ajouter_enfant(parent, noeud);
        return true;
    }
    if (page_texte_egal(j->texte, "tableau")) {
        bool ok = lire_tableau(a, noeud);

        if (!ok) {
            page_modele_liberer(noeud);
            return false;
        }
        relier_bouton(noeud, pos);
        ajouter_enfant(parent, noeud);
        return true;
    }
    if (jeton_courant(a)->genre != PAGE_JETON_CHAINE) {
        page_modele_liberer(noeud);
        return page_erreur(a, "Un texte entre guillemets est attendu.");
    }
    noeud->contenu = page_valeur_texte(jeton_courant(a)->texte, pos);
    avancer_page(a);
    lire_options(a, noeud);
    if (page_texte_egal(noeud->type, "champ") &&
        noeud_option_vraie(noeud, "secret")) {
        free(noeud->type);
        noeud->type = page_dupliquer("champ_secret");
    }
    relier_bouton(noeud, pos);
    ajouter_enfant(parent, noeud);
    return true;
}

static bool lire_instructions(AnalysePage *a, PageModele *parent, bool racine,
                              PageDocument *doc)
{
    (void)doc;
    for (;;) {
        JetonPage *j = jeton_courant(a);

        if (j->genre == PAGE_JETON_FIN) {
            if (racine) {
                return true;
            }
            return page_erreur(a, "« fin » attendu avant la fin du fichier.");
        }
        if (est_mot_page(a, "fin")) {
            avancer_page(a);
            if (racine) {
                return page_erreur(a, "« fin » ferme un bloc qui n’est pas ouvert.");
            }
            return true;
        }
        if (!lire_instruction(a, parent)) {
            return false;
        }
    }
}

PageDocument *page_page_analyser(const char *source, const char *fichier)
{
    AnalysePage a;
    PageDocument *doc;
    PageModele *racine;
    JetonPage *jetons = NULL;
    size_t nombre = 0;

    erreur_reinitialiser();
    if (!lexer_page(source, fichier, &jetons, &nombre)) {
        return NULL;
    }
    memset(&a, 0, sizeof a);
    a.jetons = jetons;
    a.nombre = nombre;
    a.fichier = fichier;

    if (!est_mot_page(&a, "page")) {
        erreur_signaler(ERREUR_SYNTAXE,
                        (Position){fichier, jetons[0].ligne, jetons[0].colonne},
                        "Un document de page commence par « page ».");
        jetons_liberer(jetons, nombre);
        return NULL;
    }
    avancer_page(&a);
    if (jeton_courant(&a)->genre != PAGE_JETON_CHAINE) {
        erreur_signaler(ERREUR_SYNTAXE,
                        (Position){fichier, jeton_courant(&a)->ligne,
                                   jeton_courant(&a)->colonne},
                        "Le titre de la page doit être une chaîne.");
        jetons_liberer(jetons, nombre);
        return NULL;
    }
    doc = page_document_creer();
    if (doc == NULL) {
        jetons_liberer(jetons, nombre);
        return NULL;
    }
    doc->titre = page_dupliquer(jeton_courant(&a)->texte);
    doc->position = (Position){fichier, jeton_courant(&a)->ligne,
                               jeton_courant(&a)->colonne};
    avancer_page(&a);

    racine = creer_element("page", doc->position);
    if (racine == NULL) {
        page_document_liberer(doc);
        jetons_liberer(jetons, nombre);
        return NULL;
    }
    lire_options(&a, racine);
    if (!lire_instructions(&a, racine, true, doc)) {
        page_modele_liberer(racine);
        page_document_liberer(doc);
        jetons_liberer(jetons, nombre);
        return NULL;
    }
    jetons_liberer(jetons, nombre);

    doc->racine = calloc(1, sizeof *doc->racine);
    if (doc->racine == NULL) {
        page_modele_liberer(racine);
        page_document_liberer(doc);
        return NULL;
    }
    doc->racine[0] = racine;
    doc->nombre_racine = 1;
    return doc;
}

/* ------------------------------------------------------------------
 * Point d’entrée commun
 * ------------------------------------------------------------------ */
/* L’extension tranche quand elle est explicite : un fichier .lucp reste du
 * .lucp même si sa forme ressemble à une page simplifiée, et inversement.
 * Le contenu ne sert qu’aux sources sans extension connue (HTTP, stdin). */
static bool extension_egale(const char *chemin, const char *extension)
{
    size_t n;
    size_t m;

    if (chemin == NULL || extension == NULL) {
        return false;
    }
    n = strlen(chemin);
    m = strlen(extension);
    if (n < m) {
        return false;
    }
    for (size_t i = 0; i < m; i++) {
        char a = chemin[n - m + i];
        char b = extension[i];

        if (a >= 'A' && a <= 'Z') {
            a = (char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (char)(b - 'A' + 'a');
        }
        if (a != b) {
            return false;
        }
    }
    return true;
}

PageFormat page_format_du_chemin(const char *source, const char *fichier)
{
    if (extension_egale(fichier, ".lui")) {
        return PAGE_FORMAT_LUI;
    }
    if (extension_egale(fichier, ".page")) {
        return PAGE_FORMAT_PAGE;
    }
    if (extension_egale(fichier, ".lucp")) {
        return PAGE_FORMAT_LUCP;
    }
    return page_format_detecter(source);
}

PageDocument *page_analyser_auto(const char *source, const char *fichier)
{
    switch (page_format_du_chemin(source, fichier)) {
    case PAGE_FORMAT_LUI:
        return page_lui_analyser(source, fichier);
    case PAGE_FORMAT_PAGE:
        return page_page_analyser(source, fichier);
    case PAGE_FORMAT_LUCP:
    default:
        break;
    }
    return page_analyser_source(source, fichier);
}
