/* Templar: No Misgivings
 *
 * Updates on Android: the package installer's answer to an update the game
 * started (TemplarActivity.installApk), and the game reopening itself once
 * Android has installed it (ACTION_MY_PACKAGE_REPLACED).
 *
 * Android stops an app while it installs a new version of it. Up to Android
 * 9 the game starts itself again from here; Android 10 and later don't let
 * an app in the background open a window, so there a notification ("tap to
 * play") opens it instead (on Android 13 and later only if the player let
 * the game show notifications, which it asks for when an update starts).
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

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.os.Build;
import android.util.Log;

public class UpdateReceiver extends BroadcastReceiver {
    private static final String TAG = "Templar";
    static final String ACTION_INSTALL_STATUS = "io.github.illum1nerdi.templar.INSTALL_STATUS";
    static final int NOTIFICATION_ID = 0x7E01;
    private static final String CHANNEL = "updates";

    @Override
    public void onReceive(Context context, Intent intent) {
        String action = intent.getAction();
        if (ACTION_INSTALL_STATUS.equals(action)) {
            int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
            if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
                // Android asks the player to confirm (and, the first time, to let
                // the game install apps). The game is in front, so it may open it.
                Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT);
                if (confirm != null) {
                    confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    try {
                        context.startActivity(confirm);
                    } catch (Exception e) {
                        Log.e(TAG, "Install confirmation: " + e);
                        TemplarActivity.setInstallError("Android's installer didn't open (" + e.getMessage() + ").");
                    }
                }
            } else if (status != PackageInstaller.STATUS_SUCCESS) {
                String msg = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
                Log.w(TAG, "Install status " + status + ": " + msg);
                TemplarActivity.setInstallError(status == PackageInstaller.STATUS_FAILURE_ABORTED
                    ? "The update wasn't installed (cancelled)."
                    : "The update wasn't installed" + (msg != null ? " (" + msg + ")." : "."));
            }
            return;
        }
        if (Intent.ACTION_MY_PACKAGE_REPLACED.equals(action)) {
            Intent launch = new Intent(context, TemplarActivity.class);
            launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            try {
                context.startActivity(launch);
            } catch (Exception e) {
                Log.i(TAG, "Couldn't reopen after the update: " + e);
            }
            if (Build.VERSION.SDK_INT >= 29)
                notifyUpdated(context, launch);
        }
    }

    /** "Tap to play": Android 10 and later may have kept the game from reopening itself. */
    private static void notifyUpdated(Context context, Intent launch) {
        try {
            NotificationManager nm = context.getSystemService(NotificationManager.class);
            if (nm == null)
                return;
            nm.createNotificationChannel(new NotificationChannel(CHANNEL, "Updates", NotificationManager.IMPORTANCE_HIGH));
            PendingIntent open = PendingIntent.getActivity(context, 0, launch,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            String version = "";
            try {
                version = " " + context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
            } catch (Exception ignored) {
            }
            Notification n = new Notification.Builder(context, CHANNEL)
                .setSmallIcon(context.getApplicationInfo().icon)
                .setContentTitle("Templar: No Misgivings updated" + (version.isEmpty() ? "" : " to" + version))
                .setContentText("Tap to carry on where you left off.")
                .setContentIntent(open)
                .setAutoCancel(true)
                .build();
            nm.notify(NOTIFICATION_ID, n);
        } catch (Exception e) {
            Log.w(TAG, "Update notification: " + e);
        }
    }
}
