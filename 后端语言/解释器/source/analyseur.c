/* ============================================================
 * analyseur.c —— 语法分析器
 *
 * 递归下降，优先级分层。
 * 换行可以分隔语句，但不是必需的；只有在运算符、逗号、冒号、开括号
 * 或「=」之后，以及「alors」「faire」和闭括号之前，换行才会被忽略。
 * ============================================================ */

#include "analyseur.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    Jeton *jetons;
    size_t nombre;
    size_t index;
} Analyseur;

static Jeton *courant(Analyseur *a)
{
    return &a->jetons[a->index < a->nombre ? a->index : a->nombre - 1];
}

static TypeJeton type_courant(Analyseur *a)
{
    return courant(a)->type;
}

static Jeton *avancer(Analyseur *a)
{
    Jeton *j = courant(a);

    if (j->type != J_FIN_FICHIER) {
        a->index++;
    }
    return j;
}

static bool est(Analyseur *a, TypeJeton type)
{
    return type_courant(a) == type;
}

static bool sauter_lignes(Analyseur *a)
{
    bool saute = false;

    while (est(a, J_NOUVELLE_LIGNE)) {
        avancer(a);
        saute = true;
    }
    return saute;
}

static bool consommer(Analyseur *a, TypeJeton type, const char *message)
{
    if (est(a, type)) {
        avancer(a);
        return true;
    }
    erreur_signaler(ERREUR_SYNTAXE, courant(a)->position, "%s", message);
    return false;
}

/* ------------------------------------------------------------------
 * 表达式
 * ------------------------------------------------------------------ */
static Noeud *analyser_expression(Analyseur *a);
static Instruction *analyser_instruction(Analyseur *a);

static bool analyser_bloc(Analyseur *a, TypeJeton terminal,
                          Instruction ***sortie, size_t *nombre,
                          const char *nom_bloc, Position ouverture);
static bool analyser_bloc_2(Analyseur *a, TypeJeton terminal, TypeJeton terminal2,
                            Instruction ***sortie, size_t *nombre,
                            const char *nom_bloc, Position ouverture);

