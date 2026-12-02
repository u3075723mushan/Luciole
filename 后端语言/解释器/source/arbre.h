/* ============================================================
 * arbre.h —— 抽象语法树
 * ============================================================ */

#ifndef LUCIOLE_ARBRE_H
#define LUCIOLE_ARBRE_H

#include "luciole.h"
#include "lexeur.h"

typedef enum {
    N_LITTERAL,
    N_NOM,
    N_LISTE,
    N_DICTIONNAIRE,
    N_UNAIRE,
    N_BINAIRE,
    N_APPEL,
    N_INDEX,
    N_FONCTION_ANONYME
} TypeNoeud;

typedef enum {
    I_EXPRESSION,
    I_DECLARATION,
    I_AFFECTATION,
    I_SI,
    I_TANT_QUE,
    I_POUR_CHAQUE,
    I_FONCTION,
    I_RETOURNER
} TypeInstruction;

typedef struct Noeud Noeud;
typedef struct Instruction Instruction;

struct Noeud {
    TypeNoeud type;
    Position position;
    union {
        struct {
            Valeur valeur;
            bool est_texte;
            char *texte;
        } litteral;
        struct {
            char *nom;
        } nom;
        struct {
            Noeud **elements;
            size_t nombre;
        } liste;
        struct {
            Noeud **cles;
            Noeud **valeurs;
            size_t nombre;
        } dictionnaire;
        struct {
            const char *operateur;
            Noeud *operande;
        } unaire;
        struct {
            const char *operateur;
            Noeud *gauche;
            Noeud *droite;
        } binaire;
        struct {
            Noeud *fonction;
            Noeud **arguments;
            size_t nombre;
        } appel;
        struct {
            Noeud *objet;
            Noeud *indice;
        } index;
        struct {
            char **parametres;
            size_t nombre_parametres;
            Instruction **corps;
            size_t nombre_corps;
        } fonction_anonyme;
    } comme;
};

struct Instruction {
    TypeInstruction type;
    Position position;
    union {
        struct {
            Noeud *expression;
        } expression;
        struct {
            char *nom;
            Noeud *expression;
            bool mutable_;
        } declaration;
        struct {
            Noeud *cible;
            Noeud *expression;
        } affectation;
        struct {
            Noeud *condition;
            Instruction **alors;
            size_t nombre_alors;
            Instruction **sinon;
            size_t nombre_sinon;
        } si;
        struct {
            Noeud *condition;
            Instruction **corps;
            size_t nombre_corps;
        } tant_que;
        struct {
            char *nom;
            Noeud *iterable;
            Instruction **corps;
            size_t nombre_corps;
        } pour_chaque;
        struct {
            char *nom;
            char **parametres;
            size_t nombre_parametres;
            Instruction **corps;
            size_t nombre_corps;
        } fonction;
        struct {
            Noeud *expression;
        } retourner;
    } comme;
};

typedef struct {
    Instruction **instructions;
    size_t nombre;
} Programme;

/* 表达式节点 */
Noeud *noeud_creer(TypeNoeud type, Position pos);
Instruction *instruction_creer(TypeInstruction type, Position pos);
void noeud_liberer(Noeud *n);
void instruction_liberer(Instruction *i);
void programme_liberer(Programme *p);

/* 深拷贝：函数值需要独立持有函数体，避免 AST 释放后悬空。 */
Instruction **instructions_copier(Instruction **source, size_t nombre);
void instructions_liberer(Instruction **instructions, size_t nombre);

#endif /* LUCIOLE_ARBRE_H */
