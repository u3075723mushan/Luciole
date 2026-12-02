/* ============================================================
 * arbre.c —— AST 节点生命周期
 * ============================================================ */

#include "arbre.h"

#include <stdlib.h>
#include <string.h>

Noeud *noeud_creer(TypeNoeud type, Position pos)
{
    Noeud *n = calloc(1, sizeof *n);

    if (n == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return NULL;
    }
    n->type = type;
    n->position = pos;
    return n;
}

Noeud *noeud_copier(Noeud *n);
Instruction *instruction_copier(Instruction *i);

Instruction *instruction_creer(TypeInstruction type, Position pos)
{
    Instruction *i = calloc(1, sizeof *i);

    if (i == NULL) {
        erreur_signaler(ERREUR_MEMOIRE, pos, "Mémoire insuffisante.");
        return NULL;
    }
    i->type = type;
    i->position = pos;
    return i;
}

Noeud *noeud_copier(Noeud *n)
{
    Noeud *c;

    if (n == NULL) {
        return NULL;
    }
    c = noeud_creer(n->type, n->position);
    if (c == NULL) {
        return NULL;
    }
    switch (n->type) {
    case N_LITTERAL:
        c->comme.litteral.valeur = valeur_copier(n->comme.litteral.valeur);
        c->comme.litteral.est_texte = n->comme.litteral.est_texte;
        c->comme.litteral.texte = NULL;
        break;
    case N_NOM:
        c->comme.nom.nom = strdup(n->comme.nom.nom);
        break;
    case N_LISTE:
        c->comme.liste.nombre = n->comme.liste.nombre;
        c->comme.liste.elements = calloc(n->comme.liste.nombre, sizeof(Noeud *));
        for (size_t i = 0; i < n->comme.liste.nombre; i++) {
            c->comme.liste.elements[i] = noeud_copier(n->comme.liste.elements[i]);
        }
        break;
    case N_DICTIONNAIRE:
        c->comme.dictionnaire.nombre = n->comme.dictionnaire.nombre;
        c->comme.dictionnaire.cles = calloc(n->comme.dictionnaire.nombre, sizeof(Noeud *));
        c->comme.dictionnaire.valeurs = calloc(n->comme.dictionnaire.nombre, sizeof(Noeud *));
        for (size_t i = 0; i < n->comme.dictionnaire.nombre; i++) {
            c->comme.dictionnaire.cles[i] = noeud_copier(n->comme.dictionnaire.cles[i]);
            c->comme.dictionnaire.valeurs[i] = noeud_copier(n->comme.dictionnaire.valeurs[i]);
        }
        break;
    case N_UNAIRE:
        c->comme.unaire.operateur = n->comme.unaire.operateur;
        c->comme.unaire.operande = noeud_copier(n->comme.unaire.operande);
        break;
    case N_BINAIRE:
        c->comme.binaire.operateur = n->comme.binaire.operateur;
        c->comme.binaire.gauche = noeud_copier(n->comme.binaire.gauche);
        c->comme.binaire.droite = noeud_copier(n->comme.binaire.droite);
        break;
    case N_APPEL:
        c->comme.appel.fonction = noeud_copier(n->comme.appel.fonction);
        c->comme.appel.nombre = n->comme.appel.nombre;
        c->comme.appel.arguments = calloc(n->comme.appel.nombre, sizeof(Noeud *));
        for (size_t i = 0; i < n->comme.appel.nombre; i++) {
            c->comme.appel.arguments[i] = noeud_copier(n->comme.appel.arguments[i]);
        }
        break;
    case N_INDEX:
        c->comme.index.objet = noeud_copier(n->comme.index.objet);
        c->comme.index.indice = noeud_copier(n->comme.index.indice);
        break;
    case N_FONCTION_ANONYME:
        c->comme.fonction_anonyme.nombre_parametres = n->comme.fonction_anonyme.nombre_parametres;
        c->comme.fonction_anonyme.parametres = calloc(
            n->comme.fonction_anonyme.nombre_parametres, sizeof(char *));
        for (size_t i = 0; i < n->comme.fonction_anonyme.nombre_parametres; i++) {
            c->comme.fonction_anonyme.parametres[i] =
                strdup(n->comme.fonction_anonyme.parametres[i]);
        }
        c->comme.fonction_anonyme.nombre_corps = n->comme.fonction_anonyme.nombre_corps;
        c->comme.fonction_anonyme.corps = instructions_copier(
            n->comme.fonction_anonyme.corps, n->comme.fonction_anonyme.nombre_corps);
        break;
    }
    return c;
}