static Noeud *analyser_primaire(Analyseur *a)
{
    Jeton *j = courant(a);

    switch (j->type) {
    case J_ENTIER: {
        Noeud *n = noeud_creer(N_LITTERAL, j->position);
        avancer(a);
        if (j->longueur > 15) {
            n->comme.litteral.valeur = valeur_grand(j->texte);
        } else {
            n->comme.litteral.valeur = valeur_nombre(j->nombre, true);
        }
        n->comme.litteral.est_texte = false;
        return n;
    }
    case J_DECIMAL: {
        Noeud *n = noeud_creer(N_LITTERAL, j->position);
        avancer(a);
        n->comme.litteral.valeur = valeur_nombre(j->nombre, false);
        n->comme.litteral.est_texte = false;
        return n;
    }
    case J_CHAINE: {
        Noeud *n = noeud_creer(N_LITTERAL, j->position);
        avancer(a);
        n->comme.litteral.valeur = valeur_texte(j->texte, j->longueur);
        n->comme.litteral.est_texte = true;
        n->comme.litteral.texte = NULL;
        return n;
    }
    case J_VRAI:
    case J_FAUX: {
        Noeud *n = noeud_creer(N_LITTERAL, j->position);
        avancer(a);
        n->comme.litteral.valeur = valeur_booleen(j->type == J_VRAI);
        n->comme.litteral.est_texte = false;
        return n;
    }
    case J_RIEN: {
        Noeud *n = noeud_creer(N_LITTERAL, j->position);
        avancer(a);
        n->comme.litteral.valeur = valeur_rien();
        n->comme.litteral.est_texte = false;
        return n;
    }
    case J_IDENTIFIANT: {
        Noeud *n = noeud_creer(N_NOM, j->position);
        avancer(a);
        n->comme.nom.nom = strdup(j->texte);
        return n;
    }
    case J_PARENTHESE_GAUCHE: {
        Noeud *interieur;
        avancer(a);
        sauter_lignes(a);
        interieur = analyser_expression(a);
        sauter_lignes(a);
        if (!consommer(a, J_PARENTHESE_DROITE,
                       "Cette parenthèse ouvrante n’est jamais fermée ; il manque « ) ».")) {
            noeud_liberer(interieur);
            return NULL;
        }
        return interieur;
    }
    case J_CROCHET_GAUCHE: {
        Noeud *n = noeud_creer(N_LISTE, j->position);
        Noeud **elements = NULL;
        size_t nombre = 0;

        avancer(a);
        sauter_lignes(a);
        if (!est(a, J_CROCHET_DROIT)) {
            for (;;) {
                Noeud *element = analyser_expression(a);
                if (element == NULL) {
                    goto echec_liste;
                }
                elements = realloc(elements, (nombre + 1) * sizeof *elements);
                elements[nombre++] = element;
                sauter_lignes(a);
                if (est(a, J_VIRGULE)) {
                    avancer(a);
                    sauter_lignes(a);
                    if (est(a, J_CROCHET_DROIT)) {
                        break;
                    }
                    continue;
                }
                break;
            }
        }
        if (!consommer(a, J_CROCHET_DROIT, "La liste doit se terminer par « ] ».")) {
            goto echec_liste;
        }
        n->comme.liste.elements = elements;
        n->comme.liste.nombre = nombre;
        return n;

    echec_liste:
        for (size_t i = 0; i < nombre; i++) {
            noeud_liberer(elements[i]);
        }
        free(elements);
        noeud_liberer(n);
        return NULL;
    }
    case J_ACCOLADE_GAUCHE: {
        Noeud *n = noeud_creer(N_DICTIONNAIRE, j->position);
        Noeud **cles = NULL;
        Noeud **valeurs = NULL;
        size_t nombre = 0;

        avancer(a);
        sauter_lignes(a);
        if (!est(a, J_ACCOLADE_DROITE)) {
            for (;;) {
                Noeud *cle = analyser_expression(a);
                Noeud *valeur;

                if (cle == NULL) {
                    goto echec_dico;
                }
                sauter_lignes(a);
                if (!consommer(a, J_DEUX_POINTS,
                               "Une entrée de dictionnaire s’écrit « clé: valeur ».")) {
                    noeud_liberer(cle);
                    goto echec_dico;
                }
                sauter_lignes(a);
                valeur = analyser_expression(a);
                if (valeur == NULL) {
                    noeud_liberer(cle);
                    goto echec_dico;
                }
                cles = realloc(cles, (nombre + 1) * sizeof *cles);
                valeurs = realloc(valeurs, (nombre + 1) * sizeof *valeurs);
                cles[nombre] = cle;
                valeurs[nombre] = valeur;
                nombre++;
                sauter_lignes(a);
                if (est(a, J_VIRGULE)) {
                    avancer(a);
                    sauter_lignes(a);
                    if (est(a, J_ACCOLADE_DROITE)) {
                        break;
                    }
                    continue;
                }
                break;
            }
        }
        if (!consommer(a, J_ACCOLADE_DROITE,
                       "Le dictionnaire doit se terminer par « } ».")) {
            goto echec_dico;
        }
        n->comme.dictionnaire.cles = cles;
        n->comme.dictionnaire.valeurs = valeurs;
        n->comme.dictionnaire.nombre = nombre;
        return n;

    echec_dico:
        for (size_t i = 0; i < nombre; i++) {
            noeud_liberer(cles[i]);
            noeud_liberer(valeurs[i]);
        }
        free(cles);
        free(valeurs);
        noeud_liberer(n);
        return NULL;
    }
    case J_FONCTION: {
        /* fonction anonyme : fonction(a, b) … fin */
        Noeud *n = noeud_creer(N_FONCTION_ANONYME, j->position);
        char **parametres = NULL;
        size_t nombre_parametres = 0;

        avancer(a);
        if (!consommer(a, J_PARENTHESE_GAUCHE,
                       "Une fonction anonyme s’écrit « fonction(a, b) … fin ».")) {
            noeud_liberer(n);
            return NULL;
        }
        sauter_lignes(a);
        if (!est(a, J_PARENTHESE_DROITE)) {
            for (;;) {
                Jeton *p = courant(a);
                if (p->type != J_IDENTIFIANT) {
                    erreur_signaler(ERREUR_SYNTAXE, p->position,
                                    "Un paramètre de fonction doit être un nom.");
                    goto echec_fonction;
                }
                avancer(a);
                for (size_t k = 0; k < nombre_parametres; k++) {
                    if (strcmp(parametres[k], p->texte) == 0) {
                        erreur_signaler(ERREUR_SYNTAXE, p->position,
                                        "Le paramètre « %s » est déclaré deux fois dans "
                                        "la même fonction.", p->texte);
                        goto echec_fonction;
                    }
                }
                parametres = realloc(parametres, (nombre_parametres + 1) * sizeof *parametres);
                parametres[nombre_parametres++] = strdup(p->texte);
                sauter_lignes(a);
                if (est(a, J_VIRGULE)) {
                    avancer(a);
                    sauter_lignes(a);
                    if (est(a, J_PARENTHESE_DROITE)) {
                        break;
                    }
                    continue;
                }
                break;
            }
        }
        if (!consommer(a, J_PARENTHESE_DROITE,
                       "La liste des paramètres doit se terminer par « ) ».")) {
            goto echec_fonction;
        }
        sauter_lignes(a);
        {
            Instruction **corps = NULL;
            size_t nombre_corps = 0;

            if (!analyser_bloc(a, J_FIN, &corps, &nombre_corps, "fonction anonyme",
                               j->position)) {
                goto echec_fonction;
            }
            if (!consommer(a, J_FIN,
                           "Le bloc « fonction anonyme » doit se terminer par « fin ».")) {
                for (size_t i = 0; i < nombre_corps; i++) {
                    instruction_liberer(corps[i]);
                }
                free(corps);
                goto echec_fonction;
            }
            n->comme.fonction_anonyme.corps = corps;
            n->comme.fonction_anonyme.nombre_corps = nombre_corps;
        }
        n->comme.fonction_anonyme.parametres = parametres;
        n->comme.fonction_anonyme.nombre_parametres = nombre_parametres;
        return n;

    echec_fonction:
        for (size_t i = 0; i < nombre_parametres; i++) {
            free(parametres[i]);
        }
        free(parametres);
        noeud_liberer(n);
        return NULL;
    }
    default:
        erreur_signaler(ERREUR_SYNTAXE, j->position,
                        "Une expression est attendue, mais on trouve %s.",
                        nom_jeton(j));
        return NULL;
    }
}

