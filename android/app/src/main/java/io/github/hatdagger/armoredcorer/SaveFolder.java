package io.github.hatdagger.armoredcorer;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;

/**
 * SYSTEM > SETTINGS > SAVE LOCATION (docs/SAVES.md, 2026-12-04). The game's
 * C side (src/platform/sdl3/save_loc.c) calls these static methods over JNI
 * and reads the state every frame.
 *
 * The saves must stay ordinary files the C code opens by path (and that a
 * sync app such as Syncthing can see), so the picked folder is turned back
 * into a path, and the app needs "All files access" (Android 11+) or the
 * storage permission (Android 6-10) to write there.
 */
public final class SaveFolder {
    static final int REQ_PICK = 0x5AF1, REQ_PERM = 0x5AF2;

    /* keep in step with SF_* in save_loc.c */
    public static final int IDLE = 0, PICKING = 1, PICKED = 2, CANCELLED = 3, NOT_LOCAL = 4;

    static volatile int state = IDLE;
    static volatile String picked = "";

    private SaveFolder() {}

    public static int state() { return state; }
    public static String picked() { return picked; }
    public static void reset() { state = IDLE; picked = ""; }

    /** 1 if the game may write outside its own folder. */
    public static int hasAccess(Activity a) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager() ? 1 : 0;
        if (Build.VERSION.SDK_INT >= 23)
            return a.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED ? 1 : 0;
        return 1;
    }

    /** Android 11+: the "All files access" screen; 6-10: the permission prompt. */
    public static void askAccess(final Activity a) {
        a.runOnUiThread(new Runnable() { public void run() {
            try {
                if (Build.VERSION.SDK_INT >= 30) {
                    try {
                        Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                            Uri.parse("package:" + a.getPackageName()));
                        a.startActivity(i);
                    } catch (Exception e) {
                        a.startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    }
                } else if (Build.VERSION.SDK_INT >= 23) {
                    a.requestPermissions(new String[] {
                        Manifest.permission.WRITE_EXTERNAL_STORAGE, Manifest.permission.READ_EXTERNAL_STORAGE }, REQ_PERM);
                }
            } catch (Exception e) { /* the page says to allow it by hand */ }
        }});
    }

    /** Android's folder picker; the answer comes back through onResult. */
    public static void pick(final Activity a) {
        state = PICKING;
        picked = "";
        a.runOnUiThread(new Runnable() { public void run() {
            try {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                a.startActivityForResult(i, REQ_PICK);
            } catch (Exception e) { state = CANCELLED; }
        }});
    }

    /** From GameActivity.onActivityResult. */
    static void onResult(int resultCode, Intent data) {
        if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) { state = CANCELLED; return; }
        String path = toPath(data.getData());
        if (path == null) { state = NOT_LOCAL; return; }
        picked = path;
        state = PICKED;
    }

    /* "primary:Sync/ACR" -> /storage/emulated/0/Sync/ACR; "1A2B-3C4D:ACR" -> /storage/1A2B-3C4D/ACR.
     * Folders from other providers (Drive, Downloads' virtual folders) have no path. */
    static String toPath(Uri tree) {
        try {
            if (!"com.android.externalstorage.documents".equals(tree.getAuthority())) return null;
            String id = DocumentsContract.getTreeDocumentId(tree);
            int colon = id.indexOf(':');
            if (colon < 0) return null;
            String vol = id.substring(0, colon), rel = id.substring(colon + 1);
            String root = "primary".equalsIgnoreCase(vol)
                ? Environment.getExternalStorageDirectory().getAbsolutePath()
                : "/storage/" + vol;
            return rel.isEmpty() ? root : root + "/" + rel;
        } catch (Exception e) {
            return null;
        }
    }
}
