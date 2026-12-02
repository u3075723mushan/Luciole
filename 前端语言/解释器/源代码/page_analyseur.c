#include "page_analyseur.h"

#include "analyseur.h"
#include "lexeur.h"
#include "page_grammaire.h"
#include "page_util.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    ListeJetons *jetons;
    size_t i;
    const char *fichier;
} PageAnalyseur;

/* ------------------------------------------------------------------
 * Jetons
 * ------------------------------------------------------------------ */
static Jeton *courant(PageAnalyseur *p)
{
    size_t i = p->i < p->jetons->nombre ? p->i : p->jetons->nombre - 1;

    return &p->jetons->jetons[i];
}


static TypeJeton type_courant(PageAnalyseur *p)
{
    return courant(p)->type;
}

static Jeton *avancer(PageAnalyseur *p)
{
    Jeton *j = courant(p);

    if (j->type != J_FIN_FICHIER) {
        p->i++;
    }
    return j;
}

static bool est_type(PageAnalyseur *p, TypeJeton type)
{
    return type_courant(p) == type;
}

static bool est_mot(PageAnalyseur *p, const char *mot)
{
    Jeton *j = courant(p);

    return j->type == J_IDENTIFIANT && j->texte != NULL &&
           strcmp(j->texte, mot) == 0;
}


static bool fin_ligne(PageAnalyseur *p)
{
    return est_type(p, J_NOUVELLE_LIGNE) || est_type(p, J_FIN_FICHIER) ||
           est_type(p, J_FIN);
}

static void sauter_lignes(PageAnalyseur *p)
{
    while (est_type(p, J_NOUVELLE_LIGNE)) {
        avancer(p);
    }
}

static bool erreur(PageAnalyseur *p, const char *message, Position pos)
{
    erreur_signaler(ERREUR_SYNTAXE, pos, "%s", message);
    return false;
}

static bool attendre_ident(PageAnalyseur *p, const char *quoi, Jeton **sortie)
{
    if (type_courant(p) != J_IDENTIFIANT) {
        char message[256];

        snprintf(message, sizeof message,
                 "%s attendu, mais « %s » a été trouvé.", quoi,
                 nom_jeton(courant(p)));
        return erreur(p, message, courant(p)->position);
    }
    *sortie = avancer(p);
    return true;
}

static bool attendre_type(PageAnalyseur *p, TypeJeton type, const char *quoi)
{
    if (!est_type(p, type)) {
        char message[256];

        snprintf(message, sizeof message,
                 "%s attendu, mais « %s » a été trouvé.", quoi,
                 nom_jeton(courant(p)));
        return erreur(p, message, courant(p)->position);
    }
    avancer(p);
    return true;
}


/* ------------------------------------------------------------------
 * Valeurs et attributs
 * ------------------------------------------------------------------ */
static bool est_attribut_connu(const char *nom)
{
    return page_grammaire_attribut(nom) ||
           page_grammaire_attribut_composant(nom) ||
           page_grammaire_evenement(nom);
}

static bool est_drapeau(const char *nom)
{
    static const char *DRAPEAUX[] = {
        "gras", "italique", "souligné", "souligne", "majuscules",
        "remplir", "enrouler", "secret", "désactivé", "desactive",
        "requis", "lecture_seule", "multi", "recherche", "ouvert",
        "actif", "indéterminé", "indetermine", "pourcentage", "centré",
        "centre", "plein_écran", "plein_ecran"
    };

    for (size_t i = 0; i < sizeof DRAPEAUX / sizeof DRAPEAUX[0]; i++) {
        if (page_texte_egal(DRAPEAUX[i], nom)) {
            return true;
        }
    }
    return false;
}

static PageValeur *lire_valeur(PageAnalyseur *p, char **erreur_message)
{
    Jeton *j = courant(p);
    PageValeur *v = NULL;

    switch (j->type) {
    case J_CHAINE:
        v = page_valeur_texte(j->texte != NULL ? j->texte : "", j->position);
        avancer(p);
        return v;
    case J_ENTIER:
    case J_DECIMAL: {
        double n = j->nombre;

        if (j->entier && j->texte != NULL) {
            n = strtod(j->texte, NULL);
        }
        v = page_valeur_nombre(n, j->position);
        avancer(p);
        return v;
    }
    case J_VRAI:
        v = page_valeur_booleen(true, j->position);
        avancer(p);
        return v;
    case J_FAUX:
        v = page_valeur_booleen(false, j->position);
        avancer(p);
        return v;
    case J_IDENTIFIANT:
        v = page_valeur_mot(j->texte != NULL ? j->texte : "", j->position);
        avancer(p);
        return v;
    case J_PARENTHESE_GAUCHE: {
        Noeud *expression = NULL;
        size_t arrivee = p->i;

        avancer(p);
        if (!analyseur_expression_isolee(p->jetons, p->i, &expression,
                                         &arrivee)) {
            *erreur_message = page_dupliquer("expression invalide");
            return NULL;
        }
        p->i = arrivee;
        if (!est_type(p, J_PARENTHESE_DROITE)) {
            noeud_liberer(expression);
            *erreur_message = page_dupliquer("« ) » attendu après l’expression");
            return NULL;
        }
        {
            Position pos = courant(p)->position;

            avancer(p);
            return page_valeur_expression(expression, pos);
        }
    }
    default:
        *erreur_message = page_dupliquer("valeur attendue");
        return NULL;
    }
}

