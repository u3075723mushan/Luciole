/* ============================================================
 * page_runtime.h —— instance d’exécution d’une page Luciole
 *
 * Une page est analysée, ses états et fonctions vivent dans une portée
 * Luciole (le même interpréteur que les programmes .luc), et l’arbre de
 * nœuds est construit pour la vue courante.
 * ============================================================ */

#ifndef LUCIOLE_PAGE_RUNTIME_H
#define LUCIOLE_PAGE_RUNTIME_H

#include "page_arbre.h"
#include "page_style.h"

typedef struct PageRuntime PageRuntime;
typedef struct PageNoeud PageNoeud;

/* ------------------------------------------------------------------
 * Hôte : capacités fournies par le navigateur ou l’outil en ligne de
 * commande. Le moteur ne fait aucun appel système direct pour le réseau
 * ou les fichiers : la politique de sécurité appartient à l’hôte.
 * ------------------------------------------------------------------ */
typedef struct {
    void *contexte;

    /* Requête HTTP(S). Renvoie une chaîne JSON ou NULL en cas d’échec.
     * Format : {"statut":200,"corps":"…","entetes":{…}} */
    char *(*requete)(void *contexte, const char *methode, const char *url,
                     const char *corps, const char *entetes);

    /* Stockage local de la page (clé/valeur). */
    char *(*lire_stockage)(void *contexte, const char *cle);
    bool (*ecrire_stockage)(void *contexte, const char *cle, const char *valeur);

    /* Notification : ouvre une nouvelle route ou une page externe. */
    void (*naviguer)(void *contexte, const char *chemin);
    void (*journal)(void *contexte, const char *message);

    /* Fichier choisi par l’utilisateur (retourne un chemin ou NULL). */
    char *(*choisir_fichier)(void *contexte, const char *filtre);

    /* Notification de navigation interne (route). */
    void (*route_changee)(void *contexte, const char *route);

    /* WebSocket natif (fourni par le navigateur ou l’outil) */
    void *(*ws_ouvrir)(void *contexte, const char *url, char **erreur);
    bool (*ws_envoyer)(void *contexte, void *client, const char *texte);
    char *(*ws_recevoir)(void *contexte, void *client);
    void (*ws_fermer)(void *contexte, void *client);

    /* Sécurité : une page distante ne peut pas lire les fichiers locaux
     * ni joindre une origine différente sans autorisation explicite. */
    bool autoriser_fichiers;
    bool autoriser_reseau;
    const char *origine;    /* « https://exemple.fr:443 », NULL pour local */
} PageHote;

/* ------------------------------------------------------------------
 * Nœud d’interface
 * ------------------------------------------------------------------ */
typedef struct {
    char *nom;
    Valeur *valeurs;
    size_t nombre_valeurs;
    Noeud *expression;   /* pour les gestionnaires d’événements */
} PageAttributEvalue;

typedef struct PageLocaux PageLocaux;

struct PageNoeud {
    PageRuntime *runtime;
    PageNoeud *parent;
    PageNoeud **enfants;
    size_t nombre_enfants;

    char *type;
    char *id;
    char **classes;
    size_t nombre_classes;
    const PageModele *modele;     /* nœud source (.lucp) */
    PageLocaux *locaux;          /* variables de boucle / composant */

    uint64_t cle;                /* identité stable entre deux constructions */
    uint64_t empreinte;          /* signature contenu + attributs */

    char *texte;                 /* contenu évalué, prêt à dessiner */
    bool a_texte;

    /* Saisie d’un champ déclaratif (.page/.lui) sans liaison : la valeur
     * tapée vit ici, et non dans « texte », qui reste l’étiquette. */
    char *valeur_saisie;

    PageAttributEvalue *attributs;
    size_t nombre_attributs;

    /* état d’interaction */
    bool survol;
    bool actif;
    bool focus;
    bool selectionne;
    bool desactive;

    /* style calculé et géométrie */
    PageStyleCalcule style;
    double x, y, largeur, hauteur;      /* boîte de bordure */
    double cx, cy, cw, ch;              /* boîte de contenu */
    double defile_x, defile_y;
    double hauteur_contenu;

    /* texte disposé */
    char **lignes;
    double *largeurs_lignes;
    size_t nombre_lignes;
    double hauteur_ligne;

    /* édition de texte */
    size_t curseur;
    size_t ancre;

    /* indicateurs internes */
    bool sale_style;
    bool sale_disposition;
    bool sale_dessin;
    bool construit;
};

/* ------------------------------------------------------------------
 * Événements
 * ------------------------------------------------------------------ */
typedef enum {
    PAGE_EV_CLIC,
    PAGE_EV_DOUBLE_CLIC,
    PAGE_EV_SURVOL,
    PAGE_EV_SORTIE,
    PAGE_EV_MOUSE_DOWN,
    PAGE_EV_MOUSE_UP,
    PAGE_EV_MOUSE_MOVE,
    PAGE_EV_MOELLETTE,
    PAGE_EV_TOUCHE,
    PAGE_EV_TEXTE,
    PAGE_EV_FOCUS,
    PAGE_EV_BLUR,
    PAGE_EV_REDIMENSION,
    PAGE_EV_DEFILEMENT
} PageTypeEvenement;