Instruction *instruction_copier(Instruction *i)
{
    Instruction *c;

    if (i == NULL) {
        return NULL;
    }
    c = instruction_creer(i->type, i->position);
    if (c == NULL) {
        return NULL;
    }
    switch (i->type) {
    case I_EXPRESSION:
        c->comme.expression.expression = noeud_copier(i->comme.expression.expression);
        break;
    case I_DECLARATION:
        c->comme.declaration.nom = strdup(i->comme.declaration.nom);
        c->comme.declaration.expression = noeud_copier(i->comme.declaration.expression);
        c->comme.declaration.mutable_ = i->comme.declaration.mutable_;
        break;
    case I_AFFECTATION:
        c->comme.affectation.cible = noeud_copier(i->comme.affectation.cible);
        c->comme.affectation.expression = noeud_copier(i->comme.affectation.expression);
        break;
    case I_SI:
        c->comme.si.condition = noeud_copier(i->comme.si.condition);
        c->comme.si.alors = instructions_copier(i->comme.si.alors, i->comme.si.nombre_alors);
        c->comme.si.nombre_alors = i->comme.si.nombre_alors;
        c->comme.si.sinon = instructions_copier(i->comme.si.sinon, i->comme.si.nombre_sinon);
        c->comme.si.nombre_sinon = i->comme.si.nombre_sinon;
        break;
    case I_TANT_QUE:
        c->comme.tant_que.condition = noeud_copier(i->comme.tant_que.condition);
        c->comme.tant_que.corps = instructions_copier(i->comme.tant_que.corps,
                                                      i->comme.tant_que.nombre_corps);
        c->comme.tant_que.nombre_corps = i->comme.tant_que.nombre_corps;
        break;
    case I_POUR_CHAQUE:
        c->comme.pour_chaque.nom = strdup(i->comme.pour_chaque.nom);
        c->comme.pour_chaque.iterable = noeud_copier(i->comme.pour_chaque.iterable);
        c->comme.pour_chaque.corps = instructions_copier(i->comme.pour_chaque.corps,
                                                         i->comme.pour_chaque.nombre_corps);
        c->comme.pour_chaque.nombre_corps = i->comme.pour_chaque.nombre_corps;
        break;
    case I_FONCTION:
        c->comme.fonction.nom = strdup(i->comme.fonction.nom);
        c->comme.fonction.nombre_parametres = i->comme.fonction.nombre_parametres;
        c->comme.fonction.parametres = calloc(i->comme.fonction.nombre_parametres, sizeof(char *));
        for (size_t k = 0; k < i->comme.fonction.nombre_parametres; k++) {
            c->comme.fonction.parametres[k] = strdup(i->comme.fonction.parametres[k]);
        }
        c->comme.fonction.corps = instructions_copier(i->comme.fonction.corps,
                                                      i->comme.fonction.nombre_corps);
        c->comme.fonction.nombre_corps = i->comme.fonction.nombre_corps;
        break;
    case I_RETOURNER:
        c->comme.retourner.expression = noeud_copier(i->comme.retourner.expression);
        break;
    }
    return c;
}