static Noeud *analyser_postfixe(Analyseur *a)
{
    Noeud *expression = analyser_primaire(a);

    if (expression == NULL) {
        return NULL;
    }

    for (;;) {
        if (est(a, J_PARENTHESE_GAUCHE)) {
            Jeton *p = avancer(a);
            Noeud **arguments = NULL;
            size_t nombre = 0;
            Noeud *appel;

            sauter_lignes(a);
            if (!est(a, J_PARENTHESE_DROITE)) {
                for (;;) {
                    Noeud *argument = analyser_expression(a);
                    if (argument == NULL) {
                        for (size_t i = 0; i < nombre; i++) {
                            noeud_liberer(arguments[i]);
                        }
                        free(arguments);
                        noeud_liberer(expression);
                        return NULL;
                    }
                    arguments = realloc(arguments, (nombre + 1) * sizeof *arguments);
                    arguments[nombre++] = argument;
                    sauter_lignes(a);
                    if (est(a, J_VIRGULE)) {
                        avancer(a);
                        sauter_lignes(a);
                        if (est(a, J_PARENTHESE_DROITE)) {
                            break;
                        }
                        continue;
                    }
                    break;
                }
            }
            if (!consommer(a, J_PARENTHESE_DROITE,
                           "L’appel de fonction doit se terminer par « ) ».")) {
                for (size_t i = 0; i < nombre; i++) {
                    noeud_liberer(arguments[i]);
                }
                free(arguments);
                noeud_liberer(expression);
                return NULL;
            }
            appel = noeud_creer(N_APPEL, p->position);
            appel->comme.appel.fonction = expression;
            appel->comme.appel.arguments = arguments;
            appel->comme.appel.nombre = nombre;
            expression = appel;
            continue;
        }
        if (est(a, J_CROCHET_GAUCHE)) {
            Jeton *c = avancer(a);
            Noeud *indice;
            Noeud *index;

            sauter_lignes(a);
            indice = analyser_expression(a);
            if (indice == NULL) {
                noeud_liberer(expression);
                return NULL;
            }
            sauter_lignes(a);
            if (!consommer(a, J_CROCHET_DROIT,
                           "L’indexation doit se terminer par « ] ».")) {
                noeud_liberer(indice);
                noeud_liberer(expression);
                return NULL;
            }
            index = noeud_creer(N_INDEX, c->position);
            index->comme.index.objet = expression;
            index->comme.index.indice = indice;
            expression = index;
            continue;
        }
        break;
    }

    return expression;
}