/* Analyse les attributs situés sur la même ligne que l’élément. */
static bool analyser_attributs(PageAnalyseur *p, PageAttribut **attributs,
                               size_t *nombre)
{
    int ligne = courant(p)->position.ligne;

    while (type_courant(p) == J_IDENTIFIANT) {
        Jeton *nom = courant(p);
        PageAttribut *a;
        char *message = NULL;

        if (nom->position.ligne != ligne) {
            break;
        }
        if (!est_attribut_connu(nom->texte)) {
            break;
        }
        avancer(p);
        a = page_attribut_ajouter(attributs, nombre, nom->texte, nom->position);
        if (a == NULL) {
            return erreur(p, "Mémoire insuffisante.", nom->position);
        }
        if (est_drapeau(nom->texte)) {
            PageValeur *v = page_valeur_booleen(true, nom->position);
            a->valeurs = calloc(1, sizeof *a->valeurs);
            if (v == NULL || a->valeurs == NULL) {
                page_valeur_liberer(v);
                return erreur(p, "Mémoire insuffisante.", nom->position);
            }
            a->valeurs[0] = *v;
            free(v);
            a->nombre_valeurs = 1;
            continue;
        }
        if (strcmp(nom->texte, "lié") == 0 || strcmp(nom->texte, "lie") == 0 ||
            strcmp(nom->texte, "nom") == 0 || strcmp(nom->texte, "id") == 0) {
            /* ces attributs acceptent un identifiant qui peut porter le même
             * nom qu’un autre attribut : on lit exactement une valeur. */
            char *special = NULL;
            PageValeur *v = lire_valeur(p, &special);

            if (v == NULL) {
                free(special);
                return erreur(p, "Valeur attendue pour la liaison.", nom->position);
            }
            a->valeurs = calloc(1, sizeof *a->valeurs);
            if (a->valeurs == NULL) {
                page_valeur_liberer(v);
                return erreur(p, "Mémoire insuffisante.", nom->position);
            }
            a->valeurs[0] = *v;
            a->nombre_valeurs = 1;
            free(v);
            continue;
        }
        while (!fin_ligne(p) && courant(p)->position.ligne == ligne) {
            PageValeur *v;
            PageValeur *nouveaux;

            if (type_courant(p) == J_IDENTIFIANT &&
                est_attribut_connu(courant(p)->texte)) {
                break;
            }
            if (type_courant(p) == J_IDENTIFIANT &&
                (est_mot(p, "au_survol") || est_mot(p, "au_focus"))) {
                break;
            }
            v = lire_valeur(p, &message);
            if (v == NULL) {
                char tampon[512];

                snprintf(tampon, sizeof tampon,
                         "Attribut « %s » : %s.", nom->texte,
                         message != NULL ? message : "valeur attendue");
                free(message);
                return erreur(p, tampon, courant(p)->position);
            }
            nouveaux = realloc(a->valeurs,
                               (a->nombre_valeurs + 1) * sizeof *nouveaux);
            if (nouveaux == NULL) {
                page_valeur_liberer(v);
                return erreur(p, "Mémoire insuffisante.", nom->position);
            }
            a->valeurs = nouveaux;
            a->valeurs[a->nombre_valeurs++] = *v;
            free(v);
        }
        if (a->nombre_valeurs == 0) {
            char tampon[256];

            snprintf(tampon, sizeof tampon,
                     "L’attribut « %s » attend au moins une valeur.",
                     nom->texte);
            return erreur(p, tampon, nom->position);
        }
    }
    return true;
}

/* ------------------------------------------------------------------
 * Nœuds d’interface
 * ------------------------------------------------------------------ */
static bool analyser_ui_liste(PageAnalyseur *p, PageModele ***sortie,
                              size_t *nombre, bool arret_sinon);
static bool analyser_ui(PageAnalyseur *p, PageModele **sortie);

static bool analyser_si(PageAnalyseur *p, PageModele **sortie)
{
    Position pos = courant(p)->position;
    PageModele *n;
    Noeud *condition = NULL;
    size_t arrivee = p->i;

    avancer(p);
    if (!analyseur_expression_isolee(p->jetons, p->i, &condition, &arrivee)) {
        return false;
    }
    p->i = arrivee;
    if (!attendre_type(p, J_ALORS, "« alors »")) {
        noeud_liberer(condition);
        return false;
    }
    if (!fin_ligne(p)) {
        noeud_liberer(condition);
        return erreur(p, "« alors » doit terminer la ligne du « si ».",
                      courant(p)->position);
    }
    n = page_modele_creer(PAGE_N_SI, pos);
    if (n == NULL) {
        noeud_liberer(condition);
        return erreur(p, "Mémoire insuffisante.", pos);
    }
    n->condition = condition;
    sauter_lignes(p);
    if (!analyser_ui_liste(p, &n->enfants, &n->nombre_enfants, true)) {
        page_modele_liberer(n);
        return false;
    }
    if (est_type(p, J_SINON)) {
        avancer(p);
        if (!fin_ligne(p)) {
            page_modele_liberer(n);
            return erreur(p, "« sinon » doit être seul sur sa ligne.",
                          courant(p)->position);
        }
        sauter_lignes(p);
        if (!analyser_ui_liste(p, &n->sinon, &n->nombre_sinon, false)) {
            page_modele_liberer(n);
            return false;
        }
    }
    if (!attendre_type(p, J_FIN, "« fin » du « si »")) {
        page_modele_liberer(n);
        return false;
    }
    *sortie = n;
    return true;
}

