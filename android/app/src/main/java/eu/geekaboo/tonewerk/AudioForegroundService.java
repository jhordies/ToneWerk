// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
package eu.geekaboo.tonewerk;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

public class AudioForegroundService extends Service
{
    static final String  CHANNEL_ID = "tonework_audio";
    static final int     NOTIF_ID   = 1;

    @Override
    public int onStartCommand (Intent intent, int flags, int startId)
    {
        NotificationManager nm = getSystemService (NotificationManager.class);
        NotificationChannel ch = new NotificationChannel (
            CHANNEL_ID, "ToneWerk Audio",
            NotificationManager.IMPORTANCE_LOW);
        ch.setDescription ("Keeps audio running in the background");
        ch.setShowBadge (false);
        nm.createNotificationChannel (ch);

        PendingIntent pi = PendingIntent.getActivity (
            this, 0,
            new Intent (this, ToneWerkActivity.class)
                .addFlags (Intent.FLAG_ACTIVITY_SINGLE_TOP),
            PendingIntent.FLAG_IMMUTABLE);

        Notification notif = new Notification.Builder (this, CHANNEL_ID)
            .setContentTitle ("ToneWerk")
            .setContentText ("Audio engine running")
            .setSmallIcon (android.R.drawable.ic_lock_silent_mode_off)
            .setContentIntent (pi)
            .setOngoing (true)
            .build();

        startForeground (NOTIF_ID, notif);
        return START_STICKY;
    }

    @Override
    public IBinder onBind (Intent intent) { return null; }
}