static Noeud *analyser_unaire(Analyseur *a)
{
    if (est(a, J_MOINS)) {
        Jeton *op = avancer(a);
        Noeud *operande;
        Noeud *n;

        sauter_lignes(a);
        operande = analyser_unaire(a);
        if (operande == NULL) {
            return NULL;
        }
        n = noeud_creer(N_UNAIRE, op->position);
        n->comme.unaire.operateur = "-";
        n->comme.unaire.operande = operande;
        return n;
    }
    return analyser_postfixe(a);
}

static Noeud *analyser_multiplication(Analyseur *a)
{
    Noeud *gauche = analyser_unaire(a);

    if (gauche == NULL) {
        return NULL;
    }
    while (est(a, J_ETOILE) || est(a, J_DIVISION)) {
        Jeton *op = avancer(a);
        Noeud *droite;
        Noeud *n;

        sauter_lignes(a);
        droite = analyser_unaire(a);
        if (droite == NULL) {
            noeud_liberer(gauche);
            return NULL;
        }
        n = noeud_creer(N_BINAIRE, op->position);
        n->comme.binaire.operateur = op->type == J_ETOILE ? "*" : "/";
        n->comme.binaire.gauche = gauche;
        n->comme.binaire.droite = droite;
        gauche = n;
    }
    return gauche;
}

static Noeud *analyser_addition(Analyseur *a)
{
    Noeud *gauche = analyser_multiplication(a);

    if (gauche == NULL) {
        return NULL;
    }
    while (est(a, J_PLUS) || est(a, J_MOINS)) {
        Jeton *op = avancer(a);
        Noeud *droite;
        Noeud *n;

        sauter_lignes(a);
        droite = analyser_multiplication(a);
        if (droite == NULL) {
            noeud_liberer(gauche);
            return NULL;
        }
        n = noeud_creer(N_BINAIRE, op->position);
        n->comme.binaire.operateur = op->type == J_PLUS ? "+" : "-";
        n->comme.binaire.gauche = gauche;
        n->comme.binaire.droite = droite;
        gauche = n;
    }
    return gauche;
}

static const char *operateur_comparaison(TypeJeton type)
{
    switch (type) {
    case J_EGALITE:           return "==";
    case J_INEGALITE:         return "!=";
    case J_INFERIEUR:         return "<";
    case J_INFERIEUR_EGAL:    return "<=";
    case J_SUPERIEUR:         return ">";
    case J_SUPERIEUR_EGAL:    return ">=";
    default:                  return NULL;
    }
}

static Noeud *analyser_comparaison(Analyseur *a)
{
    Noeud *gauche = analyser_addition(a);

    if (gauche == NULL) {
        return NULL;
    }
    while (operateur_comparaison(type_courant(a)) != NULL) {
        Jeton *op = avancer(a);
        Noeud *droite;
        Noeud *n;

        sauter_lignes(a);
        droite = analyser_addition(a);
        if (droite == NULL) {
            noeud_liberer(gauche);
            return NULL;
        }
        n = noeud_creer(N_BINAIRE, op->position);
        n->comme.binaire.operateur = operateur_comparaison(op->type);
        n->comme.binaire.gauche = gauche;
        n->comme.binaire.droite = droite;
        gauche = n;
    }
    return gauche;
}

static Noeud *analyser_non(Analyseur *a)
{
    if (est(a, J_NON)) {
        Jeton *op = avancer(a);
        Noeud *operande;
        Noeud *n;

        sauter_lignes(a);
        operande = analyser_non(a);
        if (operande == NULL) {
            return NULL;
        }
        n = noeud_creer(N_UNAIRE, op->position);
        n->comme.unaire.operateur = "non";
        n->comme.unaire.operande = operande;
        return n;
    }
    return analyser_comparaison(a);
}

static Noeud *analyser_et(Analyseur *a)
{
    Noeud *gauche = analyser_non(a);

    if (gauche == NULL) {
        return NULL;
    }
    while (est(a, J_ET)) {
        Jeton *op = avancer(a);
        Noeud *droite;
        Noeud *n;

        sauter_lignes(a);
        droite = analyser_non(a);
        if (droite == NULL) {
            noeud_liberer(gauche);
            return NULL;
        }
        n = noeud_creer(N_BINAIRE, op->position);
        n->comme.binaire.operateur = "et";
        n->comme.binaire.gauche = gauche;
        n->comme.binaire.droite = droite;
        gauche = n;
    }
    return gauche;
}