void noeud_liberer(Noeud *n)
{
    if (n == NULL) {
        return;
    }
    switch (n->type) {
    case N_LITTERAL:
        free(n->comme.litteral.texte);
        /* Toujours libérer : un entier peut détenir une forme décimale. */
        valeur_liberer(&n->comme.litteral.valeur);
        break;
    case N_NOM:
        free(n->comme.nom.nom);
        break;
    case N_LISTE:
        for (size_t i = 0; i < n->comme.liste.nombre; i++) {
            noeud_liberer(n->comme.liste.elements[i]);
        }
        free(n->comme.liste.elements);
        break;
    case N_DICTIONNAIRE:
        for (size_t i = 0; i < n->comme.dictionnaire.nombre; i++) {
            noeud_liberer(n->comme.dictionnaire.cles[i]);
            noeud_liberer(n->comme.dictionnaire.valeurs[i]);
        }
        free(n->comme.dictionnaire.cles);
        free(n->comme.dictionnaire.valeurs);
        break;
    case N_UNAIRE:
        noeud_liberer(n->comme.unaire.operande);
        break;
    case N_BINAIRE:
        noeud_liberer(n->comme.binaire.gauche);
        noeud_liberer(n->comme.binaire.droite);
        break;
    case N_APPEL:
        noeud_liberer(n->comme.appel.fonction);
        for (size_t i = 0; i < n->comme.appel.nombre; i++) {
            noeud_liberer(n->comme.appel.arguments[i]);
        }
        free(n->comme.appel.arguments);
        break;
    case N_INDEX:
        noeud_liberer(n->comme.index.objet);
        noeud_liberer(n->comme.index.indice);
        break;
    case N_FONCTION_ANONYME:
        for (size_t i = 0; i < n->comme.fonction_anonyme.nombre_parametres; i++) {
            free(n->comme.fonction_anonyme.parametres[i]);
        }
        free(n->comme.fonction_anonyme.parametres);
        for (size_t i = 0; i < n->comme.fonction_anonyme.nombre_corps; i++) {
            instruction_liberer(n->comme.fonction_anonyme.corps[i]);
        }
        free(n->comme.fonction_anonyme.corps);
        break;
    }
    free(n);
}

static void liberer_tableau(Instruction **tableau, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        instruction_liberer(tableau[i]);
    }
    free(tableau);
}

void instruction_liberer(Instruction *i)
{
    if (i == NULL) {
        return;
    }
    switch (i->type) {
    case I_EXPRESSION:
        noeud_liberer(i->comme.expression.expression);
        break;
    case I_DECLARATION:
        free(i->comme.declaration.nom);
        noeud_liberer(i->comme.declaration.expression);
        break;
    case I_AFFECTATION:
        noeud_liberer(i->comme.affectation.cible);
        noeud_liberer(i->comme.affectation.expression);
        break;
    case I_SI:
        noeud_liberer(i->comme.si.condition);
        liberer_tableau(i->comme.si.alors, i->comme.si.nombre_alors);
        liberer_tableau(i->comme.si.sinon, i->comme.si.nombre_sinon);
        break;
    case I_TANT_QUE:
        noeud_liberer(i->comme.tant_que.condition);
        liberer_tableau(i->comme.tant_que.corps, i->comme.tant_que.nombre_corps);
        break;
    case I_POUR_CHAQUE:
        free(i->comme.pour_chaque.nom);
        noeud_liberer(i->comme.pour_chaque.iterable);
        liberer_tableau(i->comme.pour_chaque.corps, i->comme.pour_chaque.nombre_corps);
        break;
    case I_FONCTION:
        free(i->comme.fonction.nom);
        for (size_t k = 0; k < i->comme.fonction.nombre_parametres; k++) {
            free(i->comme.fonction.parametres[k]);
        }
        free(i->comme.fonction.parametres);
        liberer_tableau(i->comme.fonction.corps, i->comme.fonction.nombre_corps);
        break;
    case I_RETOURNER:
        noeud_liberer(i->comme.retourner.expression);
        break;
    }
    free(i);
}

Instruction **instructions_copier(Instruction **source, size_t nombre)
{
    Instruction **copie;

    if (nombre == 0) {
        return NULL;
    }
    copie = calloc(nombre, sizeof *copie);
    if (copie == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < nombre; i++) {
        copie[i] = instruction_copier(source[i]);
        if (copie[i] == NULL) {
            for (size_t k = 0; k < i; k++) {
                instruction_liberer(copie[k]);
            }
            free(copie);
            return NULL;
        }
    }
    return copie;
}

void instructions_liberer(Instruction **instructions, size_t nombre)
{
    if (instructions == NULL) {
        return;
    }
    for (size_t i = 0; i < nombre; i++) {
        instruction_liberer(instructions[i]);
    }
    free(instructions);
}

void programme_liberer(Programme *p)
{
    if (p == NULL) {
        return;
    }
    liberer_tableau(p->instructions, p->nombre);
    p->instructions = NULL;
    p->nombre = 0;
}