static bool analyser_pour(PageAnalyseur *p, PageModele **sortie)
{
    Position pos = courant(p)->position;
    PageModele *n;
    Jeton *variable = NULL;
    Noeud *iterable = NULL;
    size_t arrivee;

    avancer(p); /* pour */
    if (!attendre_type(p, J_CHAQUE, "« chaque »")) {
        return false;
    }
    if (!attendre_ident(p, "nom de variable de boucle", &variable)) {
        return false;
    }
    if (!attendre_type(p, J_DANS, "« dans »")) {
        return false;
    }
    arrivee = p->i;
    if (!analyseur_expression_isolee(p->jetons, p->i, &iterable, &arrivee)) {
        return false;
    }
    p->i = arrivee;
    if (!attendre_type(p, J_FAIRE, "« faire »")) {
        noeud_liberer(iterable);
        return false;
    }
    if (!fin_ligne(p)) {
        noeud_liberer(iterable);
        return erreur(p, "« faire » doit terminer la ligne du « pour chaque ».",
                      courant(p)->position);
    }
    n = page_modele_creer(PAGE_N_POUR, pos);
    if (n == NULL) {
        noeud_liberer(iterable);
        return erreur(p, "Mémoire insuffisante.", pos);
    }
    n->variable = page_dupliquer(variable->texte);
    n->iterable = iterable;
    sauter_lignes(p);
    if (!analyser_ui_liste(p, &n->enfants, &n->nombre_enfants, false)) {
        page_modele_liberer(n);
        return false;
    }
    if (!attendre_type(p, J_FIN, "« fin » du « pour chaque »")) {
        page_modele_liberer(n);
        return false;
    }
    *sortie = n;
    return true;
}

static bool analyser_utiliser(PageAnalyseur *p, PageModele **sortie)
{
    Position pos = courant(p)->position;
    PageModele *n;
    Jeton *nom = NULL;

    avancer(p); /* utiliser */
    if (!attendre_ident(p, "nom du composant", &nom)) {
        return false;
    }
    if (!est_type(p, J_PARENTHESE_GAUCHE)) {
        return erreur(p, "Un composant s’appelle avec « (arguments) ».",
                      p->i < p->jetons->nombre ? courant(p)->position : pos);
    }
    n = page_modele_creer(PAGE_N_UTILISER, pos);
    if (n == NULL) {
        return erreur(p, "Mémoire insuffisante.", pos);
    }
    n->composant = page_dupliquer(nom->texte);
    avancer(p);
    while (!est_type(p, J_PARENTHESE_DROITE)) {
        Noeud *expression = NULL;
        size_t arrivee = p->i;
        PageValeur *v;
        PageValeur *nouveaux;

        if (fin_ligne(p)) {
            page_modele_liberer(n);
            return erreur(p, "« ) » attendu pour les arguments du composant.",
                          courant(p)->position);
        }
        if (!analyseur_expression_isolee(p->jetons, p->i, &expression, &arrivee)) {
            page_modele_liberer(n);
            return false;
        }
        p->i = arrivee;
        v = page_valeur_expression(expression, pos);
        if (v == NULL) {
            noeud_liberer(expression);
            page_modele_liberer(n);
            return erreur(p, "Mémoire insuffisante.", pos);
        }
        nouveaux = realloc(n->arguments,
                           (n->nombre_arguments + 1) * sizeof *nouveaux);
        if (nouveaux == NULL) {
            page_valeur_liberer(v);
            page_modele_liberer(n);
            return erreur(p, "Mémoire insuffisante.", pos);
        }
        n->arguments = nouveaux;
        n->arguments[n->nombre_arguments++] = *v;
        free(v);
        if (est_type(p, J_VIRGULE)) {
            avancer(p);
        }
    }
    avancer(p); /* ) */
    if (!analyser_attributs(p, &n->attributs, &n->nombre_attributs)) {
        page_modele_liberer(n);
        return false;
    }
    *sortie = n;
    return true;
}