static Noeud *analyser_expression(Analyseur *a)
{
    Noeud *gauche = analyser_et(a);

    if (gauche == NULL) {
        return NULL;
    }
    while (est(a, J_OU)) {
        Jeton *op = avancer(a);
        Noeud *droite;
        Noeud *n;

        sauter_lignes(a);
        droite = analyser_et(a);
        if (droite == NULL) {
            noeud_liberer(gauche);
            return NULL;
        }
        n = noeud_creer(N_BINAIRE, op->position);
        n->comme.binaire.operateur = "ou";
        n->comme.binaire.gauche = gauche;
        n->comme.binaire.droite = droite;
        gauche = n;
    }
    return gauche;
}

/* ------------------------------------------------------------------
 * 指令
 * ------------------------------------------------------------------ */

static bool analyser_bloc_2(Analyseur *a, TypeJeton terminal, TypeJeton terminal2,
                            Instruction ***sortie, size_t *nombre,
                            const char *nom_bloc, Position ouverture)
{
    Instruction **instructions = NULL;
    size_t n = 0;

    sauter_lignes(a);
    while (type_courant(a) != terminal &&
           (terminal2 == J_FIN_FICHIER || type_courant(a) != terminal2)) {
        Instruction *instruction;

        if (est(a, J_FIN_FICHIER)) {
            for (size_t i = 0; i < n; i++) {
                instruction_liberer(instructions[i]);
            }
            free(instructions);
            erreur_signaler(ERREUR_SYNTAXE, courant(a)->position,
                            "Le bloc « %s » ouvert ligne %d n’est pas terminé : "
                            "il manque une instruction de fermeture « fin ».",
                            nom_bloc, ouverture.ligne);
            return false;
        }
        if (est(a, J_FIN) && terminal != J_FIN) {
            for (size_t i = 0; i < n; i++) {
                instruction_liberer(instructions[i]);
            }
            free(instructions);
            erreur_signaler(ERREUR_SYNTAXE, courant(a)->position,
                            "Le bloc « %s » est interrompu par un « fin » inattendu.",
                            nom_bloc);
            return false;
        }
        instruction = analyser_instruction(a);
        if (instruction == NULL) {
            for (size_t i = 0; i < n; i++) {
                instruction_liberer(instructions[i]);
            }
            free(instructions);
            return false;
        }
        instructions = realloc(instructions, (n + 1) * sizeof *instructions);
        instructions[n++] = instruction;
        sauter_lignes(a);
    }

    *sortie = instructions;
    *nombre = n;
    return true;
}

static bool analyser_bloc(Analyseur *a, TypeJeton terminal,
                          Instruction ***sortie, size_t *nombre,
                          const char *nom_bloc, Position ouverture)
{
    return analyser_bloc_2(a, terminal, J_FIN_FICHIER, sortie, nombre, nom_bloc,
                           ouverture);
}

static Instruction *analyser_declaration(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Instruction *i;
    Jeton *nom;

    if (type_courant(a) != J_IDENTIFIANT) {
        erreur_signaler(ERREUR_SYNTAXE, courant(a)->position,
                        "Après « soit » ou « variable », il faut un nom de variable.");
        return NULL;
    }
    nom = avancer(a);
    if (!consommer(a, J_AFFECTATION,
                   "Après le nom de la variable, il faut le symbole « = » suivi "
                   "d’une valeur.")) {
        return NULL;
    }
    sauter_lignes(a);
    {
        Noeud *expression = analyser_expression(a);
        if (expression == NULL) {
            return NULL;
        }
        i = instruction_creer(I_DECLARATION, mot->position);
        i->comme.declaration.nom = strdup(nom->texte);
        i->comme.declaration.expression = expression;
        i->comme.declaration.mutable_ = (mot->type == J_VARIABLE);
    }
    return i;
}

