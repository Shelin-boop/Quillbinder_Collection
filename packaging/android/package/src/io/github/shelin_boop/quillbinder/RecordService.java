// Quillbinder for Android (Android 0.100.0, to-do items 119 and 140): the foreground service that keeps the app running
// while Speech Transcription records, with the screen off or another app in front. Android stops an app that is away
// unless a foreground service with a notification runs; a service that uses the microphone may only be started while
// the app is in front, which it is when the writer starts a recording. core/KeepAliveAndroid.cpp starts it with the first
// reason to keep running and stops it with the last (core/KeepAlive.h).
package io.github.shelin_boop.quillbinder;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

public class RecordService extends Service {
    private static final String CHANNEL = "quillbinder-recording";
    private static final int ID = 4711;

    /** Starts (on) or stops the service; title and text are the notification's, in the program's language. */
    public static void set(Context context, boolean on, String title, String text) {
        Intent intent = new Intent(context, RecordService.class);
        if (!on) {
            context.stopService(intent);
            return;
        }
        intent.putExtra("title", title);
        intent.putExtra("text", text);
        try {
            if (Build.VERSION.SDK_INT >= 26)
                context.startForegroundService(intent);
            else
                context.startService(intent);
        } catch (RuntimeException e) {
            Log.w("Quillbinder", "keepalive: the recording service could not be started: " + e);
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        String title = intent != null ? intent.getStringExtra("title") : null;
        String text = intent != null ? intent.getStringExtra("text") : null;
        if (title == null)
            title = "Quillbinder";
        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26) {
            NotificationManager nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
            if (nm != null && nm.getNotificationChannel(CHANNEL) == null)
                nm.createNotificationChannel(new NotificationChannel(CHANNEL, title, NotificationManager.IMPORTANCE_LOW));
            b = new Notification.Builder(this, CHANNEL);
        } else {
            b = new Notification.Builder(this);
        }
        b.setContentTitle(title).setSmallIcon(getApplicationInfo().icon).setOngoing(true);
        if (text != null)
            b.setContentText(text);
        // a tap on the notification brings Quillbinder to the front
        Intent launch = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (launch != null)
            b.setContentIntent(PendingIntent.getActivity(this, 0, launch, PendingIntent.FLAG_IMMUTABLE));
        try {
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(ID, b.build(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE);
            else
                startForeground(ID, b.build());
            Log.i("Quillbinder", "keepalive: the recording service runs");
        } catch (RuntimeException e) {
            // (no permission for the microphone, or started while the app was away: Android refuses the service; the
            // recording goes on as long as Android lets the app run)
            Log.w("Quillbinder", "keepalive: the recording service was refused: " + e);
            stopSelf();
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        if (Build.VERSION.SDK_INT >= 24)
            stopForeground(STOP_FOREGROUND_REMOVE);
        else
            stopForeground(true);
        Log.i("Quillbinder", "keepalive: the recording service ended");
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
