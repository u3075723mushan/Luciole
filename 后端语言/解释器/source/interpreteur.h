/* ============================================================
 * interpreteur.h —— 解释执行
 * ============================================================ */

#ifndef LUCIOLE_INTERPRETEUR_H
#define LUCIOLE_INTERPRETEUR_H

#include "arbre.h"

typedef struct Environnement Environnement;

/* 执行入口：返回 0 表示成功。
 * interpreter_session_* 用于交互式终端：全局环境跨行保留。 */
int interpreter_programme(Programme *programme, const char *source,
                          const char *fichier);
void interpreter_session_ouvrir(void);
void interpreter_session_fermer(void);
int interpreter_session_executer(Programme *programme);

/* 供原生函数使用 */
Environnement *environnement_global(void);
bool environnement_definir_global(const char *nom, Valeur v, bool mutable_);
Valeur interpreter_appeler_valeur(Valeur fonction, Valeur *arguments, int nombre,
                                  Position pos);

/* ------------------------------------------------------------------
 * Portées publiques pour le langage d’interface (.lucp)
 *
 * Ces fonctions exposent, sans les réimplémenter, l’environnement, le
 * calcul d’expressions et l’exécution d’instructions de Luciole. Le
 * moteur d’interface s’en sert pour les états, les dérivés, les
 * gestionnaires d’événements et les fonctions de page.
 * ------------------------------------------------------------------ */
Environnement *interpreter_portee_creer(Environnement *parent);
void interpreter_portee_liberer(Environnement *e);
bool interpreter_portee_definir(Environnement *e, const char *nom, Valeur v,
                               bool mutable_);
bool interpreter_portee_lire(Environnement *e, const char *nom, Valeur *sortie);
bool interpreter_portee_affecter(Environnement *e, const char *nom, Valeur v);
bool interpreter_evaluer(Noeud *n, Environnement *e, Valeur *sortie);
bool interpreter_executer_bloc(Instruction **instructions, size_t nombre,
                               Environnement *e);
void interpreter_reinitialiser_erreur(void);

/* Exécute un source inclus (primitive « inclure ») dans la portée
 * globale courante. Renvoie 0 en cas de succès, 1 sinon ; l’erreur
 * éventuelle reste dans l’état global d’erreur. */
int interpreter_executer_inclusion(const char *source, const char *fichier);

#endif /* LUCIOLE_INTERPRETEUR_H */