typedef struct {
    PageTypeEvenement type;
    double x, y;
    double delta_x, delta_y;
    int bouton;
    int touches;        /* modificateurs : 1 maj, 2 contrôle, 4 alt, 8 commande */
    char *texte;        /* texte inséré */
    uint32_t touche;    /* code de touche */
    double largeur_fenetre;
    double hauteur_fenetre;
} PageEvenement;

/* ------------------------------------------------------------------
 * Runtime
 * ------------------------------------------------------------------ */
PageRuntime *page_runtime_creer(const PageHote *hote);
void page_runtime_activer(PageRuntime *rt);
void page_runtime_liberer(PageRuntime *rt);

bool page_runtime_charger_source(PageRuntime *rt, const char *source,
                                 const char *fichier);
bool page_runtime_charger_fichier(PageRuntime *rt, const char *chemin);

const char *page_runtime_titre(const PageRuntime *rt);
const char *page_runtime_source(const PageRuntime *rt);
const char *page_runtime_message_erreur(const PageRuntime *rt);
const char *page_runtime_theme(const PageRuntime *rt);
const PageDocument *page_runtime_document(const PageRuntime *rt);
PageNoeud *page_runtime_racine(PageRuntime *rt);

void page_runtime_definir_taille(PageRuntime *rt, double largeur, double hauteur);
double page_runtime_largeur(const PageRuntime *rt);
double page_runtime_hauteur(const PageRuntime *rt);

/* Reconstruit l’arbre pour la route courante. */
void page_runtime_construire(PageRuntime *rt);

/* Navigation interne. Renvoie false si la route est inconnue. */
bool page_runtime_naviguer(PageRuntime *rt, const char *chemin);
const char *page_runtime_route(const PageRuntime *rt);

/* Réagit à un événement. Renvoie true si l’affichage doit être rafraîchi. */
bool page_runtime_evenement(PageRuntime *rt, const PageEvenement *evenement);

/* Exécute un gestionnaire « au_* » d’un nœud (évaluation d’expression). */
bool page_runtime_action(PageNoeud *noeud, Noeud *expression);

/* Cycle de vie */
bool page_runtime_demarrer(PageRuntime *rt);
void page_runtime_arreter(PageRuntime *rt);

/* Horloge : exécute les minuteries arrivées à échéance. Renvoie true si
 * l’affichage doit être rafraîchi. */
bool page_runtime_avancer(PageRuntime *rt, double millisecondes);
bool page_runtime_est_anime(const PageRuntime *rt);
bool page_runtime_est_sale(const PageRuntime *rt);
void page_runtime_marquer_propre(PageRuntime *rt);

/* Accès aux attributs évalués */
const Valeur *page_noeud_attribut(const PageNoeud *noeud, const char *nom);
const char *page_noeud_texte_attribut(const PageNoeud *noeud, const char *nom);
double page_noeud_nombre_attribut(const PageNoeud *noeud, const char *nom,
                                  double defaut);
bool page_noeud_bool_attribut(const PageNoeud *noeud, const char *nom);
Noeud *page_noeud_expression_attribut(const PageNoeud *noeud, const char *nom);

/* Recherche dans l’arbre */
PageNoeud *page_arbre_trouver_id(PageNoeud *racine, const char *id);
PageNoeud *page_arbre_trouver_cle(PageNoeud *racine, uint64_t cle);
void page_arbre_parcourir(PageNoeud *racine,
                          void (*visite)(PageNoeud *, void *), void *contexte);

/* Diagnostics */
typedef struct {
    char *message;
    Position position;
} PageDiagnostic;

typedef struct {
    PageDiagnostic *elements;
    size_t nombre;
} PageDiagnostics;

/* Vérification sémantique d’un document (sans exécution). */
bool page_verifier_document(const PageDocument *document, PageDiagnostics *sortie);

/* Résout les modules « inclure » d’un document déjà analysé. */
bool page_document_inclure_modules(PageRuntime *rt, PageDocument *document,
                                   const char *fichier);
void page_diagnostics_liberer(PageDiagnostics *diagnostics);

/* Utilitaires partagés avec le rendu */
char *page_valeur_vers_affichage(const Valeur *v);
bool page_valeur_est_vraie(const Valeur *v);
PageCouleur page_noeud_couleur(const PageNoeud *noeud, bool fond);
const char *page_runtime_theme_valeur(const PageRuntime *rt, const char *cle);
double page_runtime_temps(const PageRuntime *rt);

/* Introspection (inspecteur de page) */
size_t page_runtime_nombre_etats(const PageRuntime *rt);
const char *page_runtime_nom_etat(const PageRuntime *rt, size_t index);
char *page_runtime_valeur_etat(const PageRuntime *rt, size_t index);
size_t page_runtime_nombre_noeuds(const PageNoeud *racine);

#endif /* LUCIOLE_PAGE_RUNTIME_H */