static Instruction *analyser_si(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Noeud *condition;
    Instruction **alors = NULL;
    size_t nombre_alors = 0;
    Instruction **sinon = NULL;
    size_t nombre_sinon = 0;
    Instruction *i;

    condition = analyser_expression(a);
    if (condition == NULL) {
        return NULL;
    }
    sauter_lignes(a);
    if (!consommer(a, J_ALORS,
                   "Après la condition d’un « si », il faut le mot-clé « alors ».")) {
        noeud_liberer(condition);
        return NULL;
    }
    if (!analyser_bloc_2(a, J_SINON, J_FIN, &alors, &nombre_alors, "si",
                         mot->position)) {
        noeud_liberer(condition);
        return NULL;
    }
    if (est(a, J_SINON)) {
        avancer(a);
        sauter_lignes(a);
        if (!analyser_bloc(a, J_FIN, &sinon, &nombre_sinon, "sinon", mot->position)) {
            noeud_liberer(condition);
            for (size_t k = 0; k < nombre_alors; k++) instruction_liberer(alors[k]);
            free(alors);
            return NULL;
        }
    }
    if (!consommer(a, J_FIN, "Le bloc « si » doit se terminer par « fin ».")) {
        noeud_liberer(condition);
        for (size_t k = 0; k < nombre_alors; k++) instruction_liberer(alors[k]);
        for (size_t k = 0; k < nombre_sinon; k++) instruction_liberer(sinon[k]);
        free(alors);
        free(sinon);
        return NULL;
    }

    i = instruction_creer(I_SI, mot->position);
    i->comme.si.condition = condition;
    i->comme.si.alors = alors;
    i->comme.si.nombre_alors = nombre_alors;
    i->comme.si.sinon = sinon;
    i->comme.si.nombre_sinon = nombre_sinon;
    return i;
}

static Instruction *analyser_tant_que(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Noeud *condition;
    Instruction **corps = NULL;
    size_t nombre_corps = 0;
    Instruction *i;

    if (!consommer(a, J_QUE, "Après « tant », il faut le mot-clé « que ».")) {
        return NULL;
    }
    condition = analyser_expression(a);
    if (condition == NULL) {
        return NULL;
    }
    sauter_lignes(a);
    if (!consommer(a, J_FAIRE,
                   "Après la condition d’une boucle « tant que », il faut le "
                   "mot-clé « faire ».")) {
        noeud_liberer(condition);
        return NULL;
    }
    if (!analyser_bloc(a, J_FIN, &corps, &nombre_corps, "tant que", mot->position)) {
        noeud_liberer(condition);
        return NULL;
    }
    if (!consommer(a, J_FIN, "Le bloc « tant que » doit se terminer par « fin ».")) {
        noeud_liberer(condition);
        for (size_t k = 0; k < nombre_corps; k++) instruction_liberer(corps[k]);
        free(corps);
        return NULL;
    }

    i = instruction_creer(I_TANT_QUE, mot->position);
    i->comme.tant_que.condition = condition;
    i->comme.tant_que.corps = corps;
    i->comme.tant_que.nombre_corps = nombre_corps;
    return i;
}

static Instruction *analyser_pour_chaque(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Jeton *nom;
    Noeud *iterable;
    Instruction **corps = NULL;
    size_t nombre_corps = 0;
    Instruction *i;

    if (!consommer(a, J_CHAQUE, "Après « pour », il faut le mot-clé « chaque ».")) {
        return NULL;
    }
    if (type_courant(a) != J_IDENTIFIANT) {
        erreur_signaler(ERREUR_SYNTAXE, courant(a)->position,
                        "Après « pour chaque », il faut un nom de variable.");
        return NULL;
    }
    nom = avancer(a);
    if (!consommer(a, J_DANS,
                   "Après le nom de la variable de boucle, il faut le mot-clé « dans ».")) {
        return NULL;
    }
    iterable = analyser_expression(a);
    if (iterable == NULL) {
        return NULL;
    }
    sauter_lignes(a);
    if (!consommer(a, J_FAIRE,
                   "Après l’expression à parcourir, il faut le mot-clé « faire ».")) {
        noeud_liberer(iterable);
        return NULL;
    }
    if (!analyser_bloc(a, J_FIN, &corps, &nombre_corps, "pour chaque", mot->position)) {
        noeud_liberer(iterable);
        return NULL;
    }
    if (!consommer(a, J_FIN, "Le bloc « pour chaque » doit se terminer par « fin ».")) {
        noeud_liberer(iterable);
        for (size_t k = 0; k < nombre_corps; k++) instruction_liberer(corps[k]);
        free(corps);
        return NULL;
    }

    i = instruction_creer(I_POUR_CHAQUE, mot->position);
    i->comme.pour_chaque.nom = strdup(nom->texte);
    i->comme.pour_chaque.iterable = iterable;
    i->comme.pour_chaque.corps = corps;
    i->comme.pour_chaque.nombre_corps = nombre_corps;
    return i;
}