static bool analyser_element(PageAnalyseur *p, PageModele **sortie)
{
    Jeton *nom = courant(p);
    PageGenreElement genre = page_grammaire_element(nom->texte);
    PageModele *n;

    if (genre == PAGE_ELEMENT_INCONNU) {
        char tampon[512];

        snprintf(tampon, sizeof tampon,
                 "L’élément « %s » n’existe pas dans le langage d’interface. "
                 "Déclarez-le avec « composant » ou utilisez un élément natif.",
                 nom->texte);
        return erreur(p, tampon, nom->position);
    }
    avancer(p);
    n = page_modele_creer(PAGE_N_ELEMENT, nom->position);
    if (n == NULL) {
        return erreur(p, "Mémoire insuffisante.", nom->position);
    }
    n->type = page_dupliquer(nom->texte);

    /* Contenu principal : littéral implicite ou expression entre parenthèses. */
    if (!fin_ligne(p) && courant(p)->position.ligne == nom->position.ligne) {
        if (type_courant(p) == J_CHAINE || type_courant(p) == J_ENTIER ||
            type_courant(p) == J_DECIMAL || type_courant(p) == J_VRAI ||
            type_courant(p) == J_FAUX) {
            char *message = NULL;

            n->contenu = lire_valeur(p, &message);
            if (n->contenu == NULL) {
                free(message);
                page_modele_liberer(n);
                return erreur(p, "Contenu invalide.", nom->position);
            }
        } else if (type_courant(p) == J_PARENTHESE_GAUCHE) {
            char *message = NULL;

            n->contenu = lire_valeur(p, &message);
            if (n->contenu == NULL) {
                free(message);
                page_modele_liberer(n);
                return erreur(p, "Contenu invalide.", nom->position);
            }
        }
    }

    if (!analyser_attributs(p, &n->attributs, &n->nombre_attributs)) {
        page_modele_liberer(n);
        return false;
    }

    if (genre == PAGE_ELEMENT_CONTENEUR) {
        if (!fin_ligne(p)) {
            page_modele_liberer(n);
            return erreur(p, "Après les attributs, un conteneur passe à la ligne.",
                          courant(p)->position);
        }
        sauter_lignes(p);
        if (!analyser_ui_liste(p, &n->enfants, &n->nombre_enfants, false)) {
            page_modele_liberer(n);
            return false;
        }
        if (!attendre_type(p, J_FIN, "« fin » du conteneur")) {
            page_modele_liberer(n);
            return false;
        }
    } else if (!fin_ligne(p)) {
        page_modele_liberer(n);
        return erreur(p, "Un élément simple doit tenir sur une seule ligne.",
                      courant(p)->position);
    }
    *sortie = n;
    return true;
}

static bool analyser_ui(PageAnalyseur *p, PageModele **sortie)
{
    if (est_type(p, J_SI)) {
        return analyser_si(p, sortie);
    }
    if (est_type(p, J_POUR)) {
        return analyser_pour(p, sortie);
    }
    if (est_mot(p, "utiliser")) {
        return analyser_utiliser(p, sortie);
    }
    if (type_courant(p) == J_IDENTIFIANT) {
        return analyser_element(p, sortie);
    }
    {
        char message[256];

        snprintf(message, sizeof message,
                 "Élément d’interface attendu, mais « %s » a été trouvé.",
                 nom_jeton(courant(p)));
        return erreur(p, message, courant(p)->position);
    }
}

static bool analyser_ui_liste(PageAnalyseur *p, PageModele ***sortie,
                              size_t *nombre, bool arret_sinon)
{
    PageModele **noeuds = NULL;
    size_t n = 0;

    while (!est_type(p, J_FIN_FICHIER)) {
        PageModele *noeud;

        if (est_type(p, J_FIN) || (arret_sinon && est_type(p, J_SINON))) {
            break;
        }
        if (!analyser_ui(p, &noeud)) {
            for (size_t i = 0; i < n; i++) {
                page_modele_liberer(noeuds[i]);
            }
            free(noeuds);
            return false;
        }
        noeuds = realloc(noeuds, (n + 1) * sizeof *noeuds);
        if (noeuds == NULL) {
            page_modele_liberer(noeud);
            return erreur(p, "Mémoire insuffisante.", courant(p)->position);
        }
        noeuds[n++] = noeud;
        sauter_lignes(p);
    }
    *sortie = noeuds;
    *nombre = n;
    return true;
}

/* ------------------------------------------------------------------
 * Déclarations de document
 * ------------------------------------------------------------------ */
static bool ajouter_instruction(Instruction ***liste, size_t *nombre,
                                Instruction *instruction)
{
    Instruction **nouveaux = realloc(*liste, (*nombre + 1) * sizeof **liste);

    if (nouveaux == NULL) {
        instruction_liberer(instruction);
        return false;
    }
    *liste = nouveaux;
    (*liste)[(*nombre)++] = instruction;
    return true;
}

static bool analyser_etat(PageAnalyseur *p, PageDocument *doc, bool derive)
{
    PageEtat *nouveaux;
    PageEtat *etat;
    Jeton *nom = NULL;
    Noeud *expression = NULL;
    size_t arrivee;

    avancer(p); /* état / dérivé */
    if (!attendre_ident(p, "nom d’état", &nom)) {
        return false;
    }
    if (!attendre_type(p, J_AFFECTATION, "« = »")) {
        return false;
    }
    arrivee = p->i;
    if (!analyseur_expression_isolee(p->jetons, p->i, &expression, &arrivee)) {
        return false;
    }
    p->i = arrivee;
    if (!fin_ligne(p)) {
        noeud_liberer(expression);
        return erreur(p, "Une déclaration d’état tient sur une seule ligne.",
                      courant(p)->position);
    }
    for (size_t i = 0; i < doc->nombre_etats; i++) {
        if (page_texte_egal(doc->etats[i].nom, nom->texte)) {
            char tampon[512];

            noeud_liberer(expression);
            snprintf(tampon, sizeof tampon,
                     "L’état « %s » est déjà déclaré ligne %d.", nom->texte,
                     doc->etats[i].position.ligne);
            return erreur(p, tampon, nom->position);
        }
    }
    nouveaux = realloc(doc->etats, (doc->nombre_etats + 1) * sizeof *nouveaux);
    if (nouveaux == NULL) {
        noeud_liberer(expression);
        return erreur(p, "Mémoire insuffisante.", nom->position);
    }
    doc->etats = nouveaux;
    etat = &doc->etats[doc->nombre_etats++];
    memset(etat, 0, sizeof *etat);
    etat->nom = page_dupliquer(nom->texte);
    etat->expression = expression;
    etat->derive = derive;
    etat->position = nom->position;
    return true;
}

