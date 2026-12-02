/* Vérifie l’isolation des pages distantes. */

#include "page_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *requete_factice(void *contexte, const char *methode,
                             const char *url, const char *corps,
                             const char *entetes)
{
    (void)contexte;
    (void)methode;
    (void)url;
    (void)corps;
    (void)entetes;
    return NULL;
}

static int verifier_page(const char *source, const char *attendu)
{
    PageHote hote;
    PageRuntime *rt;
    bool charge;
    const char *erreur;
    int resultat = 0;

    memset(&hote, 0, sizeof hote);
    hote.origine = "https://exemple.test";
    hote.autoriser_fichiers = false;
    hote.autoriser_reseau = true;
    hote.requete = requete_factice;
    rt = page_runtime_creer(&hote);
    charge = page_runtime_charger_source(rt, source, "https://exemple.test/page.lucp");
    erreur = page_runtime_message_erreur(rt);
    if (charge) {
        fprintf(stderr, "ÉCHEC : une page distante a été acceptée alors qu’elle "
                        "devait être refusée.\n");
        resultat = 1;
    } else if (erreur == NULL || strstr(erreur, attendu) == NULL) {
        fprintf(stderr, "ÉCHEC : message inattendu : %s\n",
                erreur != NULL ? erreur : "(aucun)");
        resultat = 1;
    } else {
        printf("  ok   refus distant : %s\n", attendu);
    }
    page_runtime_liberer(rt);
    return resultat;
}

int main(void)
{
    const char *fichier =
        "page \"Test\"\n"
        "  au_démarrage\n"
        "      soit x = lire_fichier(\"/etc/passwd\")\n"
        "  fin\n"
        "fin\n";
    const char *origine =
        "page \"Test\"\n"
        "  au_démarrage\n"
        "      soit x = requête(\"https://autre.test/api\")\n"
        "  fin\n"
        "fin\n";
    int echecs = 0;

    echecs += verifier_page(fichier, "refusée");
    echecs += verifier_page(origine, "origine");
    if (echecs != 0) {
        return 1;
    }
    printf("  ok   isolation des origines\n");
    return 0;
}