static Instruction *analyser_fonction(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Jeton *nom;
    char **parametres = NULL;
    size_t nombre_parametres = 0;
    Instruction **corps = NULL;
    size_t nombre_corps = 0;
    Instruction *i;

    if (type_courant(a) != J_IDENTIFIANT) {
        erreur_signaler(ERREUR_SYNTAXE, courant(a)->position,
                        "Après « fonction », il faut un nom de fonction.");
        return NULL;
    }
    nom = avancer(a);
    if (!consommer(a, J_PARENTHESE_GAUCHE,
                   "Après le nom de fonction, il faut une parenthèse ouvrante « ( ».")) {
        return NULL;
    }
    sauter_lignes(a);
    if (!est(a, J_PARENTHESE_DROITE)) {
        for (;;) {
            Jeton *p = courant(a);
            if (p->type != J_IDENTIFIANT) {
                erreur_signaler(ERREUR_SYNTAXE, p->position,
                                "Un paramètre de fonction doit être un nom.");
                goto echec;
            }
            avancer(a);
            for (size_t k = 0; k < nombre_parametres; k++) {
                if (strcmp(parametres[k], p->texte) == 0) {
                    erreur_signaler(ERREUR_SYNTAXE, p->position,
                                    "Le paramètre « %s » est déclaré deux fois dans "
                                    "la même fonction.", p->texte);
                    goto echec;
                }
            }
            parametres = realloc(parametres, (nombre_parametres + 1) * sizeof *parametres);
            parametres[nombre_parametres++] = strdup(p->texte);
            sauter_lignes(a);
            if (est(a, J_VIRGULE)) {
                avancer(a);
                sauter_lignes(a);
                if (est(a, J_PARENTHESE_DROITE)) {
                    break;
                }
                continue;
            }
            break;
        }
    }
    if (!consommer(a, J_PARENTHESE_DROITE,
                   "La liste des paramètres doit se terminer par « ) ».")) {
        goto echec;
    }
    sauter_lignes(a);
    if (!analyser_bloc(a, J_FIN, &corps, &nombre_corps, "fonction", mot->position)) {
        goto echec;
    }
    if (!consommer(a, J_FIN, "Le bloc « fonction » doit se terminer par « fin ».")) {
        for (size_t k = 0; k < nombre_corps; k++) instruction_liberer(corps[k]);
        free(corps);
        goto echec;
    }

    i = instruction_creer(I_FONCTION, mot->position);
    i->comme.fonction.nom = strdup(nom->texte);
    i->comme.fonction.parametres = parametres;
    i->comme.fonction.nombre_parametres = nombre_parametres;
    i->comme.fonction.corps = corps;
    i->comme.fonction.nombre_corps = nombre_corps;
    return i;

echec:
    for (size_t k = 0; k < nombre_parametres; k++) {
        free(parametres[k]);
    }
    free(parametres);
    return NULL;
}

static Instruction *analyser_retourner(Analyseur *a)
{
    Jeton *mot = avancer(a);
    Instruction *i = instruction_creer(I_RETOURNER, mot->position);

    if (est(a, J_NOUVELLE_LIGNE) || est(a, J_FIN_FICHIER) ||
        est(a, J_FIN) || est(a, J_SINON)) {
        i->comme.retourner.expression = NULL;
        return i;
    }
    {
        Noeud *expression = analyser_expression(a);
        if (expression == NULL) {
            instruction_liberer(i);
            return NULL;
        }
        i->comme.retourner.expression = expression;
    }
    return i;
}

static Instruction *analyser_expression_ou_affectation(Analyseur *a)
{
    Position pos = courant(a)->position;
    Noeud *expression = analyser_expression(a);

    if (expression == NULL) {
        return NULL;
    }
    if (est(a, J_AFFECTATION)) {
        Jeton *op = avancer(a);
        Noeud *valeur;
        Instruction *i;

        if (expression->type != N_NOM && expression->type != N_INDEX) {
            noeud_liberer(expression);
            erreur_signaler(ERREUR_SYNTAXE, op->position,
                            "La cible d’une affectation doit être un nom de variable "
                            "ou un élément indexé, par exemple « t[0] = valeur ».");
            return NULL;
        }
        sauter_lignes(a);
        valeur = analyser_expression(a);
        if (valeur == NULL) {
            noeud_liberer(expression);
            return NULL;
        }
        i = instruction_creer(I_AFFECTATION, pos);
        i->comme.affectation.cible = expression;
        i->comme.affectation.expression = valeur;
        return i;
    }
    {
        Instruction *i = instruction_creer(I_EXPRESSION, pos);
        i->comme.expression.expression = expression;
        return i;
    }
}

