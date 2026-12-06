package io.github.hatdagger.armoredcorer;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.content.DialogInterface;
import android.hardware.display.DisplayManager;
import android.view.Display;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

/* Split screen, SCREENS: TWO on Android (split_android.c,
 * docs/SPLIT-SCREEN-ANDROID.md): player 2's view on the tablet's video out
 * (USB-C to HDMI, a dock). Android mirrors the tablet there until an app
 * shows a Presentation on it; this one is a single SurfaceView whose
 * Surface goes to the game, which draws player 2's frames into it with its
 * own GL context. With DeX or desktop mode the screen may not be offered
 * as a presentation display; then it isn't listed. */
public class ExtScreen {
    private static Presentation shown;

    /* The Surface to draw into, or null when it is going away (the game
     * stops using it before this returns). */
    static native void nativeSurface(Object surface);

    private static Display first(Context c) {
        DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return null;
        Display[] d = dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION);
        return d != null && d.length > 0 ? d[0] : null;
    }

    /* The video out screen's name, or null with none plugged in. */
    public static String name(Activity a) {
        if (a == null) return null;
        Display d = first(a);
        return d != null ? d.getName() : null;
    }

    public static void open(final Activity a) {
        if (a == null) return;
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                if (shown != null) return;
                Display d = first(a);
                if (d == null) return;
                final Presentation p = new Presentation(a, d);
                SurfaceView v = new SurfaceView(p.getContext());
                v.getHolder().addCallback(new SurfaceHolder.Callback() {
                    @Override public void surfaceCreated(SurfaceHolder h) {}
                    @Override public void surfaceChanged(SurfaceHolder h, int format, int w, int ht) { nativeSurface(h.getSurface()); }
                    @Override public void surfaceDestroyed(SurfaceHolder h) { nativeSurface(null); }
                });
                /* never takes the controllers' or keyboard's focus from the game */
                if (p.getWindow() != null)
                    p.getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                                           | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE);
                p.setContentView(v);
                v.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                                        | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
                p.setOnDismissListener(new DialogInterface.OnDismissListener() {
                    @Override public void onDismiss(DialogInterface di) { if (shown == p) shown = null; }
                });
                try {
                    p.show();
                    shown = p;
                } catch (WindowManager.InvalidDisplayException e) {
                    shown = null;   /* unplugged meanwhile */
                }
            }
        });
    }

    public static void close(final Activity a) {
        if (a == null) return;
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                if (shown != null) { Presentation p = shown; shown = null; p.dismiss(); }
            }
        });
    }
}
