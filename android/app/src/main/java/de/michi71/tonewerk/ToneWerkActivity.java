// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
package de.michi71.tonewerk;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;

import com.rmsl.juce.JuceActivity;
import com.rmsl.juce.JuceMidiSupport;

public class ToneWerkActivity extends JuceActivity
{
    static { System.loadLibrary ("juce_jni"); }

    private native void nativeShowAudioSettings();
    private native void nativeDismissDialog();

    private static final String NOTIF_CHANNEL_ID = "tonework_audio";
    private static final int    NOTIF_ID         = 1;

    @Override
    public void onCreate (Bundle savedInstanceState)
    {
        super.onCreate (savedInstanceState);
        getWindow().addFlags (WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        startAudioForegroundService();
        addSettingsButton();
        reconnectBleMidi();
    }

    @Override
    public void onDestroy()
    {
        stopForeground (true);
        super.onDestroy();
    }

    @Override
    public void onPause()
    {
        super.onPause();
        saveBleMidiAddresses();
    }

    // Close JUCE dialog on back gesture.
    @Override
    public void onBackPressed()
    {
        if (dismissOverlay != null)
            dismissDialog();
        else
            super.onBackPressed();
    }

    private View dismissOverlay = null;

    private void showDismissOverlay()
    {
        if (dismissOverlay != null) return;
        FrameLayout decor = (FrameLayout) getWindow().getDecorView();
        View overlay = new View (this);
        overlay.setBackgroundColor (Color.TRANSPARENT);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams (
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT);
        overlay.setLayoutParams (lp);
        overlay.setOnClickListener (v -> dismissDialog());
        decor.addView (overlay);
        dismissOverlay = overlay;
    }

    private void dismissDialog()
    {
        nativeDismissDialog();
        if (dismissOverlay != null)
        {
            ((FrameLayout) getWindow().getDecorView()).removeView (dismissOverlay);
            dismissOverlay = null;
        }
    }

    // Reconnect previously used BLE MIDI devices on startup.
    // Saves paired device addresses in SharedPreferences; on launch starts a
    // short BLE scan and auto-connects any device whose address was saved.
    private void reconnectBleMidi()
    {
        new Handler (Looper.getMainLooper()).postDelayed (() -> {
            try {
                JuceMidiSupport.BluetoothMidiManager mgr =
                    JuceMidiSupport.getAndroidBluetoothManager (this);
                if (mgr == null) return;

                android.content.SharedPreferences prefs =
                    getSharedPreferences ("ToneWerk", MODE_PRIVATE);
                java.util.Set<String> saved =
                    prefs.getStringSet ("bleMidiAddresses", new java.util.HashSet<>());
                if (saved.isEmpty()) return;

                // Start scan so devices become visible, then pair the saved ones
                mgr.startStopScan (true);

                new Handler (Looper.getMainLooper()).postDelayed (() -> {
                    for (String addr : saved)
                        mgr.pairBluetoothMidiDevice (addr);
                    mgr.startStopScan (false);
                }, 3000);

            } catch (Exception e) {
                android.util.Log.w ("ToneWerk", "BLE MIDI reconnect failed: " + e.getMessage());
            }
        }, 2000);
    }

    // Call this from the settings button's dismiss handler to save the currently
    // connected BLE MIDI device addresses for the next startup reconnect.
    private void saveBleMidiAddresses()
    {
        try {
            JuceMidiSupport.BluetoothMidiManager mgr =
                JuceMidiSupport.getAndroidBluetoothManager (this);
            if (mgr == null) return;

            java.util.List<String> addresses = mgr.getMidiBluetoothAddresses();
            if (addresses == null) return;

            // Only save addresses that are actually connected (status != 0)
            java.util.Set<String> connected = new java.util.HashSet<>();
            for (String addr : addresses)
                if (mgr.getBluetoothDeviceStatus (addr) != 0)
                    connected.add (addr);

            getSharedPreferences ("ToneWerk", MODE_PRIVATE)
                .edit()
                .putStringSet ("bleMidiAddresses", connected)
                .apply();
        } catch (Exception e) {
            android.util.Log.w ("ToneWerk", "BLE MIDI save failed: " + e.getMessage());
        }
    }

    private void startAudioForegroundService()
    {
        NotificationManager nm = getSystemService (NotificationManager.class);
        NotificationChannel ch = new NotificationChannel (
            NOTIF_CHANNEL_ID, "ToneWerk Audio",
            NotificationManager.IMPORTANCE_LOW);
        ch.setDescription ("Keeps audio running in the background");
        ch.setShowBadge (false);
        nm.createNotificationChannel (ch);

        PendingIntent pi = PendingIntent.getActivity (
            this, 0,
            new Intent (this, ToneWerkActivity.class),
            PendingIntent.FLAG_IMMUTABLE);

        Notification notif = new Notification.Builder (this, NOTIF_CHANNEL_ID)
            .setContentTitle ("ToneWerk")
            .setContentText ("Audio engine running")
            .setSmallIcon (android.R.drawable.ic_lock_silent_mode_off)
            .setContentIntent (pi)
            .setOngoing (true)
            .build();

        startForeground (NOTIF_ID, notif);
    }

    private void addSettingsButton()
    {
        // Post after JUCE has set up its content view
        getWindow().getDecorView().post (() -> {
            FrameLayout decor = (FrameLayout) getWindow().getDecorView();

            ImageButton btn = new ImageButton (this);
            btn.setImageResource (android.R.drawable.ic_menu_preferences);
            btn.setContentDescription ("Audio settings");

            // Semi-transparent dark pill
            GradientDrawable bg = new GradientDrawable();
            bg.setShape (GradientDrawable.OVAL);
            bg.setColor (Color.argb (180, 30, 30, 30));
            btn.setBackground (bg);

            int sizePx = (int) TypedValue.applyDimension (
                TypedValue.COMPLEX_UNIT_DIP, 48,
                getResources().getDisplayMetrics());
            int marginPx = (int) TypedValue.applyDimension (
                TypedValue.COMPLEX_UNIT_DIP, 16,
                getResources().getDisplayMetrics());

            FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams (sizePx, sizePx);
            lp.gravity = Gravity.TOP | Gravity.END;
            lp.topMargin  = marginPx;
            lp.rightMargin = marginPx;

            btn.setLayoutParams (lp);
            btn.setOnClickListener (v -> {
                nativeShowAudioSettings();
                new Handler (Looper.getMainLooper()).postDelayed (() -> showDismissOverlay(), 300);
            });

            decor.addView (btn);
        });
    }
}
