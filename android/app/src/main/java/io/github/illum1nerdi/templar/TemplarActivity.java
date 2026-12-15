/* Templar: No Misgivings
 *
 * The Android activity: SDL's activity plus the game import, which asks for
 * the player's copy with Android's file picker (Storage Access Framework).
 * The native side is src/platform/android.cpp; it calls the static methods
 * below from its own threads.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

package io.github.illum1nerdi.templar;

import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;
import android.view.Display;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.Locale;

public class TemplarActivity extends SDLActivity {
    private static final String TAG = "Templar";
    private static final int PICK_FILE = 0x7E01;
    private static final int PICK_FOLDER = 0x7E02;

    /** The game folders the import keeps (src/prepare.cpp, kGameFolders). */
    private static final String[] GAME_FOLDERS = { "static", "usecode", "sound", "flics", "data" };

    private static TemplarActivity sActivity;
    private static volatile boolean sPicking;
    private static volatile String sPicked;
    private static volatile long sCopyDone, sCopyTotal;
    private static volatile String sLastError = "";
    private static File sDocumentCopy;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sActivity = this;
        super.onCreate(savedInstanceState);
        // Opened after an update: the "tap to play" notice isn't needed any more.
        try {
            NotificationManager nm = getSystemService(NotificationManager.class);
            if (nm != null)
                nm.cancel(UpdateReceiver.NOTIFICATION_ID);
        } catch (Exception e) {
            Log.w(TAG, "Notification: " + e);
        }
        // Started from RecompLauncher: it passes RECOMPLAUNCHER=1 as an extra,
        // which the game reads as an environment variable, as on PC.
        Intent intent = getIntent();
        if (intent != null) {
            String rl = intent.getStringExtra("RECOMPLAUNCHER");
            if (rl != null) {
                try {
                    nativeSetenv("RECOMPLAUNCHER", rl);
                } catch (UnsatisfiedLinkError e) {
                    Log.w(TAG, "Could not pass RECOMPLAUNCHER on: " + e);
                }
            }
        }
    }

    /**
     * SDL counts the system bars and the edge swipe (system gesture) zones as
     * outside the window's safe area. The game is always full screen with the
     * bars hidden, and it only needs to keep clear of display cutouts (a
     * notch or punch hole). The gesture zones come and go, after the lock
     * screen for one, and shrank the picture by 5-10% until the next resize.
     * So report the cutout insets alone.
     */
    private static final class TemplarSurface extends SDLSurface {
        TemplarSurface(Context context) {
            super(context);
        }

        @Override
        public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
            WindowInsets result = super.onApplyWindowInsets(v, insets); // keyboard shown/hidden
            if (Build.VERSION.SDK_INT >= 30 /* Android 11 (R), as SDL */) {
                Insets cutout = insets.getInsets(WindowInsets.Type.displayCutout());
                SDLActivity.onNativeInsetsChanged(cutout.left, cutout.right, cutout.top, cutout.bottom);
            }
            return result;
        }
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new TemplarSurface(context);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    /** Command line for tests: adb shell am start ... --es args "--mute --exit-after-frames=300". */
    @Override
    protected String[] getArguments() {
        Intent intent = getIntent();
        String args = intent != null ? intent.getStringExtra("args") : null;
        if (args == null || args.trim().isEmpty())
            return new String[0];
        return args.trim().split("\\s+");
    }

    // -----------------------------------------------------------------------
    // Refresh rate (src/platform/android.cpp, Options > Video > Refresh rate
    // and black frame insertion). Android runs most apps at 60 Hz on a 120 Hz
    // panel unless the window asks for a faster display mode.
    // -----------------------------------------------------------------------

    private static Display display() {
        TemplarActivity a = sActivity;
        return a == null ? null : a.getWindowManager().getDefaultDisplay();
    }

    private static boolean sameSize(Display.Mode a, Display.Mode b) {
        return a.getPhysicalWidth() == b.getPhysicalWidth() && a.getPhysicalHeight() == b.getPhysicalHeight();
    }

    /** The rates offered at the current resolution, comma separated. */
    public static String refreshRates() {
        Display d = display();
        if (d == null)
            return "";
        Display.Mode now = d.getMode();
        StringBuilder sb = new StringBuilder();
        for (Display.Mode m : d.getSupportedModes()) {
            if (!sameSize(m, now))
                continue;
            if (sb.length() > 0)
                sb.append(',');
            sb.append(String.format(Locale.ROOT, "%.3f", m.getRefreshRate()));
        }
        return sb.toString();
    }

    /** The display's refresh rate now. */
    public static float currentRefreshRate() {
        Display d = display();
        return d == null ? 0.0f : d.getRefreshRate();
    }

    /** Ask for the mode nearest hz at the current resolution; 0 = the system's choice. */
    public static void requestRefreshRate(final float hz) {
        final TemplarActivity a = sActivity;
        if (a == null)
            return;
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Display d = display();
                if (d == null)
                    return;
                Display.Mode now = d.getMode();
                int id = 0;
                float best = Float.MAX_VALUE;
                if (hz > 0.0f) {
                    for (Display.Mode m : d.getSupportedModes()) {
                        float diff = Math.abs(m.getRefreshRate() - hz);
                        if (sameSize(m, now) && diff < best) {
                            best = diff;
                            id = m.getModeId();
                        }
                    }
                }
                WindowManager.LayoutParams lp = a.getWindow().getAttributes();
                if (lp.preferredDisplayModeId != id) {
                    lp.preferredDisplayModeId = id;
                    a.getWindow().setAttributes(lp);
                    Log.i(TAG, "Asked for display mode " + id + " (" + hz + " Hz)");
                }
            }
        });
    }

    // -----------------------------------------------------------------------
    // Picking the player's copy
    // -----------------------------------------------------------------------

    /** Opens the picker for a folder (true) or a disc image file (false). */
    public static void startPick(final boolean folder) {
        sPicked = null;
        sPicking = true;
        final TemplarActivity a = sActivity;
        if (a == null) {
            sPicked = "";
            return;
        }
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent i;
                    if (folder) {
                        i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    } else {
                        i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        i.addCategory(Intent.CATEGORY_OPENABLE);
                        i.setType("*/*");
                    }
                    a.startActivityForResult(i, folder ? PICK_FOLDER : PICK_FILE);
                } catch (Exception e) {
                    Log.e(TAG, "No file picker: " + e);
                    sPicked = "";
                }
            }
        });
    }

    /** Null while the picker is open, "" if the player backed out, else the picked URI. */
    public static String pollPick() {
        return sPicked;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == PICK_FILE || requestCode == PICK_FOLDER) {
            Uri uri = (resultCode == RESULT_OK && data != null) ? data.getData() : null;
            sPicking = false;
            sPicked = uri != null ? uri.toString() : "";
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    public static String lastError() {
        return sLastError;
    }

    // -----------------------------------------------------------------------
    // A disc image file: handed to the native import as an open file
    // -----------------------------------------------------------------------

    /**
     * Opens the picked document and returns a file descriptor the native side
     * owns, or -1. Documents that can't seek (some cloud providers stream
     * them) are copied into the app's cache first.
     */
    public static int openDocument(String uriString) {
        sLastError = "";
        closeDocument();
        TemplarActivity a = sActivity;
        if (a == null)
            return -1;
        ContentResolver cr = a.getContentResolver();
        Uri uri = Uri.parse(uriString);
        try {
            ParcelFileDescriptor pfd = cr.openFileDescriptor(uri, "r");
            if (pfd == null) {
                sLastError = "The file can't be opened.";
                return -1;
            }
            boolean seekable;
            try {
                Os.lseek(pfd.getFileDescriptor(), 0, OsConstants.SEEK_SET);
                seekable = true;
            } catch (Exception e) {
                seekable = false;
            }
            if (seekable)
                return pfd.detachFd();
            pfd.close();

            // Copy it, then hand over the copy.
            File copy = new File(a.getCacheDir(), "import-image.bin");
            sDocumentCopy = copy;
            try (InputStream in = cr.openInputStream(uri); OutputStream out = new FileOutputStream(copy)) {
                if (in == null)
                    throw new Exception("no stream");
                byte[] buf = new byte[1 << 20];
                int n;
                while ((n = in.read(buf)) > 0)
                    out.write(buf, 0, n);
            }
            return ParcelFileDescriptor.open(copy, ParcelFileDescriptor.MODE_READ_ONLY).detachFd();
        } catch (Exception e) {
            Log.e(TAG, "openDocument: " + e);
            sLastError = "The file can't be read (" + e.getMessage() + ").";
            closeDocument();
            return -1;
        }
    }

    public static void closeDocument() {
        if (sDocumentCopy != null) {
            sDocumentCopy.delete();
            sDocumentCopy = null;
        }
    }

    // -----------------------------------------------------------------------
    // A folder: the game's folders are copied into the app, then imported
    // -----------------------------------------------------------------------

    private static final class Entry {
        final String docId, rel;
        final long size;
        Entry(String docId, String rel, long size) {
            this.docId = docId;
            this.rel = rel;
            this.size = size;
        }
    }

    private static boolean isGameFolder(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        for (String g : GAME_FOLDERS)
            if (g.equals(n))
                return true;
        return false;
    }

    /** Lists the files under the folder's game folders (static/, usecode/, ...), up to 4 levels down. */
    private static void list(ContentResolver cr, Uri tree, String docId, String rel, boolean inGame,
                             int depth, ArrayList<Entry> out) {
        if (depth > 5)
            return;
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        String[] cols = {
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE,
            DocumentsContract.Document.COLUMN_SIZE,
        };
        try (Cursor c = cr.query(children, cols, null, null, null)) {
            if (c == null)
                return;
            while (c.moveToNext()) {
                String id = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                long size = c.isNull(3) ? 0 : c.getLong(3);
                if (name == null || name.contains("/") || name.equals("..") || name.equals("."))
                    continue;
                String childRel = rel.isEmpty() ? name : rel + "/" + name;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    list(cr, tree, id, childRel, inGame || isGameFolder(name), depth + 1, out);
                } else if (inGame) {
                    out.add(new Entry(id, childRel, size));
                }
            }
        }
    }

    /** Fraction of the folder copy done, for the progress bar. */
    public static double copyProgress() {
        long total = sCopyTotal;
        return total > 0 ? Math.min(1.0, (double) sCopyDone / total) : 0.0;
    }

    /** Copies the game folders of the picked folder into dest. Returns "" or what went wrong. */
    public static String copyTree(String treeUri, String dest) {
        TemplarActivity a = sActivity;
        if (a == null)
            return "The app isn't ready.";
        sCopyDone = 0;
        sCopyTotal = 0;
        ContentResolver cr = a.getContentResolver();
        try {
            Uri tree = Uri.parse(treeUri);
            String rootId = DocumentsContract.getTreeDocumentId(tree);
            ArrayList<Entry> files = new ArrayList<>();
            list(cr, tree, rootId, "", false, 0, files);
            if (files.isEmpty())
                return "There are no game files in that folder (no STATIC, USECODE, SOUND or FLICS folders). "
                     + "Choose the folder the game is installed in.";
            long total = 0;
            for (Entry e : files)
                total += e.size;
            sCopyTotal = total;

            File root = new File(dest);
            byte[] buf = new byte[1 << 20];
            for (Entry e : files) {
                File out = new File(root, e.rel);
                // Names come from the provider: keep every file inside dest.
                if (!out.getCanonicalPath().startsWith(root.getCanonicalPath() + File.separator))
                    continue;
                File parent = out.getParentFile();
                if (parent != null && !parent.isDirectory() && !parent.mkdirs())
                    return "Could not create " + parent + ".";
                Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, e.docId);
                try (InputStream in = cr.openInputStream(doc); OutputStream o = new FileOutputStream(out)) {
                    if (in == null)
                        return "Could not read " + e.rel + ".";
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        o.write(buf, 0, n);
                        sCopyDone += n;
                    }
                }
            }
            return "";
        } catch (Exception e) {
            Log.e(TAG, "copyTree: " + e);
            return "Copying from the folder failed (" + e.getMessage() + "). Check that there is enough free space.";
        }
    }

    // -----------------------------------------------------------------------
    // Updates (src/platform/android.cpp, updater.cpp): downloads with
    // HttpURLConnection on a thread of their own, the APK through Android's
    // package installer. UpdateReceiver gets the installer's answer and
    // reopens the game after the update.
    // -----------------------------------------------------------------------

    private static final int ASK_NOTIFICATIONS = 0x7E03;
    private static volatile int sHttpState = 1; // 0 running, 1 done, 2 failed
    private static volatile long sHttpDone, sHttpTotal;
    private static volatile int sHttpStatus;
    private static volatile boolean sHttpCancel;
    private static volatile String sHttpError = "";
    private static volatile String sInstallError = "";

    /** Starts downloading url into path; follow it with httpState(). */
    public static void httpStart(final String url, final String accept, final String userAgent, final String path) {
        sHttpState = 0;
        sHttpDone = 0;
        sHttpTotal = 0;
        sHttpStatus = 0;
        sHttpCancel = false;
        sHttpError = "";
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    download(url, accept, userAgent, path);
                    sHttpState = 1;
                } catch (Exception e) {
                    Log.w(TAG, "Download " + url + ": " + e);
                    String m = e.getMessage();
                    sHttpError = m != null && !m.isEmpty() ? m : e.toString();
                    sHttpState = 2;
                }
            }
        }, "templar-download").start();
    }

    private static void download(String url, String accept, String userAgent, String path) throws Exception {
        URL u = new URL(url);
        final boolean secure = "https".equals(u.getProtocol());
        byte[] buf = new byte[1 << 16];
        for (int redirects = 0; redirects < 10; redirects++) {
            HttpURLConnection c = (HttpURLConnection) u.openConnection();
            try {
                c.setInstanceFollowRedirects(false);
                c.setConnectTimeout(15000);
                c.setReadTimeout(30000);
                c.setRequestProperty("User-Agent", userAgent);
                if (accept != null && !accept.isEmpty())
                    c.setRequestProperty("Accept", accept);
                int code = c.getResponseCode();
                sHttpStatus = code;
                if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
                    String loc = c.getHeaderField("Location");
                    if (loc == null)
                        throw new Exception("A redirect without an address.");
                    u = new URL(u, loc);
                    if (secure && !"https".equals(u.getProtocol()))
                        throw new Exception("Refused a redirect away from HTTPS.");
                    continue;
                }
                if (code < 200 || code >= 300) {
                    // Keep the body: GitHub explains refusals (rate limits) in it.
                    InputStream es = c.getErrorStream();
                    if (es != null) {
                        try (InputStream in = es; OutputStream out = new FileOutputStream(path)) {
                            int n;
                            while ((n = in.read(buf)) > 0)
                                out.write(buf, 0, n);
                        }
                    }
                    throw new Exception("The server answered " + code + ".");
                }
                sHttpTotal = c.getContentLengthLong();
                try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(path)) {
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (sHttpCancel)
                            throw new Exception("Cancelled.");
                        out.write(buf, 0, n);
                        sHttpDone += n;
                    }
                }
                return;
            } finally {
                c.disconnect();
            }
        }
        throw new Exception("Too many redirects.");
    }

    public static int httpState() { return sHttpState; }
    public static long httpDone() { return sHttpDone; }
    public static long httpTotal() { return sHttpTotal; }
    public static int httpStatus() { return sHttpStatus; }
    public static String httpError() { return sHttpError; }
    public static void httpCancel() { sHttpCancel = true; }

    /**
     * The player chose to update. Android 13 and later only show the "tap to
     * play" notice after an update (Android won't let the game reopen itself
     * there) with the player's permission: ask for it now, before the
     * download, rather than over the installer's own question.
     */
    public static void prepareUpdate() {
        final TemplarActivity a = sActivity;
        if (a == null || Build.VERSION.SDK_INT < 33)
            return;
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (a.checkSelfPermission("android.permission.POST_NOTIFICATIONS") != PackageManager.PERMISSION_GRANTED)
                        a.requestPermissions(new String[] { "android.permission.POST_NOTIFICATIONS" }, ASK_NOTIFICATIONS);
                } catch (Exception e) {
                    Log.w(TAG, "Notification permission: " + e);
                }
            }
        });
    }

    /** Hands the APK to the package installer. Returns "" once it is under way. */
    public static String installApk(String path) {
        sInstallError = "";
        TemplarActivity a = sActivity;
        if (a == null)
            return "The app isn't ready.";
        try {
            PackageInstaller installer = a.getPackageManager().getPackageInstaller();
            PackageInstaller.SessionParams params =
                new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            params.setAppPackageName(a.getPackageName());
            if (Build.VERSION.SDK_INT >= 31)
                params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
            File apk = new File(path);
            params.setSize(apk.length());
            int id = installer.createSession(params);
            try (PackageInstaller.Session session = installer.openSession(id)) {
                byte[] buf = new byte[1 << 16];
                try (InputStream in = new FileInputStream(apk);
                     OutputStream out = session.openWrite("templar.apk", 0, apk.length())) {
                    int n;
                    while ((n = in.read(buf)) > 0)
                        out.write(buf, 0, n);
                    session.fsync(out);
                }
                Intent i = new Intent(a, UpdateReceiver.class).setAction(UpdateReceiver.ACTION_INSTALL_STATUS);
                int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
                PendingIntent status = PendingIntent.getBroadcast(a, id, i, flags);
                session.commit(status.getIntentSender());
            }
            return "";
        } catch (Exception e) {
            Log.e(TAG, "installApk: " + e);
            return "Android's installer refused the update (" + e.getMessage() + ").";
        }
    }

    public static String installError() { return sInstallError; }
    static void setInstallError(String error) { sInstallError = error; }
}
