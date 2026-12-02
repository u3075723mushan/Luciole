#include "systeme.h"

#import <Cocoa/Cocoa.h>

#include <stdlib.h>
#include <string.h>

static char *copie(NSString *s)
{
    if (s == nil) {
        return NULL;
    }
    const char *utf8 = [s UTF8String];
    if (utf8 == NULL) {
        return NULL;
    }
    char *r = malloc(strlen(utf8) + 1);
    if (r != NULL) {
        strcpy(r, utf8);
    }
    return r;
}

char *systeme_choisir_fichier(const char *filtre)
{
    @autoreleasepool {
        NSOpenPanel *panneau = [NSOpenPanel openPanel];
        (void)filtre;
        [panneau setCanChooseFiles:YES];
        [panneau setCanChooseDirectories:NO];
        [panneau setAllowsMultipleSelection:NO];
        if ([panneau runModal] == NSModalResponseOK) {
            return copie([[panneau URL] path]);
        }
    }
    return NULL;
}

char *systeme_enregistrer_fichier(const char *suggestion)
{
    @autoreleasepool {
        NSSavePanel *panneau = [NSSavePanel savePanel];
        if (suggestion != NULL) {
            [panneau setNameFieldStringValue:[NSString stringWithUTF8String:suggestion]];
        }
        if ([panneau runModal] == NSModalResponseOK) {
            return copie([[panneau URL] path]);
        }
    }
    return NULL;
}

void systeme_notifier(const char *titre, const char *message)
{
    @autoreleasepool {
        NSUserNotification *notification = [[NSUserNotification alloc] init];
        [notification setTitle:[NSString stringWithUTF8String:titre != NULL ? titre : "Luciole"]];
        [notification setInformativeText:[NSString stringWithUTF8String:message != NULL ? message : ""]];
        [[NSUserNotificationCenter defaultUserNotificationCenter]
            deliverNotification:notification];
    }
}

bool systeme_ouvrir_url_externe(const char *url)
{
    @autoreleasepool {
        if (url == NULL) {
            return false;
        }
        NSURL *u = [NSURL URLWithString:[NSString stringWithUTF8String:url]];
        if (u == nil) {
            return false;
        }
        return [[NSWorkspace sharedWorkspace] openURL:u];
    }
}
