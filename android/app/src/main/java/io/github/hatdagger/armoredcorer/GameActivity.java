package io.github.hatdagger.armoredcorer;

import org.libsdl.app.SDLActivity;

/* SDL's activity with a clean exit (2026-11-29). When the game quits
 * (SYSTEM > QUIT), SDL only calls finish(): the card stayed in recents, and
 * some handhelds (Retroid Pocket 5) can't swipe it away. Here quitting also
 * removes the task from recents and ends the process, so the next start is
 * a fresh one (the game's C side keeps state in globals). */
public class GameActivity extends SDLActivity {
    private boolean quitting;

    @Override
    public void finish() {
        quitting = true;
        finishAndRemoveTask();   /* calls Activity's own finish internally, not this one */
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (quitting) System.exit(0);
    }
}
