/* ============================================================
 * empreinte.h —— empreintes cryptographiques et aléa
 *
 * SHA-256, HMAC-SHA256 et PBKDF2-HMAC-SHA256 sont implémentés en
 * C99 pur, sans OpenSSL ni aucune bibliothèque externe.
 * ============================================================ */

#ifndef LUCIOLE_EMPREINTE_H
#define LUCIOLE_EMPREINTE_H

#include <stdbool.h>
#include <stddef.h>

#define EMPREINTE_TAILLE 32

/* Calcule SHA-256 sur un bloc d’octets (32 octets de sortie). */
void empreinte_sha256(const void *donnees, size_t longueur,
                      unsigned char sortie[EMPREINTE_TAILLE]);

/* HMAC-SHA256 avec une clé arbitraire (32 octets de sortie). */
void empreinte_hmac_sha256(const void *cle, size_t longueur_cle,
                           const void *message, size_t longueur_message,
                           unsigned char sortie[EMPREINTE_TAILLE]);

/* PBKDF2-HMAC-SHA256, un seul bloc (32 octets de sortie, suffisant pour
 * les mots de passe de Luciole). */
void empreinte_pbkdf2_sha256(const void *mot_de_passe, size_t longueur_mot,
                             const void *sel, size_t longueur_sel,
                             unsigned int iterations,
                             unsigned char sortie[EMPREINTE_TAILLE]);

/* Représentation hexadécimale minuscule (allouée, à libérer). */
char *empreinte_vers_hex(const unsigned char *octets, size_t nombre);

/* Encodage base64 standard avec remplissage (allouée, à libérer).
 * C’est l’unique implémentation : « encoder_base64 » s’en sert aussi. */
char *empreinte_base64(const unsigned char *donnees, size_t longueur);

/* Remplit *sortie avec des octets aléatoires. Utilise /dev/urandom
 * lorsqu’il est disponible, sinon un mélange horloge/rand. */
void empreinte_aleatoire(unsigned char *sortie, size_t nombre);

#endif /* LUCIOLE_EMPREINTE_H */
