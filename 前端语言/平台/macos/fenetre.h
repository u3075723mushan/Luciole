/* fenetre.h —— fenêtre native Cocoa minimale pour le moteur Luciole */

#ifndef LUCIOLE_FENETRE_H
#define LUCIOLE_FENETRE_H

#include "page_runtime.h"

typedef struct FenetreMac FenetreMac;

typedef struct {
    void (*evenement)(PageEvenement *evenement, void *contexte);
    void (*tick)(void *contexte);
    void *contexte;
} FenetreCallbacks;

FenetreMac *fenetre_creer(const char *titre, double largeur, double hauteur,
                          FenetreCallbacks callbacks);
void fenetre_liberer(FenetreMac *fenetre);
void fenetre_definir_image(FenetreMac *fenetre, void *cgimage);
void fenetre_definir_titre(FenetreMac *fenetre, const char *titre);
void fenetre_boucle(FenetreMac *fenetre);
bool fenetre_fermee(FenetreMac *fenetre);
void fenetre_rafraichir(FenetreMac *fenetre);
double fenetre_echelle(FenetreMac *fenetre);
double fenetre_largeur_points(FenetreMac *fenetre);
double fenetre_hauteur_points(FenetreMac *fenetre);
char *fenetre_lire_presse_papier(FenetreMac *fenetre);
void fenetre_ecrire_presse_papier(FenetreMac *fenetre, const char *texte);

#endif /* LUCIOLE_FENETRE_H */