static bool analyser_fonction_page(PageAnalyseur *p, PageDocument *doc)
{
    Instruction *instruction = NULL;
    size_t arrivee = p->i;

    if (!analyseur_instruction_isolee(p->jetons, p->i, &instruction, &arrivee)) {
        return false;
    }
    p->i = arrivee;
    if (instruction->type != I_FONCTION) {
        instruction_liberer(instruction);
        return erreur(p, "Seule une déclaration « fonction » est acceptée ici.",
                      courant(p)->position);
    }
    if (!ajouter_instruction(&doc->fonctions, &doc->nombre_fonctions,
                             instruction)) {
        return erreur(p, "Mémoire insuffisante.", courant(p)->position);
    }
    return true;
}

static bool analyser_bloc_vie(PageAnalyseur *p, Instruction ***cible,
                              size_t *nombre, const char *nom_bloc)
{
    size_t arrivee = p->i;

    if (!fin_ligne(p)) {
        return erreur(p, "Le bloc de cycle de vie commence sur la ligne suivante.",
                      courant(p)->position);
    }
    {
        Instruction **instructions = NULL;
        size_t n = 0;

        if (!analyseur_instructions_isolees(p->jetons, p->i, &instructions, &n,
                                            &arrivee)) {
            return false;
        }
        p->i = arrivee;
        *cible = instructions;
        *nombre = n;
        (void)nom_bloc;
    }
    return true;
}

static bool analyser_style(PageAnalyseur *p, PageDocument *doc)
{
    PageStyle style;
    Jeton *selecteur;

    memset(&style, 0, sizeof style);
    style.position = courant(p)->position;
    avancer(p); /* style */
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le sélecteur de style doit être une chaîne, par "
                         "exemple \"carte\" ou \".primaire\".",
                      courant(p)->position);
    }
    selecteur = avancer(p);
    style.selecteur = page_dupliquer(selecteur->texte);
    if (!fin_ligne(p)) {
        free(style.selecteur);
        return erreur(p, "Le sélecteur de style doit être seul sur sa ligne.",
                      courant(p)->position);
    }
    sauter_lignes(p);
    while (!est_type(p, J_FIN) && !est_type(p, J_FIN_FICHIER)) {
        Jeton *cle = courant(p);
        char *etat = NULL;

        if (cle->type != J_IDENTIFIANT) {
            free(style.selecteur);
            return erreur(p, "Déclaration de style attendue.", cle->position);
        }
        if (cle->texte != NULL &&
            strncmp(cle->texte, "au_", 3) == 0 &&
            page_grammaire_etat_style(cle->texte + 3)) {
            PageStyle sous;
            Jeton *etat_mot = avancer(p);

            memset(&sous, 0, sizeof sous);
            sous.selecteur = page_dupliquer(style.selecteur);
            sous.etat = page_dupliquer(etat_mot->texte + 3);
            sous.position = etat_mot->position;
            if (!fin_ligne(p)) {
                free(sous.selecteur);
                free(sous.etat);
                free(style.selecteur);
                return erreur(p, "Un état de style se termine par un saut de ligne.",
                              courant(p)->position);
            }
            sauter_lignes(p);
            while (!est_type(p, J_FIN) && !est_type(p, J_FIN_FICHIER)) {
                Jeton *c = courant(p);
                PageAttribut *a;
                char *message = NULL;

                if (c->type != J_IDENTIFIANT) {
                    free(sous.selecteur);
                    free(sous.etat);
                    free(style.selecteur);
                    return erreur(p, "Déclaration de style attendue.", c->position);
                }
                avancer(p);
                a = page_attribut_ajouter(&sous.declarations,
                                          &sous.nombre_declarations, c->texte,
                                          c->position);
                if (a == NULL) {
                    free(sous.selecteur);
                    free(sous.etat);
                    free(style.selecteur);
                    return erreur(p, "Mémoire insuffisante.", c->position);
                }
                while (!fin_ligne(p)) {
                    PageValeur *v = lire_valeur(p, &message);
                    PageValeur *nouveaux;

                    if (v == NULL) {
                        free(message);
                        free(sous.selecteur);
                        free(sous.etat);
                        free(style.selecteur);
                        return erreur(p, "Valeur de style invalide.", c->position);
                    }
                    nouveaux = realloc(a->valeurs,
                                       (a->nombre_valeurs + 1) * sizeof *nouveaux);
                    if (nouveaux == NULL) {
                        page_valeur_liberer(v);
                        free(sous.selecteur);
                        free(sous.etat);
                        free(style.selecteur);
                        return erreur(p, "Mémoire insuffisante.", c->position);
                    }
                    a->valeurs = nouveaux;
                    a->valeurs[a->nombre_valeurs++] = *v;
                    free(v);
                }
                if (a->nombre_valeurs == 0) {
                    free(sous.selecteur);
                    free(sous.etat);
                    free(style.selecteur);
                    return erreur(p, "Une déclaration de style attend une valeur.",
                                  c->position);
                }
                sauter_lignes(p);
            }
            if (!est_type(p, J_FIN)) {
                free(sous.selecteur);
                free(sous.etat);
                free(style.selecteur);
                return erreur(p, "« fin » du bloc d’état de style attendu.",
                              courant(p)->position);
            }
            avancer(p);
            {
                PageStyle *nouveaux = realloc(doc->styles,
                                              (doc->nombre_styles + 1) *
                                              sizeof *nouveaux);

                if (nouveaux == NULL) {
                    free(sous.selecteur);
                    free(sous.etat);
                    free(style.selecteur);
                    return erreur(p, "Mémoire insuffisante.", sous.position);
                }
                doc->styles = nouveaux;
                doc->styles[doc->nombre_styles++] = sous;
            }
            sauter_lignes(p);
            continue;
        }

        {
            PageAttribut *a;
            char *message = NULL;

            avancer(p);
            a = page_attribut_ajouter(&style.declarations,
                                      &style.nombre_declarations, cle->texte,
                                      cle->position);
            if (a == NULL) {
                free(style.selecteur);
                return erreur(p, "Mémoire insuffisante.", cle->position);
            }
            while (!fin_ligne(p)) {
                PageValeur *v = lire_valeur(p, &message);
                PageValeur *nouveaux;

                if (v == NULL) {
                    free(message);
                    free(style.selecteur);
                    return erreur(p, "Valeur de style invalide.", cle->position);
                }
                nouveaux = realloc(a->valeurs,
                                   (a->nombre_valeurs + 1) * sizeof *nouveaux);
                if (nouveaux == NULL) {
                    page_valeur_liberer(v);
                    free(style.selecteur);
                    return erreur(p, "Mémoire insuffisante.", cle->position);
                }
                a->valeurs = nouveaux;
                a->valeurs[a->nombre_valeurs++] = *v;
                free(v);
            }
            if (a->nombre_valeurs == 0) {
                free(style.selecteur);
                return erreur(p, "Une déclaration de style attend une valeur.",
                              cle->position);
            }
        }
        sauter_lignes(p);
        (void)etat;
    }
    if (!est_type(p, J_FIN)) {
        free(style.selecteur);
        return erreur(p, "« fin » du bloc de style attendu.",
                      courant(p)->position);
    }
    avancer(p);
    {
        PageStyle *nouveaux = realloc(doc->styles,
                                      (doc->nombre_styles + 1) * sizeof *nouveaux);

        if (nouveaux == NULL) {
            free(style.selecteur);
            return erreur(p, "Mémoire insuffisante.", style.position);
        }
        doc->styles = nouveaux;
        doc->styles[doc->nombre_styles++] = style;
    }
    return true;
}

