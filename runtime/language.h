// Game languages (runtime/language.c): the text language the game is told is the system's.
#pragma once

typedef struct {
    const char *name;    // shown in the menu
    const char *code;    // nn::settings::LanguageCode the game is given (GetDesiredLanguage)
    const char *folder;  // its name in dawnpeak.ini; NULL: Auto
} TextLanguage;

extern const TextLanguage g_text_languages[];
extern const int g_ntext_languages;

// The LanguageCode the game gets: the setting's, or for Auto the host's UI language (en-US if none matches)
const char *language_text_code(void);
// The setting's index in g_text_languages
int language_text_index(void);
// The game reads it when it starts: language_booted() (each boot) notes the setting it starts with, language_pending()
// tells whether it changed since
void language_booted(void);
int language_pending(void);
