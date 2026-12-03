/* acr-ranker: opens the ACR Ranker (docs/RANKINGS.md) - the game beside it
 * started with --ranker - and closes. A program of its own so the owner has
 * something to double-click (Windows and Linux), with no console window. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (!SDL_Init(0)) return 1;
    const char *base = SDL_GetBasePath();
    char exe[1200];
#ifdef SDL_PLATFORM_WINDOWS
    SDL_snprintf(exe, sizeof exe, "%sarmored-corer.exe", base ? base : "");
#else
    SDL_snprintf(exe, sizeof exe, "%sarmored-corer", base ? base : "");
#endif
    const char *args[] = { exe, "--ranker", NULL };
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_INHERITED);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_INHERITED);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process *p = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!p) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ACR Ranker",
                                 "armored-corer was not found next to acr-ranker. Keep them in the same folder.", NULL);
        SDL_Quit();
        return 1;
    }
    SDL_DestroyProcess(p);   /* (doesn't stop it: the ranker carries on alone) */
    SDL_Quit();
    return 0;
}
