#include "reseau.h"

#include <Foundation/Foundation.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static id chaine(const char *utf8)
{
    return [NSString stringWithUTF8String:utf8 != NULL ? utf8 : ""];
}

static char *copie_utf8(NSString *s)
{
    const char *utf8;
    char *copie;

    if (s == nil) {
        return NULL;
    }
    utf8 = [s UTF8String];
    if (utf8 == NULL) {
        return NULL;
    }
    copie = malloc(strlen(utf8) + 1);
    if (copie != NULL) {
        strcpy(copie, utf8);
    }
    return copie;
}

char *reseau_requete(const char *methode, const char *url, const char *corps,
                     const char *entetes, double delai_secondes)
{
    @autoreleasepool {
        NSMutableURLRequest *requete;
        NSURL *u;
        NSData *donnees = nil;
        NSURLResponse *reponse = nil;
        NSError *erreur = nil;
        NSMutableDictionary *resultat = [NSMutableDictionary dictionary];
        NSData *json;
        NSString *texte;

        if (url == NULL) {
            return strdup("{\"statut\":0,\"erreur\":\"URL vide\"}");
        }
        u = [NSURL URLWithString:chaine(url)];
        if (u == nil) {
            return strdup("{\"statut\":0,\"erreur\":\"URL invalide\"}");
        }
        requete = [NSMutableURLRequest requestWithURL:u
                                          cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                      timeoutInterval:delai_secondes > 0 ? delai_secondes : 20];
        [requete setHTTPMethod:chaine(methode != NULL ? methode : "GET")];
        if (corps != NULL) {
            [requete setHTTPBody:[chaine(corps) dataUsingEncoding:NSUTF8StringEncoding]];
        }
        if (entetes != NULL) {
            char *copie = strdup(entetes);
            char *ligne = strtok(copie, "\n");

            while (ligne != NULL) {
                char *deux_points = strchr(ligne, ':');

                if (deux_points != NULL) {
                    *deux_points = '\0';
                    [requete setValue:chaine(deux_points + 1)
                   forHTTPHeaderField:chaine(ligne)];
                }
                ligne = strtok(NULL, "\n");
            }
            free(copie);
        }
        donnees = [NSURLConnection sendSynchronousRequest:requete
                                        returningResponse:&reponse
                                                    error:&erreur];
        if (erreur != nil) {
            [resultat setObject:@0 forKey:@"statut"];
            [resultat setObject:[erreur localizedDescription] forKey:@"erreur"];
        } else {
            NSInteger statut = 0;
            NSString *corps_texte = @"";
            NSDictionary *entetes_reponse = @{};

            if ([reponse isKindOfClass:[NSHTTPURLResponse class]]) {
                NSHTTPURLResponse *r = (NSHTTPURLResponse *)reponse;

                statut = [r statusCode];
                entetes_reponse = [r allHeaderFields];
            }
            if (donnees != nil) {
                corps_texte = [[NSString alloc] initWithData:donnees
                                                    encoding:NSUTF8StringEncoding];
                if (corps_texte == nil) {
                    corps_texte = [donnees base64EncodedStringWithOptions:0];
                }
            }
            [resultat setObject:@(statut) forKey:@"statut"];
            [resultat setObject:corps_texte forKey:@"corps"];
            [resultat setObject:entetes_reponse forKey:@"entetes"];
        }
        json = [NSJSONSerialization dataWithJSONObject:resultat options:0 error:NULL];
        if (json == nil) {
            return strdup("{\"statut\":0,\"erreur\":\"sérialisation impossible\"}");
        }
        texte = [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
        return copie_utf8(texte);
    }
}

char *reseau_lire_texte(const char *url, char **erreur)
{
    char *reponse = reseau_requete("GET", url, NULL, NULL, 20);
    char *resultat = NULL;

    if (erreur != NULL) {
        *erreur = NULL;
    }
    if (reponse == NULL) {
        if (erreur != NULL) {
            *erreur = strdup("réponse vide");
        }
        return NULL;
    }
    {
        /* analyse minimale du JSON produit par reseau_requete */
        NSData *donnees = [NSData dataWithBytes:reponse length:strlen(reponse)];
        NSDictionary *dictionnaire = [NSJSONSerialization JSONObjectWithData:donnees
                                                                     options:0
                                                                       error:NULL];

        if (dictionnaire == nil) {
            free(reponse);
            if (erreur != NULL) {
                *erreur = strdup("réponse illisible");
            }
            return NULL;
        }
        {
            NSNumber *statut = dictionnaire[@"statut"];
            NSString *corps = dictionnaire[@"corps"];
            NSString *message = dictionnaire[@"erreur"];

            if (statut != nil && [statut integerValue] >= 200 &&
                [statut integerValue] < 400 && corps != nil) {
                resultat = copie_utf8(corps);
            } else if (erreur != NULL) {
                *erreur = copie_utf8(message != nil ? message : @"statut HTTP en erreur");
            }
        }
    }
    free(reponse);
    return resultat;
}

bool reseau_telecharger(const char *url, const char *chemin)
{
    @autoreleasepool {
        NSData *donnees;
        NSError *erreur = nil;

        if (url == NULL || chemin == NULL) {
            return false;
        }
        donnees = [NSData dataWithContentsOfURL:[NSURL URLWithString:chaine(url)]
                                        options:0
                                          error:&erreur];
        if (donnees == nil || erreur != nil) {
            return false;
        }
        return [donnees writeToFile:chaine(chemin) atomically:YES];
    }
}