static bool analyser_theme(PageAnalyseur *p, PageDocument *doc)
{
    PageTheme theme;
    Jeton *nom;

    memset(&theme, 0, sizeof theme);
    theme.position = courant(p)->position;
    avancer(p);
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le nom du thème doit être une chaîne.",
                      courant(p)->position);
    }
    nom = avancer(p);
    theme.nom = page_dupliquer(nom->texte);
    if (!fin_ligne(p)) {
        free(theme.nom);
        return erreur(p, "Le nom du thème doit être seul sur sa ligne.",
                      courant(p)->position);
    }
    sauter_lignes(p);
    while (!est_type(p, J_FIN) && !est_type(p, J_FIN_FICHIER)) {
        Jeton *cle = courant(p);
        PageAttribut *a;
        char *message = NULL;

        if (cle->type != J_IDENTIFIANT) {
            free(theme.nom);
            return erreur(p, "Entrée de thème attendue.", cle->position);
        }
        avancer(p);
        a = page_attribut_ajouter(&theme.entrees, &theme.nombre_entrees,
                                  cle->texte, cle->position);
        if (a == NULL) {
            free(theme.nom);
            return erreur(p, "Mémoire insuffisante.", cle->position);
        }
        while (!fin_ligne(p)) {
            PageValeur *v = lire_valeur(p, &message);
            PageValeur *nouveaux;

            if (v == NULL) {
                free(message);
                free(theme.nom);
                return erreur(p, "Valeur de thème invalide.", cle->position);
            }
            nouveaux = realloc(a->valeurs,
                               (a->nombre_valeurs + 1) * sizeof *nouveaux);
            if (nouveaux == NULL) {
                page_valeur_liberer(v);
                free(theme.nom);
                return erreur(p, "Mémoire insuffisante.", cle->position);
            }
            a->valeurs = nouveaux;
            a->valeurs[a->nombre_valeurs++] = *v;
            free(v);
        }
        if (a->nombre_valeurs == 0) {
            free(theme.nom);
            return erreur(p, "Une entrée de thème attend une valeur.",
                          cle->position);
        }
        sauter_lignes(p);
    }
    if (!est_type(p, J_FIN)) {
        free(theme.nom);
        return erreur(p, "« fin » du thème attendu.", courant(p)->position);
    }
    avancer(p);
    {
        PageTheme *nouveaux = realloc(doc->themes,
                                      (doc->nombre_themes + 1) * sizeof *nouveaux);

        if (nouveaux == NULL) {
            free(theme.nom);
            return erreur(p, "Mémoire insuffisante.", theme.position);
        }
        doc->themes = nouveaux;
        doc->themes[doc->nombre_themes++] = theme;
    }
    return true;
}

