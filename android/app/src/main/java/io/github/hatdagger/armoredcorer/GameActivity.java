package io.github.hatdagger.armoredcorer;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;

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

    /* SETTINGS > SAVE LOCATION's folder picker (SaveFolder.java); everything
     * else (SDL's own file dialog) goes on to SDL. */
    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == SaveFolder.REQ_PICK) { SaveFolder.onResult(resultCode, data); return; }
        super.onActivityResult(requestCode, resultCode, data);
    }

    /* Split screen, SCREENS: ONE, STACKED (split_android.c): the tablet
     * upright, player 1 on top, player 2 below; otherwise landscape as the
     * manifest has it. Either way round, as the tablet is held. */
    public static void upright(final Activity a, final int on) {
        if (a == null) return;
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                a.setRequestedOrientation(on != 0 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                                                  : ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
            }
        });
    }

    @Override
    protected void onDestroy() {
        ExtScreen.close(this);
        super.onDestroy();
        if (quitting) System.exit(0);
    }
}
