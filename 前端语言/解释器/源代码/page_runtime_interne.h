/* Structures internes partagées par le runtime, les événements et le rendu. */

#ifndef LUCIOLE_PAGE_RUNTIME_INTERNE_H
#define LUCIOLE_PAGE_RUNTIME_INTERNE_H

#include "page_runtime.h"

#include "interpreteur.h"

struct PageLocaux {
    PageLocaux *parent;
    char *nom;
    Valeur valeur;
};

typedef struct {
    char *nom;
    Valeur valeur;
    bool derive;
    Noeud *expression;
    char **dependances;
    size_t nombre_dependances;
} PageEtatRuntime;

typedef struct {
    int id;
    void *client;
} PageWs;

typedef struct {
    int id;
    double intervalle;
    double prochaine;
    Valeur fonction;
} PageMinuterie;


struct PageRuntime {
    PageHote hote;
    PageDocument *document;
    Environnement *env;
    PageNoeud *racine;
    double largeur;
    double hauteur;
    double temps;
    char *titre;
    char *route;
    char *erreur;
    char *source;
    char *fichier;
    /* Page reçue en réponse à une soumission : chargée après l’événement,
     * pour ne pas libérer l’arbre pendant qu’on le parcourt. */
    char *source_differee;
    char *fichier_differe;
    /* Un même clic arrive en DOWN, UP puis CLIC : évite deux soumissions. */
    bool soumission_en_cours;
    uint64_t clic_traite;

    PageEtatRuntime *etats;
    size_t nombre_etats;
    Valeur *instantane;          /* valeurs avant la dernière action */

    const PageTheme *theme;
    PageNoeud *focus;
    PageNoeud *survol;
    PageNoeud *presse;
    uint64_t cle_focus;
    size_t curseur_focus;
    size_t ancre_focus;

    bool arbre_sale;
    bool disposition_sale;
    bool dessin_sale;
    bool en_cours;
    int profondeur_evenement;

    /* stockage natif stable pour les fonctions exposées à Luciole */
    Native natifs[32];
    size_t nombre_natifs;

    PageWs *ws;
    size_t nombre_ws;
    PageMinuterie *minuteries;
    size_t nombre_minuteries;
    int prochain_id_minuterie;
    int prochain_id_ws;
};

/* Erreurs */
void page_runtime_signaler(PageRuntime *rt, Position pos, const char *format, ...);
void page_runtime_signaler_courante(PageRuntime *rt, const char *contexte);

/* États */
long page_etat_index(PageRuntime *rt, const char *nom);
void page_etats_instantane(PageRuntime *rt);
bool page_etats_recalculer_derives(PageRuntime *rt);
bool page_etats_charger(PageRuntime *rt);
bool page_etats_appliquer(PageRuntime *rt, const char *nom, Valeur valeur);

/* Locaux */
PageLocaux *page_locaux_ajouter(PageLocaux *parent, const char *nom,
                                const Valeur *valeur);
PageLocaux *page_locaux_copier(PageLocaux *source);
void page_locaux_liberer(PageLocaux *locaux);
Environnement *page_locaux_ouvrir(PageRuntime *rt, PageLocaux *locaux);
void page_locaux_fermer(Environnement *env);

/* Construction */
void page_arbre_liberer(PageNoeud *racine);
PageNoeud *page_noeud_creer(PageRuntime *rt, const PageModele *modele,
                            PageNoeud *parent, PageLocaux *locaux, uint64_t cle);
void page_noeud_liberer(PageNoeud *noeud);
void page_arbre_calculer_styles(PageNoeud *noeud, PageRuntime *rt,
                                const PageStyleCalcule *style_parent);
void page_arbre_marquer_sale(PageNoeud *noeud);
void page_arbre_appliquer_etats_focus(PageRuntime *rt);

/* Recherche / événements */
PageNoeud *page_arbre_hit_test(PageNoeud *racine, double x, double y);
bool page_noeud_est_editable(const PageNoeud *noeud);

/* Valeur saisie dans un champ déclaratif, ou NULL s’il n’a pas été modifié.
 * Distinct de « texte », qui porte l’étiquette du champ. */
const char *page_noeud_saisie(const PageNoeud *noeud);
void page_noeud_definir_saisie(PageNoeud *noeud, const char *texte);
void page_noeud_dispatch(PageRuntime *rt, PageNoeud *noeud, const char *evenement);
bool page_noeud_contient(const PageNoeud *noeud, double x, double y);

bool page_runtime_diffuser_etats(PageRuntime *rt);

/* Divers */
Valeur page_runtime_valeur_attribut(const PageNoeud *noeud, const char *nom,
                                    Valeur defaut);
void page_runtime_ecrire_texte_edite(PageRuntime *rt, PageNoeud *noeud,
                                     const char *texte);

/* Soumission d’un formulaire déclaratif (.lui/.page) : un bouton portant
 * « action » et « champs » envoie les valeurs des champs nommés, puis
 * remplace la page par la réponse si c’est un document de page. */
bool page_runtime_soumettre(PageRuntime *rt, PageNoeud *bouton);

/* Charge la page différée, s’il y en a une. Renvoie true si l’arbre a changé. */
bool page_runtime_charger_differee(PageRuntime *rt);

#endif /* LUCIOLE_PAGE_RUNTIME_INTERNE_H */