static bool analyser_vue(PageAnalyseur *p, PageDocument *doc)
{
    PageVue vue;
    Jeton *nom;

    memset(&vue, 0, sizeof vue);
    vue.position = courant(p)->position;
    avancer(p);
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le nom de la vue doit être une chaîne.",
                      courant(p)->position);
    }
    nom = avancer(p);
    vue.nom = page_dupliquer(nom->texte);
    if (!fin_ligne(p)) {
        free(vue.nom);
        return erreur(p, "Le nom de la vue doit être seul sur sa ligne.",
                      courant(p)->position);
    }
    sauter_lignes(p);
    if (!analyser_ui_liste(p, &vue.racine, &vue.nombre_racine, false)) {
        free(vue.nom);
        return false;
    }
    if (!attendre_type(p, J_FIN, "« fin » de la vue")) {
        free(vue.nom);
        return false;
    }
    {
        PageVue *nouveaux = realloc(doc->vues,
                                    (doc->nombre_vues + 1) * sizeof *nouveaux);

        if (nouveaux == NULL) {
            free(vue.nom);
            return erreur(p, "Mémoire insuffisante.", vue.position);
        }
        doc->vues = nouveaux;
        doc->vues[doc->nombre_vues++] = vue;
    }
    return true;
}

static bool analyser_composant(PageAnalyseur *p, PageDocument *doc)
{
    PageComposant composant;
    Jeton *nom;

    memset(&composant, 0, sizeof composant);
    composant.position = courant(p)->position;
    avancer(p);
    if (!attendre_ident(p, "nom du composant", &nom)) {
        return false;
    }
    composant.nom = page_dupliquer(nom->texte);
    if (!attendre_type(p, J_PARENTHESE_GAUCHE,
                       "« ( » après le nom du composant")) {
        free(composant.nom);
        return false;
    }
    while (!est_type(p, J_PARENTHESE_DROITE)) {
        Jeton *parametre = NULL;
        PageParametre *nouveaux;

        if (!attendre_ident(p, "paramètre de composant", &parametre)) {
            free(composant.nom);
            return false;
        }
        nouveaux = realloc(composant.parametres,
                           (composant.nombre_parametres + 1) * sizeof *nouveaux);
        if (nouveaux == NULL) {
            free(composant.nom);
            return erreur(p, "Mémoire insuffisante.", nom->position);
        }
        composant.parametres = nouveaux;
        composant.parametres[composant.nombre_parametres].nom =
            page_dupliquer(parametre->texte);
        composant.parametres[composant.nombre_parametres].position =
            parametre->position;
        composant.nombre_parametres++;
        if (est_type(p, J_VIRGULE)) {
            avancer(p);
        }
    }
    avancer(p); /* ) */
    if (!fin_ligne(p)) {
        free(composant.nom);
        return erreur(p, "Après les paramètres, le composant passe à la ligne.",
                      courant(p)->position);
    }
    sauter_lignes(p);
    if (!analyser_ui_liste(p, &composant.corps, &composant.nombre_corps, false)) {
        free(composant.nom);
        return false;
    }
    if (!attendre_type(p, J_FIN, "« fin » du composant")) {
        free(composant.nom);
        return false;
    }
    {
        PageComposant *nouveaux = realloc(doc->composants,
                                          (doc->nombre_composants + 1) *
                                          sizeof *nouveaux);

        if (nouveaux == NULL) {
            free(composant.nom);
            return erreur(p, "Mémoire insuffisante.", composant.position);
        }
        doc->composants = nouveaux;
        doc->composants[doc->nombre_composants++] = composant;
    }
    return true;
}

static bool analyser_route(PageAnalyseur *p, PageDocument *doc)
{
    PageRoute route;
    Jeton *chemin;
    Jeton *vue;

    memset(&route, 0, sizeof route);
    route.position = courant(p)->position;
    avancer(p);
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le chemin de la route doit être une chaîne.",
                      courant(p)->position);
    }
    chemin = avancer(p);
    if (!est_mot(p, "vers")) {
        return erreur(p, "« vers » attendu après le chemin de la route.",
                      courant(p)->position);
    }
    avancer(p);
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le nom de vue de la route doit être une chaîne.",
                      courant(p)->position);
    }
    vue = avancer(p);
    if (!fin_ligne(p)) {
        return erreur(p, "Une route tient sur une seule ligne.",
                      courant(p)->position);
    }
    route.chemin = page_dupliquer(chemin->texte);
    route.vue = page_dupliquer(vue->texte);
    {
        PageRoute *nouveaux = realloc(doc->routes,
                                      (doc->nombre_routes + 1) * sizeof *nouveaux);

        if (nouveaux == NULL) {
            free(route.chemin);
            free(route.vue);
            return erreur(p, "Mémoire insuffisante.", route.position);
        }
        doc->routes = nouveaux;
        doc->routes[doc->nombre_routes++] = route;
    }
    return true;
}

/* ------------------------------------------------------------------
 * Document
 * ------------------------------------------------------------------ */