static Instruction *analyser_instruction(Analyseur *a)
{
    switch (type_courant(a)) {
    case J_SOIT:
    case J_VARIABLE:
        return analyser_declaration(a);
    case J_SI:
        return analyser_si(a);
    case J_TANT:
        return analyser_tant_que(a);
    case J_POUR:
        return analyser_pour_chaque(a);
    case J_FONCTION:
        return analyser_fonction(a);
    case J_RETOURNER:
        return analyser_retourner(a);
    default:
        return analyser_expression_ou_affectation(a);
    }
}

bool analyser_programme(ListeJetons *jetons, Programme *sortie)
{
    Analyseur a;
    Instruction **instructions = NULL;
    size_t n = 0;

    memset(&a, 0, sizeof a);
    a.jetons = jetons->jetons;
    a.nombre = jetons->nombre;

    sauter_lignes(&a);
    while (!est(&a, J_FIN_FICHIER)) {
        Instruction *instruction;

        if (est(&a, J_FIN)) {
            for (size_t i = 0; i < n; i++) {
                instruction_liberer(instructions[i]);
            }
            free(instructions);
            erreur_signaler(ERREUR_SYNTAXE, courant(&a)->position,
                            "Le mot-clé « fin » est inattendu : il ne correspond à "
                            "aucun bloc ouvert.");
            return false;
        }
        instruction = analyser_instruction(&a);
        if (instruction == NULL) {
            for (size_t i = 0; i < n; i++) {
                instruction_liberer(instructions[i]);
            }
            free(instructions);
            return false;
        }
        instructions = realloc(instructions, (n + 1) * sizeof *instructions);
        instructions[n++] = instruction;
        sauter_lignes(&a);
    }

    sortie->instructions = instructions;
    sortie->nombre = n;
    return true;
}

/* ------------------------------------------------------------------
 * Fragments pour le langage d’interface
 * ------------------------------------------------------------------ */
bool analyseur_expression_isolee(ListeJetons *jetons, size_t depart,
                                 Noeud **sortie, size_t *arrivee)
{
    Analyseur a;

    memset(&a, 0, sizeof a);
    a.jetons = jetons->jetons;
    a.nombre = jetons->nombre;
    a.index = depart < jetons->nombre ? depart : jetons->nombre;

    sauter_lignes(&a);
    *sortie = analyser_expression(&a);
    if (*sortie == NULL) {
        return false;
    }
    if (arrivee != NULL) {
        *arrivee = a.index;
    }
    return true;
}

bool analyseur_instruction_isolee(ListeJetons *jetons, size_t depart,
                                  Instruction **sortie, size_t *arrivee)
{
    Analyseur a;

    memset(&a, 0, sizeof a);
    a.jetons = jetons->jetons;
    a.nombre = jetons->nombre;
    a.index = depart < jetons->nombre ? depart : jetons->nombre;

    sauter_lignes(&a);
    *sortie = analyser_instruction(&a);
    if (*sortie == NULL) {
        return false;
    }
    if (arrivee != NULL) {
        *arrivee = a.index;
    }
    return true;
}

bool analyseur_instructions_isolees(ListeJetons *jetons, size_t depart,
                                    Instruction ***sortie, size_t *nombre,
                                    size_t *arrivee)
{
    Analyseur a;
    Position ouverture;

    memset(&a, 0, sizeof a);
    a.jetons = jetons->jetons;
    a.nombre = jetons->nombre;
    a.index = depart < jetons->nombre ? depart : jetons->nombre;

    ouverture = courant(&a)->position;
    sauter_lignes(&a);
    if (!analyser_bloc(&a, J_FIN, sortie, nombre, "instructions", ouverture)) {
        return false;
    }
    if (type_courant(&a) != J_FIN) {
        erreur_signaler(ERREUR_SYNTAXE, courant(&a)->position,
                        "« fin » attendu pour fermer le bloc.");
        return false;
    }
    avancer(&a);
    if (arrivee != NULL) {
        *arrivee = a.index;
    }
    return true;
}
