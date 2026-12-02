/* ============================================================
 * analyseur.h —— 语法分析
 * ============================================================ */

#ifndef LUCIOLE_ANALYSEUR_H
#define LUCIOLE_ANALYSEUR_H

#include "arbre.h"
#include "lexeur.h"

/* 分析整份程序；失败时返回 false 且已设置全局错误。 */
bool analyser_programme(ListeJetons *jetons, Programme *sortie);

#endif /* LUCIOLE_ANALYSEUR_H */

/* ------------------------------------------------------------------
 * Points d’entrée pour le langage d’interface (.lucp)
 *
 * Le langage d’interface partage le lexeur et l’analyseur d’expressions
 * de Luciole : aucune seconde grammaire d’expressions n’est entretenue.
 * Les deux fonctions ci-dessous analysent un fragment à partir d’un
 * index de jetons et renvoient l’index du premier jeton non consommé.
 * ------------------------------------------------------------------ */
bool analyseur_expression_isolee(ListeJetons *jetons, size_t depart,
                                 Noeud **sortie, size_t *arrivee);

/* Analyse des instructions jusqu’au « fin » correspondant, qui est
 * consommé. Utilisé pour les corps de fonctions et les gestionnaires. */
bool analyseur_instructions_isolees(ListeJetons *jetons, size_t depart,
                                    Instruction ***sortie, size_t *nombre,
                                    size_t *arrivee);

/* Analyse une seule instruction (fonction, déclaration…) et renvoie
 * l’index du premier jeton non consommé. */
bool analyseur_instruction_isolee(ListeJetons *jetons, size_t depart,
                                  Instruction **sortie, size_t *arrivee);