static bool analyser_entete(PageAnalyseur *p, PageDocument *doc)
{
    Jeton *titre;
    Jeton *mot;

    if (!est_mot(p, "page")) {
        return erreur(p, "Un document d’interface commence par « page ».",
                      courant(p)->position);
    }
    avancer(p);
    if (type_courant(p) != J_CHAINE) {
        return erreur(p, "Le titre de la page doit être une chaîne.",
                      courant(p)->position);
    }
    titre = avancer(p);
    doc->titre = page_dupliquer(titre->texte);
    doc->position = titre->position;

    if (est_mot(p, "thème") || est_mot(p, "theme")) {
        avancer(p);
        if (type_courant(p) != J_CHAINE) {
            return erreur(p, "Le nom du thème doit être une chaîne.",
                          courant(p)->position);
        }
        mot = avancer(p);
        doc->theme = page_dupliquer(mot->texte);
    }
    if (!fin_ligne(p)) {
        return erreur(p, "La ligne « page » se termine après le titre et le thème.",
                      courant(p)->position);
    }
    return true;
}

static bool analyser_document(PageAnalyseur *p, PageDocument *doc)
{
    sauter_lignes(p);
    if (!analyser_entete(p, doc)) {
        return false;
    }
    bool page_fermee = false;
    sauter_lignes(p);
    while (!est_type(p, J_FIN_FICHIER)) {
        if (est_type(p, J_FIN)) {
            avancer(p);
            page_fermee = true;
            break;
        }
        if (est_type(p, J_FONCTION)) {
            if (!analyser_fonction_page(p, doc)) {
                return false;
            }
        } else if (type_courant(p) == J_IDENTIFIANT) {
            if (est_mot(p, "état") || est_mot(p, "etat")) {
                if (!analyser_etat(p, doc, false)) {
                    return false;
                }
            } else if (est_mot(p, "dérivé") || est_mot(p, "derive")) {
                if (!analyser_etat(p, doc, true)) {
                    return false;
                }
            } else if (est_mot(p, "au_démarrage") || est_mot(p, "au_demarrage")) {
                avancer(p);
                if (!analyser_bloc_vie(p, &doc->demarrage, &doc->nombre_demarrage,
                                       "au_démarrage")) {
                    return false;
                }
            } else if (est_mot(p, "au_démontage") || est_mot(p, "au_demontage")) {
                avancer(p);
                if (!analyser_bloc_vie(p, &doc->demontage, &doc->nombre_demontage,
                                       "au_démontage")) {
                    return false;
                }
            } else if (est_mot(p, "style")) {
                if (!analyser_style(p, doc)) {
                    return false;
                }
            } else if (est_mot(p, "thème") || est_mot(p, "theme")) {
                if (!analyser_theme(p, doc)) {
                    return false;
                }
            } else if (est_mot(p, "vue")) {
                if (!analyser_vue(p, doc)) {
                    return false;
                }
            } else if (est_mot(p, "route")) {
                if (!analyser_route(p, doc)) {
                    return false;
                }
            } else if (est_mot(p, "inclure") || est_mot(p, "inclure_module")) {
                Jeton *chemin;

                avancer(p);
                if (type_courant(p) != J_CHAINE) {
                    return erreur(p, "« inclure » attend un chemin entre guillemets.",
                                  courant(p)->position);
                }
                chemin = avancer(p);
                if (!fin_ligne(p)) {
                    return erreur(p, "« inclure » tient sur une seule ligne.",
                                  chemin->position);
                }
                doc->inclusions = realloc(doc->inclusions,
                                          (doc->nombre_inclusions + 1) *
                                          sizeof *doc->inclusions);
                if (doc->inclusions == NULL) {
                    return erreur(p, "Mémoire insuffisante.", chemin->position);
                }
                doc->inclusions[doc->nombre_inclusions++] =
                    page_dupliquer(chemin->texte);
            } else if (est_mot(p, "composant")) {
                if (!analyser_composant(p, doc)) {
                    return false;
                }
            } else {
                PageModele *noeud;

                if (!analyser_ui(p, &noeud)) {
                    return false;
                }
                doc->racine = realloc(doc->racine,
                                      (doc->nombre_racine + 1) * sizeof *doc->racine);
                if (doc->racine == NULL) {
                    page_modele_liberer(noeud);
                    return erreur(p, "Mémoire insuffisante.", doc->position);
                }
                doc->racine[doc->nombre_racine++] = noeud;
            }
        } else {
            return erreur(p, "Déclaration ou élément d’interface attendu.",
                          courant(p)->position);
        }
        sauter_lignes(p);
    }
    sauter_lignes(p);
    if (!page_fermee) {
        return erreur(p, "Le document n’est pas fermé : il manque un « fin ».",
                      doc->position);
    }
    if (!est_type(p, J_FIN_FICHIER)) {
        return erreur(p, "Fin de fichier attendue après « fin ».",
                      courant(p)->position);
    }
    return true;
}

PageDocument *page_analyser_source(const char *source, const char *fichier)
{
    ListeJetons jetons;
    PageAnalyseur p;
    PageDocument *doc;

    memset(&jetons, 0, sizeof jetons);
    if (!lexer_analyser(source, fichier, &jetons)) {
        return NULL;
    }
    doc = page_document_creer();
    if (doc == NULL) {
        lexer_liberer(&jetons);
        return NULL;
    }
    memset(&p, 0, sizeof p);
    p.jetons = &jetons;
    p.fichier = fichier;
    if (!analyser_document(&p, doc)) {
        page_document_liberer(doc);
        lexer_liberer(&jetons);
        return NULL;
    }
    lexer_liberer(&jetons);
    return doc;
}
