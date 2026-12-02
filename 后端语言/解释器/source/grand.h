/* ============================================================
 * grand.h —— 任意精度整数接口
 * ============================================================ */

#ifndef LUCIOLE_GRAND_H
#define LUCIOLE_GRAND_H

#include <stdbool.h>

char *grand_depuis_entier(long long v);
char *grand_copier(const char *s);
bool grand_est_nul(const char *s);
bool grand_est_negatif(const char *s);
int grand_comparer(const char *a, const char *b);
char *grand_addition(const char *a, const char *b);
char *grand_soustraction(const char *a, const char *b);
char *grand_multiplication(const char *a, const char *b);
char *grand_negation(const char *a);
double grand_vers_double(const char *s);
bool grand_tient_dans_double(const char *s);

#endif /* LUCIOLE_GRAND_H */
